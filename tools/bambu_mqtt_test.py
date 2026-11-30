"""
Bambu Lab printer local-status test (read-only).

Checks whether this printer still serves its status over local MQTT
(TLS port 8883, user "bblp", password = LAN access code) on its current
firmware, before building the AirDeck "Print" screen.

Only reads status: it sends the standard "pushall" status request and
prints what comes back. It never sends print or control commands.

Run it yourself. The access code is typed at a hidden prompt and isn't
stored anywhere:
    python tools/bambu_mqtt_test.py

Find the values on the printer: Settings -> WLAN (IP address, access code)
and Settings -> Device (serial number).
"""
import getpass, json, socket, ssl, struct, sys, time


def varint(n):
    out = bytearray()
    while True:
        b = n % 128
        n //= 128
        out.append(b | (0x80 if n else 0))
        if not n:
            return bytes(out)


def mstr(s):
    b = s.encode()
    return struct.pack("!H", len(b)) + b


def packet(ptype, body):
    return bytes([ptype]) + varint(len(body)) + body


def read_exact(sock, n):
    buf = b""
    while len(buf) < n:
        chunk = sock.recv(n - len(buf))
        if not chunk:
            raise ConnectionError("printer closed the connection")
        buf += chunk
    return buf


def read_packet(sock):
    first = read_exact(sock, 1)[0]
    mult, length = 1, 0
    while True:
        b = read_exact(sock, 1)[0]
        length += (b & 0x7F) * mult
        mult *= 128
        if not b & 0x80:
            break
    return first, read_exact(sock, length)


def from_bambu_studio():
    """Serial + access code that Bambu Studio saved for LAN printers (never printed)."""
    import os, re
    path = os.path.join(os.environ.get("APPDATA", ""), "BambuStudio", "BambuStudio.conf")
    try:
        text = open(path, encoding="utf-8", errors="replace").read()
    except OSError:
        return {}
    m = re.search(r'"access_code"\s*:\s*\{([^}]*)\}', text)
    return dict(re.findall(r'"([^"]+)"\s*:\s*"([^"]*)"', m.group(1))) if m else {}


def find_printer_ip():
    """Devices on this PC's /24 subnet with the Bambu MQTT port (8883) open."""
    import concurrent.futures as cf
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("8.8.8.8", 80))
        base = s.getsockname()[0].rsplit(".", 1)[0]
    except OSError:
        return []
    finally:
        s.close()

    def probe(i):
        ip = f"{base}.{i}"
        try:
            with socket.create_connection((ip, 8883), timeout=0.6):
                return ip
        except OSError:
            return None

    with cf.ThreadPoolExecutor(64) as ex:
        return [r for r in ex.map(probe, range(1, 255)) if r]


def ask(prompt, default):
    v = input(f"{prompt} [{default}]: " if default else f"{prompt}: ").strip()
    return v or default


def main():
    print("Looking for the printer on your network ...")
    ips = find_printer_ip()
    ip = ask("Printer IP address", ips[0] if len(ips) == 1 else "")

    saved = from_bambu_studio()
    serial, code = "", ""
    if len(saved) == 1:
        s, c = next(iter(saved.items()))
        print(f"Bambu Studio has printer {s[:4]}...{s[-3:]} with a saved access code (not shown).")
        if ask("Use them? (y/n)", "y").lower().startswith("y"):
            serial, code = s, c
    if not serial:
        serial = ask("Printer serial number", "").upper()
    if not code:
        code = getpass.getpass("LAN access code (hidden; paste is fine): ").strip()

    ctx = ssl.create_default_context()
    ctx.check_hostname = False
    ctx.verify_mode = ssl.CERT_NONE          # printer uses a self-signed certificate

    print(f"\nConnecting to {ip}:8883 ...")
    try:
        raw = socket.create_connection((ip, 8883), timeout=10)
    except OSError as e:
        print(f"FAIL: can't reach port 8883 ({e}). Is the IP right and the printer on?")
        return 1
    sock = ctx.wrap_socket(raw, server_hostname=serial or ip)
    sock.settimeout(10)

    connect = (mstr("MQTT") + bytes([4, 0xC2]) + struct.pack("!H", 60)
               + mstr("airdeck-test") + mstr("bblp") + mstr(code))
    sock.sendall(packet(0x10, connect))
    ptype, body = read_packet(sock)
    rc = body[1] if len(body) > 1 else -1
    reasons = {0: "accepted", 1: "bad protocol", 2: "client id rejected", 3: "server unavailable",
               4: "bad username or access code", 5: "not authorised"}
    print(f"CONNACK: {reasons.get(rc, rc)}")
    if rc != 0:
        print("\nRESULT: the printer refused the connection. Check the access code. If it's correct,"
              "\nthis firmware needs LAN Only + Developer Mode for local access.")
        return 1

    report = f"device/{serial}/report"
    sock.sendall(packet(0x82, struct.pack("!H", 1) + mstr(report) + b"\x00"))
    req = json.dumps({"pushing": {"sequence_id": "0", "command": "pushall"}})
    sock.sendall(packet(0x30, mstr(f"device/{serial}/request") + req.encode()))
    if WATCH:
        return watch(sock)
    print("Subscribed to the printer's status, requested a full update. Listening 20 s ...\n")

    got, biggest, deadline = 0, 0, time.time() + 20
    sock.settimeout(2)
    while time.time() < deadline:
        try:
            ptype, body = read_packet(sock)
        except (socket.timeout, ssl.SSLWantReadError):
            continue                # no message in this 2 s window
        kind = ptype >> 4
        if kind == 9:
            granted = body[2] if len(body) > 2 else None
            print("SUBACK:", "ok" if granted in (0, 1) else f"refused ({granted})")
            if granted == 0x80:
                print("\nRESULT: connected, but status subscription refused on this firmware.")
                return 1
            continue
        if kind != 3:
            continue
        tlen = struct.unpack("!H", body[:2])[0]
        payload = body[2 + tlen:]
        got += 1
        biggest = max(biggest, len(payload))
        try:
            p = json.loads(payload).get("print", {})
        except ValueError:
            continue
        keys = ["gcode_state", "subtask_name", "mc_percent", "mc_remaining_time", "layer_num",
                "total_layer_num", "nozzle_temper", "nozzle_target_temper", "bed_temper",
                "bed_target_temper", "spd_lvl", "wifi_signal"]
        shown = {k: p[k] for k in keys if k in p}
        ams = p.get("ams", {}).get("ams", [])
        trays = [t for a in ams for t in a.get("tray", []) if t.get("tray_type")]
        if trays:
            shown["ams"] = [f'{t.get("tray_type")} #{t.get("tray_color", "")[:6]} {t.get("remain", "?")}%'
                            for t in trays]
        print(f"[{len(payload):>6} bytes] {shown if shown else '(delta update)'}")

    sock.close()
    print(f"\nRESULT: {got} status messages received, largest {biggest} bytes.")
    print("Local read-only status WORKS on this firmware." if got else
          "Connected but no status arrived. Check the serial number (it's case-sensitive).")
    return 0 if got else 1


