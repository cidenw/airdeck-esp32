/*
  AirDeck - ESP32 touch air-quality station
  ------------------------------------------
  Hardware (same as the original air_quality_monitor sketch):
    ESP32 devkit, ST7789 240x320 SPI TFT + XPT2046 touch (TFT_eSPI),
    Sensirion SCD41 (CO2 / temp / humidity, I2C), MQ-135 (relative VOC, GPIO34)

  Screens (tab bar at the bottom):
    Air    - live dashboard, tap a card to open its chart
    Focus  - pomodoro timer (tap ring = start/pause, hold = reset cycles)
    Chart  - 4 h history for CO2 / temp / humidity / VOC
    Clock  - big NTP clock with air summary
    Setup  - on-device settings: display, touch, focus, air, system

  Web:
    http://airdeck.local/        dashboard + pomodoro remote
    http://airdeck.local/admin   all settings, calibration, OTA (user "admin")
  No WiFi configured? Join hotspot "AirDeck-XXXX" (pass airdeck123) and the
  admin page opens automatically.

  Libraries: TFT_eSPI, Sensirion I2C SCD4x (+ Sensirion Core). Everything else
  ships with the ESP32 Arduino core.
*/

#include <FS.h>
#include <SPIFFS.h>
#include "config.h"
#include "settings.h"
#include "sensors.h"
#include "pomodoro.h"
#include "touch.h"
#include "beep.h"
#include "net.h"
#include "web.h"
#include "ui.h"
#include "bambu.h"

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.printf("\n%s v%s\n", FW_NAME, FW_VERSION);

  if (!SPIFFS.begin()) {
    Serial.println("[fs] formatting SPIFFS");
    SPIFFS.format();
    SPIFFS.begin();
  }

  settingsLoad();
  beepInit();
  sensorsInit();            // before the TFT, same order as the old sketch (see GPIO21 note in config.h)
  uiInit();                 // splash screen
  touchBegin(false);        // loads calibration or runs it
  pomoInit();
  netInit();
  webInit();
  bambuInit();
  uiRequestRedraw();
}

void loop() {
  sensorsLoop();
  pomoLoop();
  netLoop();
  webLoop();
  bambuLoop();
  uiLoop();
  beepLoop();
  settingsLoop();
  delay(2);
}
