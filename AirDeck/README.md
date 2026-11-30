# AirDeck

A touchscreen ESP32 station that combines an air quality monitor, a pomodoro timer, a clock, a web dashboard and an admin page. It was rewritten from scratch for the same hardware as `air_quality_monitor.ino`.

## Hardware

| Part | Connection |
|---|---|
| ESP32 devkit | — |
| ST7789 240x320 SPI TFT | MOSI 23, MISO 19, SCLK 18, CS 5, DC 2, RST 4 |
| XPT2046 touch (shared SPI) | T_CS 21 |
| Sensirion SCD41 (CO2/T/RH) | I2C SDA 27, SCL 22, addr 0x62 |
| MQ-135 (relative VOC) | GPIO34 (ADC1) |
| optional passive buzzer | `PIN_BUZZER` in `config.h` |
| optional backlight PWM | `PIN_BACKLIGHT` in `config.h` |

> SDA was moved from GPIO21 to GPIO27. GPIO21 is the touch chip-select, and sharing it
> stopped touch from working.

## Build

- **Arduino IDE:** open `AirDeck/AirDeck.ino`. It uses your existing TFT_eSPI `User_Setup_1.h`. Required libraries are TFT_eSPI, Sensirion I2C SCD4x, PubSubClient and ArduinoJson (v7).
- **PlatformIO:** run `pio run -t upload` from the project root. The TFT config is set in `platformio.ini`.
- This board doesn't enter download mode automatically: **hold BOOT** while uploading.

On first boot AirDeck asks you to tap the four corners to calibrate touch. The old firmware's calibration was recorded while touch couldn't work, so it isn't reused. The MQ-135 baseline is kept.

If touch ever lands in the wrong place, **keep a finger on the screen while the board starts** to recalibrate. You can also use Setup > Touch > Calibrate, or the admin page.

## Device screens

Use the tab bar at the bottom to switch screens: **Air · Focus · Print · Clock · Setup**. The Print tab only appears once a printer is set up.

- **Air:** CO2 with status and a level bar, plus VOC, temperature, humidity and a focus mini-card. Tap a card to open its chart.
- **Focus:** a ring timer. Tap the ring or **Start** to start or pause. **Skip** moves to the next phase. Tap **Reset** to reset the phase, or hold it to reset all cycles.
- **Chart:** 4 hours of history, one point per minute, for CO2, temperature, humidity or VOC. Open it by tapping a card on Air. There's no Chart tab.
- **Print:** Bambu Lab printer status: state, job name, progress ring with layer count, time left and finish time, nozzle and bed temperatures, and AMS swatches in the real filament colours. The loaded slot is outlined.
- **Clock:** an NTP clock with an air summary and any running timer.
- **Setup:** seven pages. Use `<` and `>` to move between them, `-`/`+` (hold to repeat) to change values, and switches to toggle options.
  - Display: brightness, screen-off timeout, accent colour, start screen, 24h clock, colour inversion
  - Touch: press force, long-press time, debounce, click sound, calibrate, touch test
  - Focus timer: durations, cycles, auto-start
  - Air: CO2 thresholds, temperature offset, Fahrenheit, CO2 alarm, VOC re-learn
  - Printer: show/hide, connection status, IP, current job, reconnect
  - System: WiFi, IP, hostname, firmware, restart (hold)
  - Advanced: flip screen, sounds, factory reset (hold)

## Bambu Lab printer

AirDeck reads printer status over the printer's local MQTT service (TLS port 8883, user `bblp`, password = LAN access code). It's **read-only**: it never sends print or control commands.

Tested on a P1S running the latest firmware (November 2026) in normal cloud mode. **Developer Mode and LAN Only aren't needed**, so Bambu Handy and the cloud keep working.

1. On the printer, note the **IP** and **access code** (Settings → WLAN) and the **serial** (Settings → Device).
2. Go to **Admin → 3D printer (Bambu Lab)**, tick **Show printer**, enter the IP, serial and access code, then click **Save**.
3. The **Print** tab appears on the device, and a printer card appears on the web dashboard.

While a print runs, the top bar shows `Print 42% 1h15` on every other screen. When it finishes or fails, a banner wakes the screen. To check from a PC, run `python tools/bambu_mqtt_test.py --watch`.

P1-series printers allow only a few local connections at a time. If Home Assistant or another tool is also connected, one of them may get refused.

## Web

- `http://airdeck.local/` shows live data, a history chart and a pomodoro remote that stays in sync with the device. The browser beeps when a phase ends.
- `http://airdeck.local/admin` holds every setting (including the printer), plus CO2 forced calibration, VOC re-learn, touch calibration, restart, factory reset and firmware upload (OTA). Updates keep your settings.
  The login is user `admin`, password `airdeck`. **Change it.**
- **First boot / no WiFi:** join the `AirDeck-XXXX` hotspot (password `airdeck123`). The admin page opens as a captive portal. Enter your WiFi details and the device restarts.

## API

`GET /api/state` (includes a `printer` object), `GET /api/history`, `POST /api/pomo action=toggle|start|pause|reset|resetall|skip|phase&p=0..2`,
and (with auth) `GET/POST /api/settings`, `POST /api/action a=restart|voc|frc&ppm=|touchcal|pomoreset|factory`, `POST /update`.
