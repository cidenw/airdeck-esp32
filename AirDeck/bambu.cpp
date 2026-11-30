#include "bambu.h"
#include "settings.h"
#include "net.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

PrinterState printer;

static WiFiClientSecure tls;
static PubSubClient     mqtt(tls);
static JsonDocument     filter;
static char             topicReport[48], topicRequest[48];
static uint32_t         nextAttempt = 0, backoffMs = 5000;
static bool             needPushall = false;
static bool             eventPending = false;
static PrinterJob       eventJob = PJ_UNKNOWN;

static const uint32_t STALE_MS = 60000;      // printer pushes at least every few seconds

// --------------------------------------------------------------- helpers
bool bambuActive() { return bcfg.enabled && bcfg.ip[0] && bcfg.serial[0] && bcfg.code[0]; }

const char* bambuJobName(PrinterJob j) {
  switch (j) {
    case PJ_IDLE:    return "Idle";
    case PJ_PREPARE: return "Preparing";
    case PJ_RUNNING: return "Printing";
    case PJ_PAUSE:   return "Paused";
    case PJ_FINISH:  return "Finished";
    case PJ_FAILED:  return "Failed";
    default:         return "--";
  }
}

const char* bambuSpeedName(uint8_t lvl) {
  switch (lvl) {
    case 1:  return "Silent";
    case 2:  return "Standard";
    case 3:  return "Sport";
    case 4:  return "Ludicrous";
    default: return "--";
  }
}

static PrinterJob parseJob(const char* s) {
  if (!s) return PJ_UNKNOWN;
  if (!strcmp(s, "IDLE"))    return PJ_IDLE;
  if (!strcmp(s, "PREPARE") || !strcmp(s, "SLICING")) return PJ_PREPARE;
  if (!strcmp(s, "RUNNING")) return PJ_RUNNING;
  if (!strcmp(s, "PAUSE"))   return PJ_PAUSE;
  if (!strcmp(s, "FINISH"))  return PJ_FINISH;
  if (!strcmp(s, "FAILED"))  return PJ_FAILED;
  return PJ_UNKNOWN;
}

static void setLink(PrinterLink l, const char* msg) {
  if (printer.link == l && !strcmp(printer.linkMsg, msg)) return;
  printer.link = l;
  strlcpy(printer.linkMsg, msg, sizeof(printer.linkMsg));
  printer.version++;
  Serial.printf("[bambu] %s\n", msg);
}

static void buildFilter() {
  JsonObject p = filter["print"].to<JsonObject>();
  for (const char* k : { "gcode_state", "subtask_name", "mc_percent", "mc_remaining_time",
                         "layer_num", "total_layer_num", "nozzle_temper", "nozzle_target_temper",
                         "bed_temper", "bed_target_temper", "spd_lvl", "wifi_signal", "print_error" })
    p[k] = true;
  p["ams"]["tray_now"] = true;
  JsonObject t = p["ams"]["ams"][0]["tray"][0].to<JsonObject>();
  t["id"] = true; t["tray_type"] = true; t["tray_color"] = true; t["remain"] = true;
}

// --------------------------------------------------------------- parsing
template <typename T> static bool take(JsonVariantConst v, T& dst) {
  if (v.isNull()) return false;
  dst = v.as<T>();
  return true;
}

