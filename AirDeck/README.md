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

- **Arduino IDE:** open `AirDeck/AirDeck.ino`. It uses your existing TFT_eSPI `User_Setup_1.h`. Required libraries are TFT_eSPI and Sensirion I2C SCD4x.
- **PlatformIO:** run `pio run -t upload` from the project root. The TFT config is set in `platformio.ini`.
- This board doesn't enter download mode automatically: **hold BOOT** while uploading.

On first boot AirDeck asks you to tap the four corners to calibrate touch. The old firmware's calibration was recorded while touch couldn't work, so it isn't reused. The MQ-135 baseline is kept.

If touch ever lands in the wrong place, **keep a finger on the screen while the board starts** to recalibrate. You can also use Setup > Touch > Calibrate, or the admin page.

## Device screens

Use the tab bar at the bottom to switch screens.

- **Air:** CO2 with status and a level bar, plus VOC, temperature, humidity and a focus mini-card. Tap a card to open its chart.
- **Focus:** a ring timer. Tap the ring or **Start** to start or pause. **Skip** moves to the next phase. Tap **Reset** to reset the phase, or hold it to reset all cycles.
- **Chart:** 4 hours of history, one point per minute, for CO2, temperature, humidity or VOC.
- **Clock:** an NTP clock with an air summary and any running timer.
- **Setup:** six pages. Use `<` and `>` to move between them, `-`/`+` (hold to repeat) to change values, and switches to toggle options.
  - Display: brightness, screen-off timeout, accent colour, start screen, 24h clock, colour inversion
  - Touch: press force, long-press time, debounce, click sound, calibrate, touch test
  - Focus timer: durations, cycles, auto-start
  - Air: CO2 thresholds, temperature offset, Fahrenheit, CO2 alarm, VOC re-learn
  - System: WiFi, IP, hostname, firmware, restart (hold)
  - Advanced: flip screen, sounds, factory reset (hold)

## Web

- `http://airdeck.local/` shows live data, a history chart and a pomodoro remote that stays in sync with the device. The browser beeps when a phase ends.
- `http://airdeck.local/admin` holds every setting, plus CO2 forced calibration, VOC re-learn, touch calibration, restart, factory reset and firmware upload (OTA).
  The login is user `admin`, password `airdeck`. **Change it.**
- **First boot / no WiFi:** join the `AirDeck-XXXX` hotspot (password `airdeck123`). The admin page opens as a captive portal. Enter your WiFi details and the device restarts.

## API

`GET /api/state`, `GET /api/history`, `POST /api/pomo action=toggle|start|pause|reset|resetall|skip|phase&p=0..2`,
and (with auth) `GET/POST /api/settings`, `POST /api/action a=restart|voc|frc&ppm=|touchcal|pomoreset|factory`, `POST /update`.
