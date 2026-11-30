#include "beep.h"
#include "config.h"

// Tiny non-blocking tone sequencer for an optional passive buzzer.
struct Note { uint16_t freq; uint16_t ms; };   // freq 0 = silence

static const Note P_CLICK[]  = { {2600, 12} };
static const Note P_OK[]     = { {1800, 40}, {0, 30}, {2400, 60} };
static const Note P_WORK[]   = { {1200, 120}, {0, 60}, {1600, 120}, {0, 60}, {2000, 220} };
static const Note P_BREAK[]  = { {2000, 120}, {0, 60}, {1600, 120}, {0, 60}, {1200, 220} };
static const Note P_ALARM[]  = { {2800, 200}, {0, 100}, {2800, 200}, {0, 100}, {2800, 200} };

static const Note* seq = nullptr;
static uint8_t  seqLen = 0, seqPos = 0;
static uint32_t noteStart = 0;

bool beepAvailable() { return PIN_BUZZER >= 0; }

void beepInit() {
#if PIN_BUZZER >= 0
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);
#endif
}

static void startNote() {
#if PIN_BUZZER >= 0
  if (seq[seqPos].freq) tone(PIN_BUZZER, seq[seqPos].freq);
  else noTone(PIN_BUZZER);
#endif
  noteStart = millis();
}

void beepPlay(BeepPattern p) {
#if PIN_BUZZER >= 0
  switch (p) {
    case BEEP_CLICK:       seq = P_CLICK; seqLen = sizeof(P_CLICK) / sizeof(Note); break;
    case BEEP_OK:          seq = P_OK;    seqLen = sizeof(P_OK) / sizeof(Note); break;
    case BEEP_PHASE_WORK:  seq = P_WORK;  seqLen = sizeof(P_WORK) / sizeof(Note); break;
    case BEEP_PHASE_BREAK: seq = P_BREAK; seqLen = sizeof(P_BREAK) / sizeof(Note); break;
    case BEEP_ALARM:       seq = P_ALARM; seqLen = sizeof(P_ALARM) / sizeof(Note); break;
  }
  seqPos = 0;
  startNote();
#else
  (void)p;
#endif
}

void beepLoop() {
#if PIN_BUZZER >= 0
  if (!seq) return;
  if (millis() - noteStart < seq[seqPos].ms) return;
  seqPos++;
  if (seqPos >= seqLen) {
    noTone(PIN_BUZZER);
    seq = nullptr;
    return;
  }
  startNote();
#endif
}
