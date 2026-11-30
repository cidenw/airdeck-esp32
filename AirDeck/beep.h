#pragma once
#include <Arduino.h>

enum BeepPattern : uint8_t { BEEP_CLICK, BEEP_OK, BEEP_PHASE_WORK, BEEP_PHASE_BREAK, BEEP_ALARM };

void beepInit();
void beepLoop();
void beepPlay(BeepPattern p);
bool beepAvailable();
