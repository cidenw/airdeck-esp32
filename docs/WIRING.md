# Wiring

Pin numbers are ESP32 **GPIO** numbers. On most devkits the board label is the same number, sometimes with a `D` or `G` prefix (`D34`, `G34`).

```
              ESP32 devkit, 30-pin (antenna up, USB down)
                 ┌───────────────────────────┐
                 │ EN                    23  │── MOSI: TFT SDI + T_DIN
                 │ VP (36)               22  │── SCL: SCD41
                 │ VN (39)               TX  │
  MQ-135 A0 ─────│ 34                    RX  │
                 │ 35                    21  │── T_CS: touch only
                 │ 32                    19  │── MISO: TFT SDO + T_DO
                 │ 33                    18  │── SCK: TFT SCK + T_CLK
  (buzzer) ──────│ 25 (optional)          5  │── TFT CS
                 │ 26                    17  │
  SCD41 SDA ─────│ 27                    16  │
                 │ 14                     4  │── TFT RESET
                 │ 12                     2  │── TFT DC
                 │ 13                    15  │
  all GNDs ──────│ GND                  GND  │
  5V supply ─────│ VIN                  3V3  │── TFT VCC + LED, SCD41 VDD
                 └───────────[USB]───────────┘
```

This is the common 30-pin layout. 38-pin boards and other brands order the pins differently, so **always go by the printed labels**, not by position.

## Display: ST7789 240×320 SPI TFT with XPT2046 touch

| Display pin | ESP32 | Notes |
|---|---|---|
| VCC | 3V3 | or 5V if your module has an onboard regulator |
| GND | GND | |
| CS | GPIO5 | |
| RESET | GPIO4 | |
| DC / RS | GPIO2 | |
| SDI / MOSI | GPIO23 | |
| SCK | GPIO18 | |
| LED / BL | 3V3 | or a GPIO if you set `PIN_BACKLIGHT` for dimming |
| SDO / MISO | GPIO19 | |
| T_CLK | GPIO18 | shared with SCK |
| T_CS | **GPIO21** | must not be shared with anything |
| T_DIN | GPIO23 | shared with MOSI |
| T_DO | GPIO19 | shared with MISO |
| T_IRQ | not connected | |

These match the TFT_eSPI setup `User_Setup_1.h` and the build flags in `platformio.ini`.

## SCD41 (CO2, temperature, humidity), I2C

| SCD41 pin | ESP32 | Notes |
|---|---|---|
| VDD / VIN | 3V3 | |
| GND | GND | |
| SDA | **GPIO27** | was GPIO21, see below |
| SCL | GPIO22 | |

Breakout boards normally include I2C pull-up resistors. Keep the sensor a few cm away from the ESP32 and display. Their heat makes it read high, so correct the reading with **Temperature offset** in settings.

> **Why GPIO27:** the original wiring put SDA on GPIO21, the same pin as touch T_CS. Only one of
> the two could work at a time, and touch never registered a press. With SDA on GPIO27, touch and
> CO2 work together. This was confirmed with the `diag/` sketch: 75 touches and 12 CO2 readings
> with zero errors.

## MQ-135 (relative VOC), analog

| MQ-135 pin | ESP32 | Notes |
|---|---|---|
| VCC | VIN / 5V | the heater needs 5V |
| GND | GND | |
| A0 / AO | GPIO34 | ADC1 pin, so it works while WiFi is on |
| D0 / DO | not connected | |

**Recommended: voltage divider.** Powered from 5V, the A0 output can exceed the 3.3V that GPIO34 tolerates. Alcohol vapour drove it to full scale (4088 of 4095) during testing.

```
MQ-135 A0 ──[ 10 kΩ ]──┬── GPIO34
                       │
                    [ 20 kΩ ]
                       │
                      GND
```

This scales 5V down to 3.3V. Use **Re-learn VOC baseline** afterwards.

In clean air this module's output is below the ESP32 ADC's ~0.1V floor, so it reads **0**. That's normal, and VOC is calculated relative to that baseline. A new MQ-135 needs **24–48 h of burn-in** before its readings settle.

## Power

| Supply | Result |
|---|---|
| USB only (PC port / hub) | ❌ brownout resets every few seconds once WiFi starts |
| **5V supply into VIN / 5V pin** | ✅ stable |

The WiFi radio's start-up current, the MQ-135 heater (~150 mA) and the display backlight together are more than a USB port can supply. Use a **5V ≥ 1A (2A recommended)** supply on VIN, with GND shared by everything.

USB is still needed for flashing and the serial log. Hold the **BOOT** button during uploads, because this board doesn't enter download mode by itself.

## Optional

| Part | ESP32 | Firmware |
|---|---|---|
| Passive piezo buzzer | `+` → GPIO25, `−` → GND | set `PIN_BUZZER 25` in `AirDeck/config.h` |
| Backlight dimming | display LED → a free GPIO | set `PIN_BACKLIGHT` in `AirDeck/config.h` |

Free GPIOs on a classic devkit: 13, 14, 15, 16, 17, 25, 26, 32, 33. Avoid 0, 2, 12 and 15 for anything that pulls them at boot.
