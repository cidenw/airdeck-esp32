#include "touch.h"
#include "settings.h"
#include "config.h"
#include "ui.h"
#include <FS.h>
#include <SPIFFS.h>

static bool     down = false;          // debounced state
static bool     longFired = false;
static bool     suppress = false;
static uint32_t downAt = 0, lastSeenAt = 0, lastRepeat = 0;
static int16_t  downX = 0, downY = 0, curX = 0, curY = 0;
static uint16_t lastZ = 0;

static const char* calFile() { return cfg.flipScreen ? CAL_FILE_ROT0 : CAL_FILE_ROT2; }

void touchCalibrate() {
  uint16_t cal[5];
  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Touch calibration", 120, 130, 4);
  tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  tft.drawString("Tap each arrow corner", 120, 165, 2);
  tft.drawString("precisely with a stylus", 120, 185, 2);
  tft.calibrateTouch(cal, TFT_MAGENTA, TFT_BLACK, 15);
  tft.setTouch(cal);

  fs::File f = SPIFFS.open(calFile(), "w");
  if (f) { f.write((const uint8_t*)cal, sizeof(cal)); f.close(); }
  Serial.println("[touch] calibration saved");
  touchSuppressUntilRelease();
}

void touchBegin(bool force) {
  uint16_t cal[5];
  bool ok = false;

  // Escape hatch: keep a finger on the screen while it boots to recalibrate,
  // even if a bad calibration makes the on-screen Calibrate button unreachable.
  if (!force && tft.getTouchRawZ() > 300) {
    delay(300);
    if (tft.getTouchRawZ() > 300) {
      Serial.println("[touch] screen held at boot, recalibrating");
      force = true;
    }
  }

  if (!force && SPIFFS.exists(calFile())) {
    fs::File f = SPIFFS.open(calFile(), "r");
    if (f && f.readBytes((char*)cal, sizeof(cal)) == sizeof(cal)) ok = true;
    f.close();
  }
  if (ok) {
    tft.setTouch(cal);
    Serial.println("[touch] calibration loaded");
  } else {
    touchCalibrate();
  }
}

void touchSuppressUntilRelease() { suppress = true; }
bool touchIsDown() { return down; }
uint16_t touchLastZ() { return lastZ; }

TouchEvent touchPoll() {
  TouchEvent ev{T_NONE, 0, 0};
  uint16_t x, y;
  uint32_t now = millis();

  bool raw = tft.getTouch(&x, &y, cfg.touchThreshold);
  lastZ = tft.getTouchRawZ();

  if (raw) {
    lastSeenAt = now;
    curX = x; curY = y;
    if (!down) {
      down = true;
      longFired = false;
      downAt = now;
      downX = x; downY = y;
      if (!suppress) { ev = {T_DOWN, downX, downY}; }
      return ev;
    }
    if (suppress) return ev;
    if (!longFired && now - downAt >= cfg.longPressMs) {
      longFired = true;
      lastRepeat = now;
      return {T_LONG, downX, downY};
    }
    if (longFired && now - lastRepeat >= 120) {
      lastRepeat = now;
      return {T_REPEAT, downX, downY};
    }
    return ev;
  }

  // Resistive panels drop out for a few ms mid-press: only treat it as a
  // release after the debounce window.
  if (down && now - lastSeenAt >= cfg.touchDebounce) {
    down = false;
    bool wasSuppressed = suppress;
    suppress = false;
    if (!wasSuppressed && !longFired && (lastSeenAt - downAt) >= 15) {
      return {T_TAP, downX, downY};
    }
  }
  return ev;
}
