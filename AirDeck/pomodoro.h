#pragma once
#include <Arduino.h>

enum PomoPhase : uint8_t { PH_WORK, PH_SHORT, PH_LONG };

struct Pomodoro {
  PomoPhase phase;
  bool      running;
  uint32_t  remainingMs;
  uint8_t   cycle;          // work sessions finished in the current set
  uint16_t  completedToday; // finished work sessions since boot
  uint32_t  focusMsToday;
  uint32_t  version;        // bumps on any state change (for UI/web refresh)
};

extern Pomodoro pomo;

void        pomoInit();
void        pomoLoop();
void        pomoToggle();
void        pomoStart();
void        pomoPause();
void        pomoReset();     // reset current phase timer
void        pomoResetAll();  // back to first work session
void        pomoSkip();      // jump to next phase
void        pomoSetPhase(PomoPhase p);
void        pomoSettingsChanged();
uint32_t    pomoDurationMs(PomoPhase p);
const char* pomoPhaseName(PomoPhase p);
bool        pomoTakeFinished(PomoPhase& finished); // one-shot event for alerts
