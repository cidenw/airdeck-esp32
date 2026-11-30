# AirDeck: ESP32 touch air-quality station

A touchscreen ESP32 desk device that combines:

- **Air quality monitoring:** CO2, temperature and humidity (Sensirion SCD41), plus a relative VOC index (MQ-135), with 4-hour charts
- **Pomodoro focus timer:** ring display, cycles and long breaks, controllable from the device or a browser
- **Clock:** synced over NTP with time-zone presets
- **Bambu Lab printer status:** progress ring, time left, temperatures and AMS colours for a P1S (or other Bambu printer) on the same network, read-only, no Developer Mode needed
- **Web dashboard:** live readings, history chart and pomodoro remote at `http://airdeck.local`
- **Admin page:** every setting, CO2 and VOC calibration, touch calibration and over-the-air firmware updates
- **On-device touch settings:** display, touch sensitivity, focus timer, air thresholds and system info

## Photos

| Air dashboard | Focus timer | Chart |
|---|---|---|
| ![Air dashboard](docs/photos/airdeck-6.jpg) | ![Focus timer](docs/photos/airdeck-2.jpg) | ![VOC chart](docs/photos/airdeck-3.jpg) |

| Clock | Touch settings | In its 3D-printed case |
|---|---|---|
| ![Clock](docs/photos/airdeck-4.jpg) | ![Settings](docs/photos/airdeck-5.jpg) | ![Dashboard](docs/photos/airdeck-1.jpg) |

## Repository layout

| Path | What |
|---|---|
| [`AirDeck/`](AirDeck/) | the firmware (Arduino sketch folder, also built by PlatformIO). See [AirDeck/README.md](AirDeck/README.md) for screens, web pages and API |
| [`docs/WIRING.md`](docs/WIRING.md) | full pinout, diagram, power and voltage-divider notes |
| [`docs/MATERIALS.md`](docs/MATERIALS.md) | parts list |
| [`docs/TROUBLESHOOTING.md`](docs/TROUBLESHOOTING.md) | every problem hit during bring-up and its fix |
| [`diag/`](diag/) | touch + I2C diagnostic sketch (separate PlatformIO project) |
| [`tools/bambu_mqtt_test.py`](tools/bambu_mqtt_test.py) | PC-side check that your Bambu printer serves local status; `--watch` for a live view |
| `platformio.ini` | build config for `AirDeck/`, including the TFT_eSPI pins |
| `*.cpp` (root) | the original air-quality and colour-picker sketches AirDeck replaces |

## Quick start

1. Wire it up as in [docs/WIRING.md](docs/WIRING.md). Power from **5V on VIN**, not USB alone.
2. Build and flash. **Hold BOOT** during the upload:
   ```
   pio run -t upload
   ```
   Or open `AirDeck/AirDeck.ino` in the Arduino IDE with TFT_eSPI, Sensirion I2C SCD4x, PubSubClient and ArduinoJson (v7) installed.
3. On first boot, tap the four corner arrows to calibrate touch.
4. Join the `AirDeck-XXXX` hotspot (password `airdeck123`). The admin page opens automatically. Log in as `admin` / `airdeck`, enter your WiFi details and **change the admin password**.
5. Open `http://airdeck.local`.
6. Optional: add your Bambu Lab printer under **Admin → 3D printer**. See [AirDeck/README.md](AirDeck/README.md#bambu-lab-printer).

Later updates install over WiFi: **Admin → Firmware update**, then upload `.pio/build/esp32dev/firmware.bin`.

## License

[MIT](LICENSE)
