# Materials

## Required

| Qty | Part | Details |
|---|---|---|
| 1 | ESP32 devkit | ESP32-WROOM-32 (ESP32-D0WD-V3), CP2102 USB-serial, 30 or 38 pin |
| 1 | SPI TFT display with touch | 240×320, ST7789 driver, XPT2046 resistive touch (2.4"–2.8" modules) |
| 1 | Sensirion SCD41 breakout | true NDIR CO2 400–5000 ppm, plus temperature and humidity, I2C 0x62 |
| 1 | MQ-135 gas sensor module | module with A0/D0 outputs and an onboard load resistor |
| 1 | 5V power supply | ≥ 1A, 2A recommended. USB power alone browns out with WiFi on |
| 1 | USB **data** cable | for flashing. Charge-only cables don't show up as a COM port |
| ~20 | Jumper wires | female-female for module-to-devkit, or a breadboard |

## Recommended

| Qty | Part | Why |
|---|---|---|
| 1 | 10 kΩ resistor | MQ-135 voltage divider (top) |
| 1 | 20 kΩ resistor | MQ-135 voltage divider (bottom). Keeps GPIO34 under 3.3V |
| 1 | 470–1000 µF electrolytic capacitor, ≥ 10V | across 5V and GND, smooths WiFi current spikes |
| 1 | Stylus | resistive touch and corner calibration are much more accurate with one |

## Optional

| Qty | Part | Why |
|---|---|---|
| 1 | Passive piezo buzzer | tap clicks, pomodoro chimes, CO2 alarm (GPIO25) |
| 1 | Enclosure | keep the SCD41 out of the ESP32's heat, with vents near both sensors |

## Software

| Item | Version used |
|---|---|
| PlatformIO, espressif32 platform | 6.12.0 (Arduino core 2.0.x) |
| Arduino IDE ESP32 core (alternative) | 3.3.4 |
| TFT_eSPI | 2.5.43 |
| Sensirion I2C SCD4x (+ Sensirion Core) | 1.x |
| PubSubClient | 2.8 |
| ArduinoJson | 7.x |

## Optional integrations

| Item | Notes |
|---|---|
| Bambu Lab 3D printer (P1S tested) | same network as AirDeck, read-only status over local MQTT |