static void onMessage(char*, byte* payload, unsigned int len) {
  JsonDocument doc;
  if (deserializeJson(doc, payload, len, DeserializationOption::Filter(filter))) return;
  JsonObjectConst p = doc["print"];
  if (p.isNull()) return;

  printer.lastMsgAt = millis();
  PrinterJob before = printer.job;

  if (!p["gcode_state"].isNull()) printer.job = parseJob(p["gcode_state"]);
  if (!p["subtask_name"].isNull()) strlcpy(printer.jobName, p["subtask_name"] | "", sizeof(printer.jobName));
  take(p["mc_percent"], printer.percent);
  take(p["mc_remaining_time"], printer.remainingMin);
  take(p["layer_num"], printer.layer);
  take(p["total_layer_num"], printer.totalLayers);
  take(p["nozzle_temper"], printer.nozzle);
  take(p["nozzle_target_temper"], printer.nozzleTarget);
  take(p["bed_temper"], printer.bed);
  take(p["bed_target_temper"], printer.bedTarget);
  take(p["spd_lvl"], printer.speedLvl);
  take(p["print_error"], printer.printError);
  if (!p["wifi_signal"].isNull()) printer.wifiDbm = atoi(p["wifi_signal"] | "0");   // "-49dBm"

  JsonObjectConst ams = p["ams"];
  if (!ams.isNull()) {
    if (!ams["tray_now"].isNull()) {
      int t = atoi(ams["tray_now"] | "255");          // "255" = nothing loaded
      printer.trayNow = (t >= 0 && t < 4) ? t : -1;
    }
    JsonArrayConst units = ams["ams"];
    if (!units.isNull() && units.size()) {
      for (auto& tr : printer.tray) tr.present = false;
      for (JsonObjectConst tr : units[0]["tray"].as<JsonArrayConst>()) {   // first AMS unit
        int id = atoi(tr["id"] | "-1");
        if (id < 0 || id > 3) continue;
        AmsTray& d = printer.tray[id];
        const char* type = tr["tray_type"] | "";
        d.present = type[0] != 0;
        strlcpy(d.type, type, sizeof(d.type));
        d.rgb = strtoul(String(tr["tray_color"] | "000000FF").substring(0, 6).c_str(), nullptr, 16);
        d.remain = tr["remain"] | -1;
      }
    }
  }

  if (!printer.valid && !p["gcode_state"].isNull()) printer.valid = true;

  // One-shot event when an active print ends
  bool wasActive = before == PJ_RUNNING || before == PJ_PAUSE;
  if (wasActive && (printer.job == PJ_FINISH || printer.job == PJ_FAILED)) {
    eventJob = printer.job;
    eventPending = true;
  }
  printer.version++;
}

bool bambuTakeEvent(PrinterJob& ended) {
  if (!eventPending) return false;
  eventPending = false;
  ended = eventJob;
  return true;
}

// --------------------------------------------------------------- connection
static bool connectNow() {
  snprintf(topicReport, sizeof(topicReport), "device/%s/report", bcfg.serial);
  snprintf(topicRequest, sizeof(topicRequest), "device/%s/request", bcfg.serial);

  tls.stop();
  tls.setInsecure();                 // printer uses a self-signed certificate
  tls.setHandshakeTimeout(8);
  mqtt.setServer(bcfg.ip, 8883);
  mqtt.setBufferSize(12288);         // full status is ~5 KB; leave headroom
  mqtt.setKeepAlive(30);
  mqtt.setSocketTimeout(5);
  mqtt.setCallback(onMessage);

  setLink(PL_CONNECTING, "Connecting to printer...");
  char cid[24];
  snprintf(cid, sizeof(cid), "airdeck-%04X", (uint16_t)(ESP.getEfuseMac() >> 32));
  if (!mqtt.connect(cid, "bblp", bcfg.code)) {
    int st = mqtt.state();
    setLink(PL_ERROR, st == 4 || st == 5 ? "Access code rejected" : "Printer unreachable");
    return false;
  }
  if (!mqtt.subscribe(topicReport)) {
    setLink(PL_ERROR, "Subscribe refused");
    mqtt.disconnect();
    return false;
  }
  setLink(PL_ONLINE, "Connected");
  printer.lastMsgAt = millis();
  needPushall = true;
  return true;
}

void bambuReconfigure() {
  if (mqtt.connected()) mqtt.disconnect();
  tls.stop();
  memset(&printer, 0, sizeof(printer));
  printer.trayNow = -1;
  setLink(PL_OFF, bambuActive() ? "Waiting for WiFi" : "Not set up");
  nextAttempt = 0;
  backoffMs = 5000;
}

void bambuInit() {
  buildFilter();
  bambuReconfigure();
}

void bambuLoop() {
  if (!bambuActive()) {
    if (printer.link != PL_OFF) bambuReconfigure();
    return;
  }
  if (netMode() != NET_STA) {
    if (mqtt.connected()) mqtt.disconnect();
    setLink(PL_OFF, "Waiting for WiFi");
    return;
  }

  if (!mqtt.connected()) {
    if (printer.link == PL_ONLINE) setLink(PL_ERROR, "Connection lost");
    if ((int32_t)(millis() - nextAttempt) < 0) return;
    if (connectNow()) {
      backoffMs = 5000;
    } else {
      nextAttempt = millis() + backoffMs;
      backoffMs = min<uint32_t>(backoffMs * 2, 120000);
    }
    return;
  }

  mqtt.loop();

  if (needPushall) {
    needPushall = false;
    mqtt.publish(topicRequest, "{\"pushing\":{\"sequence_id\":\"0\",\"command\":\"pushall\"}}");
  }

  if (millis() - printer.lastMsgAt > STALE_MS) {
    setLink(PL_ERROR, "No data from printer");
    mqtt.disconnect();
    nextAttempt = millis() + 2000;
  }
}