def fmt_status(s):
    """One dashboard-style block from the merged printer state."""
    state = s.get("gcode_state", "?")
    pct = s.get("mc_percent", 0)
    rem = int(s.get("mc_remaining_time", 0) or 0)
    bar = "#" * (pct // 5) + "-" * (20 - pct // 5)
    eta = time.strftime("%H:%M", time.localtime(time.time() + rem * 60)) if rem else "--:--"
    lines = [
        f"  State     {state:<10}  {s.get('subtask_name', '')}",
        f"  Progress  [{bar}] {pct:>3}%   layer {s.get('layer_num', 0)}/{s.get('total_layer_num', 0)}",
        f"  Time left {rem // 60}h {rem % 60:02d}m   (done ~{eta})",
        f"  Nozzle    {s.get('nozzle_temper', 0):5.1f} / {s.get('nozzle_target_temper', 0):3.0f} C"
        f"   Bed {s.get('bed_temper', 0):5.1f} / {s.get('bed_target_temper', 0):3.0f} C",
        f"  Fans      part {s.get('cooling_fan_speed', '?')}  aux {s.get('big_fan1_speed', '?')}"
        f"  chamber {s.get('big_fan2_speed', '?')}   speed lvl {s.get('spd_lvl', '?')}"
        f"   WiFi {s.get('wifi_signal', '?')}",
    ]
    trays = [t for a in s.get("ams", {}).get("ams", []) for t in a.get("tray", []) if t.get("tray_type")]
    if trays:
        cur = s.get("ams", {}).get("tray_now")
        lines.append("  AMS       " + "  ".join(
            f"{'>' if str(t.get('id')) == str(cur) else ' '}{t.get('id')}:{t.get('tray_type')} #{t.get('tray_color', '')[:6]}"
            for t in trays))
    if s.get("print_error"):
        lines.append(f"  ERROR     code {s['print_error']}")
    return "\n".join(lines)


def deep_merge(dst, src):
    for k, v in src.items():
        if isinstance(v, dict) and isinstance(dst.get(k), dict):
            deep_merge(dst[k], v)
        else:
            dst[k] = v


def watch(sock):
    """Live view: merges the full status with the printer's delta updates. Ctrl+C to stop."""
    print("Live status (Ctrl+C to stop)\n")
    state, last_ping, last_draw = {}, time.time(), 0
    sock.settimeout(1)
    try:
        while True:
            if time.time() - last_ping > 30:              # MQTT keep-alive
                sock.sendall(b"\xc0\x00")
                last_ping = time.time()
            try:
                ptype, body = read_packet(sock)
            except (socket.timeout, ssl.SSLWantReadError):
                continue
            if ptype >> 4 != 3:
                continue
            tlen = struct.unpack("!H", body[:2])[0]
            try:
                p = json.loads(body[2 + tlen:]).get("print")
            except ValueError:
                continue
            if not p:
                continue
            deep_merge(state, p)
            if time.time() - last_draw >= 1:
                last_draw = time.time()
                print(time.strftime("[%H:%M:%S]") + "\n" + fmt_status(state) + "\n", flush=True)
    except KeyboardInterrupt:
        print("stopped")
    finally:
        sock.close()
    return 0


WATCH = "--watch" in sys.argv

if __name__ == "__main__":
    sys.exit(main())
