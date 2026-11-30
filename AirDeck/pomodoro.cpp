#include "pomodoro.h"
#include "settings.h"

Pomodoro pomo;

static uint32_t  lastTick = 0;
static bool      finishedFlag = false;
static PomoPhase finishedPhase = PH_WORK;
static uint8_t   prevW, prevS, prevL;   // durations before the last settings change

uint32_t pomoDurationMs(PomoPhase p) {
  uint8_t m = p == PH_WORK ? cfg.pomoWork : p == PH_SHORT ? cfg.pomoShort : cfg.pomoLong;
  return (uint32_t)max<uint8_t>(m, 1) * 60000UL;
}

const char* pomoPhaseName(PomoPhase p) {
  switch (p) {
    case PH_WORK:  return "FOCUS";
    case PH_SHORT: return "SHORT BREAK";
    default:       return "LONG BREAK";
  }
}

void pomoInit() {
  memset(&pomo, 0, sizeof(pomo));
  pomo.phase = PH_WORK;
  pomo.remainingMs = pomoDurationMs(PH_WORK);
  prevW = cfg.pomoWork; prevS = cfg.pomoShort; prevL = cfg.pomoLong;
}

static PomoPhase nextPhase() {
  if (pomo.phase != PH_WORK) return PH_WORK;
  return (pomo.cycle >= cfg.pomoCycles) ? PH_LONG : PH_SHORT;
}

static void advance(bool completed) {
  if (pomo.phase == PH_WORK && completed) {
    pomo.cycle++;
    pomo.completedToday++;
  }
  PomoPhase n = nextPhase();
  if (pomo.phase == PH_LONG) pomo.cycle = 0;   // a long break closes the set
  pomo.phase = n;
  pomo.remainingMs = pomoDurationMs(n);
  pomo.running = completed && cfg.pomoAutoStart;
  lastTick = millis();
  pomo.version++;
}

void pomoLoop() {
  uint32_t now = millis();
  if (!pomo.running) { lastTick = now; return; }
  uint32_t dt = now - lastTick;
  if (dt < 50) return;
  lastTick = now;

  if (pomo.phase == PH_WORK) pomo.focusMsToday += min(dt, pomo.remainingMs);

  if (dt >= pomo.remainingMs) {
    finishedPhase = pomo.phase;
    finishedFlag = true;
    advance(true);
  } else {
    pomo.remainingMs -= dt;
  }
}

void pomoStart()  { if (!pomo.running) { pomo.running = true;  lastTick = millis(); pomo.version++; } }
void pomoPause()  { if (pomo.running)  { pomoLoop(); pomo.running = false; pomo.version++; } }
void pomoToggle() { pomo.running ? pomoPause() : pomoStart(); }

void pomoReset() {
  pomo.running = false;
  pomo.remainingMs = pomoDurationMs(pomo.phase);
  pomo.version++;
}

void pomoResetAll() {
  pomo.running = false;
  pomo.phase = PH_WORK;
  pomo.cycle = 0;
  pomo.remainingMs = pomoDurationMs(PH_WORK);
  pomo.version++;
}

void pomoSkip() { advance(false); }

void pomoSetPhase(PomoPhase p) {
  pomo.phase = p;
  pomo.running = false;
  pomo.remainingMs = pomoDurationMs(p);
  pomo.version++;
}

void pomoSettingsChanged() {
  // If idle at the start of a phase, pick up the new duration.
  // Running or part-way timers are left alone (just clamped).
  uint8_t prev = pomo.phase == PH_WORK ? prevW : pomo.phase == PH_SHORT ? prevS : prevL;
  bool untouched = !pomo.running && pomo.remainingMs == (uint32_t)prev * 60000UL;
  uint32_t d = pomoDurationMs(pomo.phase);
  if (untouched || pomo.remainingMs > d) pomo.remainingMs = d;
  prevW = cfg.pomoWork; prevS = cfg.pomoShort; prevL = cfg.pomoLong;
  pomo.version++;
}

bool pomoTakeFinished(PomoPhase& finished) {
  if (!finishedFlag) return false;
  finishedFlag = false;
  finished = finishedPhase;
  return true;
}
