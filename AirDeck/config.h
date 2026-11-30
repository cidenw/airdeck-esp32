#pragma once
#include <Arduino.h>

// ======================================================================
//  AirDeck - multi-purpose air quality / focus / clock station
//  Build-time hardware configuration. Runtime options live in settings.
// ======================================================================

#define FW_NAME     "AirDeck"
#define FW_VERSION  "1.1.0"

// ---------------------------------------------------------------------
// Pins - taken from your existing sketch + TFT_eSPI User_Setup_1.h
//
//   Display  ST7789 240x320 (SPI)  MOSI 23  MISO 19  SCLK 18  CS 5  DC 2  RST 4
//   Touch    XPT2046 (shared SPI)  T_CS 21            <- set in TFT_eSPI setup
//   SCD41    I2C                   SDA 27  SCL 22     (moved off GPIO21, which is T_CS)
//   MQ-135   analog                GPIO34 (ADC1, safe with WiFi)
//
// SDA used to share GPIO21 with touch CS, which made touch unusable
// (confirmed with the diag sketch). Free pins on a classic ESP32 devkit:
// 13 14 15 16 17 25 26 32 33
// ---------------------------------------------------------------------
#ifndef PIN_I2C_SDA
#define PIN_I2C_SDA   27
#endif
#ifndef PIN_I2C_SCL
#define PIN_I2C_SCL   22
#endif
#define PIN_MQ135     34

// Optional extras. Leave at -1 if not wired.
#define PIN_BUZZER    -1     // passive buzzer for pomodoro / CO2 alarms
#define PIN_BACKLIGHT -1     // TFT LED pin, if driven by a GPIO (enables dimming)

#define SCD41_ADDR    0x62

// ---------------------------------------------------------------------
// Files on SPIFFS. Touch calibration uses new names: the old firmware's
// /TouchCalDataAQ was recorded while touch was blocked by the GPIO21 clash,
// so it is garbage. AirDeck asks for a fresh 4-corner calibration once.
// ---------------------------------------------------------------------
#define CAL_FILE_ROT2   "/airdeck_cal_r2"
#define CAL_FILE_ROT0   "/airdeck_cal_r0"
#define BASELINE_FILE   "/mq135_baseline"

// ---------------------------------------------------------------------
// Timing
// ---------------------------------------------------------------------
#define SCD_POLL_MS          1000UL
#define SCD_STALE_MS         30000UL   // re-init sensor if no data this long
#define MQ_SAMPLE_MS         200UL
#define MQ_BASELINE_MS       10000UL
#define HISTORY_LEN          240
#define HISTORY_INTERVAL_MS  60000UL   // 240 x 1 min = 4 h of history

// ---------------------------------------------------------------------
// Network
// ---------------------------------------------------------------------
#define AP_PASSWORD     "airdeck123"   // fallback hotspot password (>= 8 chars)
#define ADMIN_USER      "admin"
#define WIFI_CONNECT_TIMEOUT_MS 20000UL
