#pragma once
#include <Arduino.h>

enum TouchType : uint8_t {
  T_NONE,
  T_DOWN,    // finger just landed (for pressed-state feedback)
  T_TAP,     // short press released
  T_LONG,    // held for cfg.longPressMs (fires once)
  T_REPEAT,  // keeps firing while held after a long press (for +/- buttons)
};

struct TouchEvent {
  TouchType type;
  int16_t   x, y;
};

void       touchBegin(bool forceCalibration);
void       touchCalibrate();          // interactive 4-corner calibration, saved to SPIFFS
TouchEvent touchPoll();
bool       touchIsDown();
uint16_t   touchLastZ();              // last raw pressure (for the touch test screen)
void       touchSuppressUntilRelease();
