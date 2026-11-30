#include "ui.h"
#include "config.h"
#include "settings.h"
#include "sensors.h"
#include "pomodoro.h"
#include "touch.h"
#include "beep.h"
#include "net.h"
#include "bambu.h"
#include <time.h>

TFT_eSPI tft;
static TFT_eSprite spr(&tft);

// ====================================================================
// Layout constants (portrait 240x320)
// ====================================================================
static const int16_t W = 240, H = 320;
static const int16_t TOP_H = 24;
static const int16_t NAV_Y = 288, NAV_H = 32;

static const uint16_t ACCENTS[] = {
  RGB565(0, 200, 190),   // teal
  RGB565(64, 140, 255),  // blue
  RGB565(160, 110, 255), // purple
  RGB565(255, 140, 40),  // orange
  RGB565(255, 80, 160),  // pink
  RGB565(90, 220, 100),  // green
};
static const char* ACCENT_NAMES[] = { "Teal", "Blue", "Purple", "Orange", "Pink", "Green" };

uint16_t    uiAccent() { return ACCENTS[cfg.accent % 6]; }
const char* accentName(uint8_t i) { return ACCENT_NAMES[i % 6]; }

// ====================================================================
// State
// ====================================================================
static uint8_t  screen = SCR_HOME;
static bool     fullRedraw = true;
static bool     displayApplyPending = false;
static bool     calPending = false;
static bool     sleeping = false;
static uint32_t lastActivity = 0;
static uint32_t lastFrame = 0;

static char     toastMsg[40] = "";
static uint16_t toastColor = 0;
static uint32_t toastUntil = 0;
static bool     toastOnScreen = false;

static bool     co2AlarmLatched = false;
static uint8_t  chartMetric = 0;    // 0 CO2, 1 temp, 2 hum, 3 VOC
static uint8_t  setupPage = 0;

// change-detection signatures per drawn element
static char sigTop[48], sigCard[6][64], sigFocus[48], sigClock[80];
static uint32_t sigChartSeq = 0xFFFFFFFF;
static int16_t  ringDeg = -1;
static uint16_t ringCol = 0;
static uint32_t focusVer = 0xFFFFFFFF;
static char     sigPrint[160];
static int16_t  prRingDeg = -1;

static void invalidate() {
  sigTop[0] = 0; sigFocus[0] = 0; sigClock[0] = 0;
  for (auto& s : sigCard) s[0] = 0;
  sigChartSeq = 0xFFFFFFFF;
  ringDeg = -1;
  sigPrint[0] = 0;
  prRingDeg = -1;
  focusVer = 0xFFFFFFFF;
}

void uiRequestRedraw()       { fullRedraw = true; }
void uiRequestDisplayApply() { displayApplyPending = true; }
void uiRequestCalibration()  { calPending = true; }

void uiToast(const char* msg, uint16_t color, uint32_t ms) {
  strlcpy(toastMsg, msg, sizeof(toastMsg));
  toastColor = color;
  toastUntil = millis() + ms;
  sigTop[0] = 0;
}

// ====================================================================
// Drawing helpers
// ====================================================================
static inline bool hit(const TouchEvent& e, int x, int y, int w, int h) {
  return e.x >= x && e.x < x + w && e.y >= y && e.y < y + h;
}

static uint16_t levelColor(AirLevel l) {
  switch (l) {
    case AIR_GOOD: return C_GOOD;
    case AIR_WARN: return C_WARN;
    case AIR_BAD:  return C_BAD;
    default:       return C_MUTED;
  }
}

static uint16_t phaseColor(PomoPhase p) {
  if (p == PH_WORK)  return uiAccent();
  if (p == PH_SHORT) return C_GOOD;
  return C_BLUE;
}

// Start an off-screen sprite. Falls back to drawing direct if out of RAM.
static TFT_eSPI* canvas = &tft;
static int16_t   cvX = 0, cvY = 0;     // offset when drawing direct
static int16_t   cvPushX = 0, cvPushY = 0;
static bool      cvSprite = false;

static void canvasBegin(int x, int y, int w, int h, uint16_t bg) {
  spr.setColorDepth(16);
  if (spr.createSprite(w, h)) {
    canvas = &spr; cvSprite = true; cvX = 0; cvY = 0;
    spr.fillSprite(bg);
  } else {
    canvas = &tft; cvSprite = false; cvX = x; cvY = y;
    tft.fillRect(x, y, w, h, bg);
  }
  canvas->setTextDatum(TL_DATUM);
  canvas->setTextPadding(0);
  cvPushX = x; cvPushY = y;
}

static void canvasEnd() {
  if (cvSprite) { spr.pushSprite(cvPushX, cvPushY); spr.deleteSprite(); }
  canvas = &tft; cvSprite = false; cvX = cvY = 0;
}

// text on the active canvas (coords are canvas-local)
static void ctext(const char* s, int x, int y, uint8_t font, uint16_t fg, uint16_t bg, uint8_t datum = TL_DATUM) {
  canvas->setTextDatum(datum);
  canvas->setTextColor(fg, bg);
  canvas->drawString(s, x + cvX, y + cvY, font);
}

static void cround(int x, int y, int w, int h, int r, uint16_t c) {
  canvas->fillRoundRect(x + cvX, y + cvY, w, h, r, c);
}

static void degreeMark(int x, int y, uint16_t c) {
  canvas->drawCircle(x + cvX, y + cvY, 2, c);
}

static void button(int x, int y, int w, int h, const char* label, uint16_t fg, uint16_t bg, uint8_t font = 2) {
  tft.fillRoundRect(x, y, w, h, 8, bg);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(fg, bg);
  tft.drawString(label, x + w / 2, y + h / 2 + 1, font);
}

static void fmtTemp(char* buf, size_t n, float c) {
  snprintf(buf, n, "%.1f", displayTemp(c));
}

static void fmtClock(char* buf, size_t n, bool withSec) {
  if (!timeValid()) { strlcpy(buf, withSec ? "--:--:--" : "--:--", n); return; }
  time_t t = time(nullptr);
  struct tm tm; localtime_r(&t, &tm);
  int h = tm.tm_hour;
  if (!cfg.clock24h) { h %= 12; if (!h) h = 12; }
  if (withSec) snprintf(buf, n, "%02d:%02d:%02d", h, tm.tm_min, tm.tm_sec);
  else         snprintf(buf, n, "%02d:%02d", h, tm.tm_min);
}

static void fmtMmSs(char* buf, size_t n, uint32_t ms) {
  uint32_t s = (ms + 999) / 1000;
  snprintf(buf, n, "%02u:%02u", (unsigned)(s / 60), (unsigned)(s % 60));
}

// ====================================================================
// Backlight / power
// ====================================================================
static void backlight(uint8_t pct) {
#if PIN_BACKLIGHT >= 0
  analogWrite(PIN_BACKLIGHT, map(pct, 0, 100, 0, 255));
#else
  (void)pct;
#endif
}

static void displaySleep(bool s) {
  if (s == sleeping) return;
  sleeping = s;
  if (s) {
    backlight(0);
    tft.writecommand(TFT_DISPOFF);
    tft.writecommand(TFT_SLPIN);
  } else {
    tft.writecommand(TFT_SLPOUT);
    delay(120);
    tft.writecommand(TFT_DISPON);
    backlight(cfg.brightness);
    fullRedraw = true;
  }
}

void uiWake() {
  lastActivity = millis();
  displaySleep(false);
}

static void applyDisplay() {
  static int8_t lastRot = -1;
  int8_t rot = cfg.flipScreen ? 0 : 2;
  tft.setRotation(rot);
  tft.invertDisplay(cfg.invertColors);
  backlight(cfg.brightness);
  if (lastRot != -1 && lastRot != rot) touchBegin(false);  // per-rotation calibration
  lastRot = rot;
  fullRedraw = true;
}

// ====================================================================
// Top bar + nav bar
// ====================================================================
// Indexed by Screen value
static const char* SCREEN_NAMES[] = { "Air", "Focus", "Chart", "Clock", "Setup", "Print", "Touch" };

// Visible tabs: Print only appears once a printer is set up.
static uint8_t tabs[5];
static uint8_t tabCount = 0;
static bool    tabsWithPrinter = false;

static void buildTabs() {
  tabsWithPrinter = bambuActive();
  tabCount = 0;
  tabs[tabCount++] = SCR_HOME;
  tabs[tabCount++] = SCR_FOCUS;
  if (tabsWithPrinter) tabs[tabCount++] = SCR_PRINT;
  tabs[tabCount++] = SCR_CLOCK;
  tabs[tabCount++] = SCR_SETUP;
}

// Which tab lights up for screens that have no tab of their own
static uint8_t tabFor(uint8_t s) {
  if (s == SCR_CHART) return SCR_HOME;
  if (s == SCR_TOUCHTEST) return SCR_SETUP;
  return s;
}

static void drawNav() {
  tft.fillRect(0, NAV_Y, W, NAV_H, C_CARD);
  int tw = W / tabCount;
  for (int i = 0; i < tabCount; i++) {
    bool active = tabs[i] == tabFor(screen);
    uint16_t fg = active ? uiAccent() : C_MUTED;
    if (active) tft.fillRect(i * tw + 8, NAV_Y, tw - 16, 3, uiAccent());
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(fg, C_CARD);
    tft.drawString(SCREEN_NAMES[tabs[i]], i * tw + tw / 2, NAV_Y + NAV_H / 2 + 2, 2);
  }
}

static bool printerBusy() {
  return printer.valid && (printer.job == PJ_RUNNING || printer.job == PJ_PAUSE || printer.job == PJ_PREPARE);
}

static uint16_t jobColor(PrinterJob j) {
  switch (j) {
    case PJ_RUNNING: case PJ_PREPARE: return uiAccent();
    case PJ_PAUSE:   return C_WARN;
    case PJ_FINISH:  return C_GOOD;
    case PJ_FAILED:  return C_BAD;
    default:         return C_MUTED;
  }
}

static void drawTop() {
  char clock[12], mid[24] = "", right[16];
  bool toast = millis() < toastUntil;

  fmtClock(clock, sizeof(clock), false);
  uint16_t midCol = phaseColor(pomo.phase);
  if (pomo.running && screen != SCR_FOCUS) {
    char t[8]; fmtMmSs(t, sizeof(t), pomo.remainingMs);
    snprintf(mid, sizeof(mid), "%s %s", pomo.phase == PH_WORK ? "Focus" : "Break", t);
  } else if (printerBusy() && screen != SCR_PRINT) {
    snprintf(mid, sizeof(mid), "Print %u%% %uh%02u", printer.percent,
             printer.remainingMin / 60, printer.remainingMin % 60);
    midCol = jobColor(printer.job);
  }
  switch (netMode()) {
    case NET_STA:        snprintf(right, sizeof(right), "WiFi %d", netRssi()); break;
    case NET_AP:         strlcpy(right, "Hotspot", sizeof(right)); break;
    case NET_CONNECTING: strlcpy(right, "WiFi...", sizeof(right)); break;
    default:             strlcpy(right, "Offline", sizeof(right)); break;
  }

  char sig[48];
  if (toast) snprintf(sig, sizeof(sig), "T%s", toastMsg);
  else       snprintf(sig, sizeof(sig), "%s|%s|%s", clock, mid, right);
  if (strcmp(sig, sigTop) == 0) return;
  strlcpy(sigTop, sig, sizeof(sigTop));

  uint16_t bg = toast ? toastColor : C_BG;
  canvasBegin(0, 0, W, TOP_H, bg);
  if (toast) {
    ctext(toastMsg, W / 2, TOP_H / 2 + 1, 2, C_BG, bg, MC_DATUM);
  } else {
    ctext(clock, 8, TOP_H / 2 + 1, 2, C_TEXT, bg, ML_DATUM);
    if (mid[0]) ctext(mid, W / 2, TOP_H / 2 + 1, 2, midCol, bg, MC_DATUM);
    uint16_t nc = netMode() == NET_STA ? C_GOOD : netMode() == NET_AP ? C_WARN : C_MUTED;
    ctext(right, W - 8, TOP_H / 2 + 1, 2, nc, bg, MR_DATUM);
  }
  canvasEnd();
}

// ====================================================================
// HOME
// ====================================================================
struct Rect { int16_t x, y, w, h; };
static const Rect R_CO2  = { 8, 28, 224, 92 };
static const Rect R_VOC  = { 8, 126, 108, 78 };
static const Rect R_TEMP = { 124, 126, 108, 78 };
static const Rect R_HUM  = { 8, 208, 108, 78 };
static const Rect R_POMO = { 124, 208, 108, 78 };

static void smallCard(int idx, const Rect& r, const char* label, const char* value,
                      const char* unit, bool degree, const char* sub, uint16_t valueCol, uint16_t subCol) {
  char sig[64];
  snprintf(sig, sizeof(sig), "%s|%s|%s|%u|%u", label, value, sub, valueCol, subCol);
  if (strcmp(sig, sigCard[idx]) == 0) return;
  strlcpy(sigCard[idx], sig, sizeof(sigCard[idx]));

  canvasBegin(r.x, r.y, r.w, r.h, C_BG);
  cround(0, 0, r.w, r.h, 10, C_CARD);
  ctext(label, 10, 8, 2, C_MUTED, C_CARD);
  ctext(value, 10, 28, 4, valueCol, C_CARD);
  int vx = 10 + canvas->textWidth(value, 4);
  if (degree) { degreeMark(vx + 5, 32, valueCol); vx += 8; }
  if (unit && *unit) ctext(unit, vx + 3, 34, 2, valueCol, C_CARD);
  ctext(sub, 10, r.h - 20, 2, subCol, C_CARD);
  canvasEnd();
}

static void drawCo2Card() {
  AirLevel lv = co2Level();
  char val[8];
  if (air.scdValid) snprintf(val, sizeof(val), "%u", air.co2);
  else strlcpy(val, "----", sizeof(val));

  char sig[40];
  snprintf(sig, sizeof(sig), "%s|%d|%d", val, lv, air.scdOk);
  if (strcmp(sig, sigCard[0]) == 0) return;
  strlcpy(sigCard[0], sig, sizeof(sigCard[0]));

  const Rect& r = R_CO2;
  uint16_t lc = levelColor(lv);
  canvasBegin(r.x, r.y, r.w, r.h, C_BG);
  cround(0, 0, r.w, r.h, 12, C_CARD);
  ctext("CO2", 12, 9, 2, C_MUTED, C_CARD);

  // status pill
  const char* st = air.scdValid ? levelName(lv) : (air.scdOk ? "Warming up" : "No sensor");
  int pw = canvas->textWidth(st, 2) + 18;
  cround(r.w - pw - 10, 7, pw, 20, 10, lc);
  ctext(st, r.w - pw / 2 - 10, 18, 2, C_BG, lc, MC_DATUM);

  // big value
  ctext(val, 12, 30, 7, air.scdValid ? C_TEXT : C_MUTED, C_CARD);
  int vx = 12 + canvas->textWidth(val, 7);
  ctext("ppm", vx + 6, 62, 2, C_MUTED, C_CARD);

  // level bar 400..2000 ppm with markers
  int bx = 12, bw = r.w - 24, by = r.h - 10;
  auto px = [&](int ppm) { return bx + (int)((long)(constrain(ppm, 400, 2000) - 400) * bw / 1600); };
  int xw = px(cfg.co2Warn), xb = px(cfg.co2Bad);
  canvas->fillRect(bx + cvX, by + cvY, xw - bx, 4, C_GOOD);
  canvas->fillRect(xw + cvX, by + cvY, xb - xw, 4, C_WARN);
  canvas->fillRect(xb + cvX, by + cvY, bx + bw - xb, 4, C_BAD);
  if (air.scdValid) {
    int mx = px(air.co2);
    canvas->fillTriangle(mx - 5 + cvX, by - 7 + cvY, mx + 5 + cvX, by - 7 + cvY, mx + cvX, by - 1 + cvY, C_TEXT);
  }
  canvasEnd();
}

static void drawHome() {
  drawCo2Card();

  char v[16], sub[20];
  // VOC
  if (air.vocReady) {
    snprintf(v, sizeof(v), "%d", air.voc);
    snprintf(sub, sizeof(sub), "%s  raw %d", levelName(vocLevel()), air.mqRaw);
    smallCard(1, R_VOC, "VOC index", v, "", false, sub, C_TEXT, levelColor(vocLevel()));
  } else {
    snprintf(v, sizeof(v), "%d", air.mqRaw);
    smallCard(1, R_VOC, "VOC index", v, "raw", false, "Calibrating", C_MUTED, C_WARN);
  }

  // Temperature
  if (air.scdValid) {
    fmtTemp(v, sizeof(v), air.tempC);
    const char* s = air.tempC < 18 ? "Cool" : air.tempC > 26 ? "Warm" : "Comfortable";
    uint16_t sc = (air.tempC < 18 || air.tempC > 26) ? C_WARN : C_GOOD;
    smallCard(2, R_TEMP, "Temperature", v, tempUnit(), true, s, C_TEXT, sc);
  } else {
    smallCard(2, R_TEMP, "Temperature", "--", tempUnit(), true, "", C_MUTED, C_MUTED);
  }

  // Humidity
  if (air.scdValid) {
    snprintf(v, sizeof(v), "%.0f", air.hum);
    const char* s = air.hum < 30 ? "Dry" : air.hum > 60 ? "Humid" : "Comfortable";
    uint16_t sc = (air.hum < 30 || air.hum > 60) ? C_WARN : C_GOOD;
    smallCard(3, R_HUM, "Humidity", v, "%", false, s, C_TEXT, sc);
  } else {
    smallCard(3, R_HUM, "Humidity", "--", "%", false, "", C_MUTED, C_MUTED);
  }

  // Pomodoro mini
  fmtMmSs(v, sizeof(v), pomo.remainingMs);
  snprintf(sub, sizeof(sub), "%s  %u done", pomo.running ? "Running" : "Paused", pomo.completedToday);
  smallCard(4, R_POMO, pomo.phase == PH_WORK ? "Focus" : "Break", v, "", false, sub,
            pomo.running ? phaseColor(pomo.phase) : C_TEXT, C_MUTED);
}

static void touchHome(const TouchEvent& e) {
  if (e.type != T_TAP) return;
  auto in = [&](const Rect& r) { return hit(e, r.x, r.y, r.w, r.h); };
  if (in(R_CO2))  { chartMetric = 0; uiGoto(SCR_CHART); }
  else if (in(R_TEMP)) { chartMetric = 1; uiGoto(SCR_CHART); }
  else if (in(R_HUM))  { chartMetric = 2; uiGoto(SCR_CHART); }
  else if (in(R_VOC))  { chartMetric = 3; uiGoto(SCR_CHART); }
  else if (in(R_POMO)) { uiGoto(SCR_FOCUS); }
}

// ====================================================================
// FOCUS (pomodoro)
// ====================================================================
static const int16_t RING_X = 120, RING_Y = 146, RING_R = 86, RING_IR = 74;
static const Rect B_RESET = { 8, 244, 64, 38 };
static const Rect B_START = { 80, 244, 80, 38 };
static const Rect B_SKIP  = { 168, 244, 64, 38 };

static void drawRing(float remainFrac, uint16_t col) {
  int deg = constrain((int)(remainFrac * 360.0f + 0.5f), 0, 360);
  if (deg == ringDeg && col == ringCol) return;
  ringDeg = deg; ringCol = col;
  if (deg >= 360) { tft.drawArc(RING_X, RING_Y, RING_R, RING_IR, 0, 360, col, C_BG, true); return; }
  if (deg <= 0)   { tft.drawArc(RING_X, RING_Y, RING_R, RING_IR, 0, 360, C_TRACK, C_BG, true); return; }
  // 180 = 12 o'clock in TFT_eSPI angles; remaining time shown clockwise from the top
  uint32_t a0 = 180, a1 = (180 + deg) % 360;
  tft.drawArc(RING_X, RING_Y, RING_R, RING_IR, a0, a1, col, C_BG, true);
  tft.drawArc(RING_X, RING_Y, RING_R, RING_IR, a1, a0, C_TRACK, C_BG, true);
}

static void drawFocus(bool full) {
  uint16_t pc = phaseColor(pomo.phase);
  uint32_t dur = pomoDurationMs(pomo.phase);

  if (full || focusVer != pomo.version) {
    bool phaseChanged = full || focusVer == 0xFFFFFFFF;
    focusVer = pomo.version;
    (void)phaseChanged;
    // title
    tft.fillRect(0, TOP_H + 2, W, 26, C_BG);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(pc, C_BG);
    tft.drawString(pomoPhaseName(pomo.phase), W / 2, TOP_H + 16, 4);
    // buttons
    button(B_RESET.x, B_RESET.y, B_RESET.w, B_RESET.h, "Reset", C_TEXT, C_CARD2);
    button(B_START.x, B_START.y, B_START.w, B_START.h, pomo.running ? "Pause" : "Start", C_BG, pc, 4);
    button(B_SKIP.x, B_SKIP.y, B_SKIP.w, B_SKIP.h, "Skip", C_TEXT, C_CARD2);
    ringDeg = -1;
    sigFocus[0] = 0;
  }

  drawRing((float)pomo.remainingMs / dur, pomo.running ? pc : C_MUTED);

  char t[8];
  fmtMmSs(t, sizeof(t), pomo.remainingMs);
  char sig[48];
  snprintf(sig, sizeof(sig), "%s|%d|%u|%u|%u", t, pomo.running, pomo.cycle, cfg.pomoCycles, pomo.completedToday);
  if (strcmp(sig, sigFocus) == 0) return;
  strlcpy(sigFocus, sig, sizeof(sigFocus));

  // inner area (inside the ring)
  const int iw = 136, ih = 96;
  canvasBegin(RING_X - iw / 2, RING_Y - ih / 2, iw, ih, C_BG);
  bool warn = pomo.phase == PH_WORK && pomo.remainingMs <= 60000 && pomo.running;
  ctext(t, iw / 2, 30, 7, warn ? C_BAD : C_TEXT, C_BG, MC_DATUM);
  // cycle dots
  int n = cfg.pomoCycles, gap = 14;
  int x0 = iw / 2 - (n - 1) * gap / 2;
  for (int i = 0; i < n; i++) {
    uint16_t c = i < pomo.cycle ? uiAccent() : C_TRACK;
    canvas->fillCircle(x0 + i * gap + cvX, 66 + cvY, 4, c);
  }
  char st[24];
  snprintf(st, sizeof(st), "%s", pomo.running ? "tap to pause" : "tap to start");
  ctext(st, iw / 2, 86, 2, C_MUTED, C_BG, MC_DATUM);
  canvasEnd();
}

static void touchFocus(const TouchEvent& e) {
  bool inRing = (e.x - RING_X) * (e.x - RING_X) + (e.y - RING_Y) * (e.y - RING_Y) <= RING_R * RING_R;
  if (e.type == T_LONG && inRing) {
    pomoResetAll();
    uiToast("Session reset", C_WARN);
    return;
  }
  if (e.type == T_LONG && hit(e, B_RESET.x, B_RESET.y, B_RESET.w, B_RESET.h)) {
    pomoResetAll();
    uiToast("All cycles reset", C_WARN);
    return;
  }
  if (e.type != T_TAP) return;
  if (inRing || hit(e, B_START.x, B_START.y, B_START.w, B_START.h)) pomoToggle();
  else if (hit(e, B_RESET.x, B_RESET.y, B_RESET.w, B_RESET.h)) { pomoReset(); uiToast("Hold Reset to restart cycles", C_MUTED, 1800); }
  else if (hit(e, B_SKIP.x, B_SKIP.y, B_SKIP.w, B_SKIP.h)) pomoSkip();
}

// ====================================================================
// CHART
// ====================================================================
static const char* METRIC_NAMES[] = { "CO2", "Temp", "Hum", "VOC" };
static const int16_t PX = 38, PY = 64, PW = 194, PH = 166;

static float metricAt(int idx) {
  switch (chartMetric) {
    case 0:  return hist.co2[idx];
    case 1:  return displayTemp(hist.temp10[idx] / 10.0f);
    case 2:  return hist.hum[idx];
    default: return hist.voc[idx];
  }
}

static void drawChart(bool full) {
  if (!full && sigChartSeq == hist.seq) return;
  sigChartSeq = hist.seq;

  // metric chips
  for (int i = 0; i < 4; i++) {
    bool a = i == chartMetric;
    button(8 + i * 58, TOP_H + 6, 52, 26, METRIC_NAMES[i], a ? C_BG : C_MUTED, a ? uiAccent() : C_CARD);
  }

  tft.fillRect(0, PY - 6, W, NAV_Y - PY + 4, C_BG);
  int n = hist.count;
  if (n < 2) {
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(C_MUTED, C_BG);
    tft.drawString("Collecting data...", W / 2, PY + PH / 2, 2);
    tft.drawString("one point per minute", W / 2, PY + PH / 2 + 20, 2);
    return;
  }

  float mn = 1e9, mx = -1e9, cur = metricAt(histIndex(n - 1));
  for (int i = 0; i < n; i++) { float v = metricAt(histIndex(i)); mn = min(mn, v); mx = max(mx, v); }
  float lo = mn, hi = mx;
  float pad = max((hi - lo) * 0.1f, chartMetric == 0 ? 50.0f : chartMetric == 3 ? 10.0f : 1.0f);
  lo -= pad; hi += pad;
  if (chartMetric == 0) lo = max(lo, 300.0f);
  if (lo < 0 && chartMetric != 1) lo = 0;

  auto yOf = [&](float v) { return PY + PH - (int)((v - lo) / (hi - lo) * PH); };

  // grid + labels
  tft.setTextDatum(MR_DATUM);
  for (int g = 0; g <= 4; g++) {
    float v = lo + (hi - lo) * g / 4;
    int y = yOf(v);
    tft.drawFastHLine(PX, y, PW, C_CARD);
    char b[10];
    if (chartMetric == 1) snprintf(b, sizeof(b), "%.1f", v); else snprintf(b, sizeof(b), "%.0f", v);
    tft.setTextColor(C_MUTED, C_BG);
    tft.drawString(b, PX - 4, y, 1);
  }
  // CO2 threshold lines
  if (chartMetric == 0) {
    uint16_t th[2] = { cfg.co2Warn, cfg.co2Bad };
    uint16_t tc[2] = { C_WARN, C_BAD };
    for (int k = 0; k < 2; k++)
      if (th[k] > lo && th[k] < hi)
        for (int x = PX; x < PX + PW; x += 6) tft.drawFastHLine(x, yOf(th[k]), 3, tc[k]);
  }

  // area + line; newest sample at the right edge
  uint16_t col = chartMetric == 0 ? levelColor(co2Level()) : uiAccent();
  uint16_t fill = tft.alphaBlend(60, col, C_BG);
  float step = (float)PW / (HISTORY_LEN - 1);
  int px0 = -1, py0 = -1;
  for (int i = 0; i < n; i++) {
    int x = PX + PW - 1 - (int)((n - 1 - i) * step);
    int y = yOf(metricAt(histIndex(i)));
    tft.drawFastVLine(x, y, PY + PH - y, fill);
    if (px0 >= 0) { tft.drawLine(px0, py0, x, y, col); tft.drawLine(px0, py0 - 1, x, y - 1, col); }
    px0 = x; py0 = y;
  }

  // footer
  char b[64];
  const char* fmt = chartMetric == 1 ? "Now %.1f   Min %.1f   Max %.1f" : "Now %.0f   Min %.0f   Max %.0f";
  snprintf(b, sizeof(b), fmt, cur, mn, mx);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_TEXT, C_BG);
  tft.drawString(b, W / 2, PY + PH + 18, 2);
  snprintf(b, sizeof(b), "last %d min", n);
  tft.setTextColor(C_MUTED, C_BG);
  tft.drawString(b, W / 2, PY + PH + 38, 1);
}

static void touchChart(const TouchEvent& e) {
  if (e.type != T_TAP) return;
  for (int i = 0; i < 4; i++) {
    if (hit(e, 8 + i * 58, TOP_H + 6, 52, 26)) {
      chartMetric = i;
      drawChart(true);
      return;
    }
  }
  if (hit(e, 0, PY, W, PH)) { chartMetric = (chartMetric + 1) % 4; drawChart(true); }
}

// ====================================================================
// CLOCK
// ====================================================================
static void drawClock(bool full) {
  char hm[8] = "--:--", sec[4] = "", date[32] = "Waiting for time sync", ampm[3] = "";
  if (timeValid()) {
    time_t t = time(nullptr);
    struct tm tm; localtime_r(&t, &tm);
    int h = tm.tm_hour;
    if (!cfg.clock24h) { strlcpy(ampm, h < 12 ? "AM" : "PM", sizeof(ampm)); h %= 12; if (!h) h = 12; }
    snprintf(hm, sizeof(hm), "%02d:%02d", h, tm.tm_min);
    snprintf(sec, sizeof(sec), "%02d", tm.tm_sec);
    strftime(date, sizeof(date), "%A, %d %b", &tm);
  }

  char tv[16], co[16], hu[16], pm[24] = "";
  if (air.scdValid) {
    snprintf(co, sizeof(co), "%u", air.co2);
    fmtTemp(tv, sizeof(tv), air.tempC);
    snprintf(hu, sizeof(hu), "%.0f%%", air.hum);
  } else { strcpy(co, "--"); strcpy(tv, "--"); strcpy(hu, "--"); }
  if (pomo.running) {
    char t[8]; fmtMmSs(t, sizeof(t), pomo.remainingMs);
    snprintf(pm, sizeof(pm), "%s  %s", pomoPhaseName(pomo.phase), t);
  }

  char sig[80];
  snprintf(sig, sizeof(sig), "%s%s%s|%s|%s|%s|%s|%s", hm, sec, ampm, date, co, tv, hu, pm);
  if (!full && strcmp(sig, sigClock) == 0) return;
  strlcpy(sigClock, sig, sizeof(sigClock));

  // time block
  canvasBegin(0, 40, W, 110, C_BG);
  int tw = canvas->textWidth(hm, 7);
  int x0 = (W - tw - 30) / 2;
  ctext(hm, x0, 10, 7, C_TEXT, C_BG);
  ctext(sec, x0 + tw + 6, 12, 4, uiAccent(), C_BG);
  if (ampm[0]) ctext(ampm, x0 + tw + 6, 40, 2, C_MUTED, C_BG);
  ctext(date, W / 2, 86, 4, C_MUTED, C_BG, TC_DATUM);
  canvasEnd();

  // air strip
  canvasBegin(8, 164, W - 16, 74, C_BG);
  cround(0, 0, W - 16, 74, 12, C_CARD);
  int cw = (W - 16) / 3;
  const char* labels[3] = { "CO2 ppm", "Temp", "Humidity" };
  const char* vals[3] = { co, tv, hu };
  for (int i = 0; i < 3; i++) {
    int cx = cw * i + cw / 2;
    ctext(labels[i], cx, 12, 2, C_MUTED, C_CARD, TC_DATUM);
    uint16_t vc = i == 0 ? levelColor(co2Level()) : C_TEXT;
    ctext(vals[i], cx, 34, 4, vc, C_CARD, TC_DATUM);
  }
  canvasEnd();

  // pomodoro line
  tft.fillRect(0, 248, W, 30, C_BG);
  if (pm[0]) {
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(phaseColor(pomo.phase), C_BG);
    tft.drawString(pm, W / 2, 262, 4);
  }
}

// ====================================================================
// SETUP (touch settings)
// ====================================================================
enum ItemKind : uint8_t { K_U8, K_U16, K_F10, K_BOOL, K_ACT, K_INFO };

struct Item {
  const char* label;
  ItemKind    kind;
  void*       ptr;
  int16_t     mn, mx, step;
  void (*fmt)(int32_t v, char* out);        // value formatter (optional)
  void (*act)(bool longPress);              // K_ACT
  void (*info)(char* out);                  // K_INFO
  void (*changed)();                        // after a value change
};

// ---- formatters ----
static void fMin(int32_t v, char* o)   { sprintf(o, "%ld min", (long)v); }
static void fMs(int32_t v, char* o)    { sprintf(o, "%ld ms", (long)v); }
static void fPct(int32_t v, char* o)   { sprintf(o, "%ld%%", (long)v); }
static void fPpm(int32_t v, char* o)   { sprintf(o, "%ld ppm", (long)v); }
static void fInt(int32_t v, char* o)   { sprintf(o, "%ld", (long)v); }
static void fAccent(int32_t v, char* o){ strcpy(o, accentName(v)); }
static void fOffset(int32_t v, char* o){ sprintf(o, "%+.1f C", v / 10.0f); }
static void fTimeout(int32_t v, char* o) {
  if (v == 0) strcpy(o, "Never");
  else if (v < 60) sprintf(o, "%ld s", (long)v);
  else sprintf(o, "%ld min", (long)v / 60);
}
static void fForce(int32_t v, char* o) {
  const char* d = v < 400 ? "light" : v < 800 ? "normal" : "firm";
  sprintf(o, "%ld %s", (long)v, d);
}
static void fScreen(int32_t v, char* o) { strcpy(o, SCREEN_NAMES[v % 4]); }

// ---- change hooks ----
static void chDisplay() { applyDisplay(); }
static void chRedraw()  { fullRedraw = true; }
static void chPomo()    { pomoSettingsChanged(); }

// ---- actions ----
static void aCalibrate(bool) { calPending = true; }
static void aTouchTest(bool) { uiGoto(SCR_TOUCHTEST); }
static void aVoc(bool)       { sensorsResetVocBaseline(); uiToast("VOC baseline: re-learning", C_GOOD); }
static void aPomoReset(bool) { pomoResetAll(); uiToast("Focus cycles reset", C_GOOD); }
static void aRestart(bool lp) {
  if (!lp) { uiToast("Hold to restart", C_WARN); return; }
  settingsSave();
  uiToast("Restarting...", C_WARN);
  drawTop();
  delay(300);
  ESP.restart();
}
static void aFactory(bool lp) {
  if (!lp) { uiToast("Hold to factory reset", C_BAD); return; }
  settingsDefaults();
  settingsSave();
  ESP.restart();
}

// ---- info ----
static void iWifi(char* o) {
  if (netMode() == NET_AP) sprintf(o, "%s", apName().c_str());
  else if (cfg.wifiSsid[0]) strlcpy(o, cfg.wifiSsid, 24);
  else strcpy(o, "not set");
}
static void iIp(char* o)   { strlcpy(o, netIp().c_str(), 24); }
static void iWeb(char* o)  { snprintf(o, 24, "%s.local", cfg.hostname); }
static void iPass(char* o) { strcpy(o, netMode() == NET_AP ? AP_PASSWORD : "-"); }
static void iVer(char* o)  {
  uint32_t m = millis() / 60000;
  snprintf(o, 24, "v%s  up %luh%02lu", FW_VERSION, (unsigned long)(m / 60), (unsigned long)(m % 60));
}

#define I_U8(l, f, a, b, s, fm, ch)  { l, K_U8,  &cfg.f, a, b, s, fm, nullptr, nullptr, ch }
#define I_U16(l, f, a, b, s, fm, ch) { l, K_U16, &cfg.f, a, b, s, fm, nullptr, nullptr, ch }
#define I_BOOL(l, f, ch)             { l, K_BOOL, &cfg.f, 0, 1, 1, nullptr, nullptr, nullptr, ch }
#define I_ACT(l, fn)                 { l, K_ACT, nullptr, 0, 0, 0, nullptr, fn, nullptr, nullptr }
#define I_INFO(l, fn)                { l, K_INFO, nullptr, 0, 0, 0, nullptr, nullptr, fn, nullptr }

static const Item P_DISPLAY[] = {
  I_U8 ("Brightness",   brightness,    10, 100, 10,  fPct,     chDisplay),
  I_U16("Screen off",   screenTimeout, 0,  900, 30,  fTimeout, nullptr),
  I_U8 ("Accent",       accent,        0,  5,   1,   fAccent,  chRedraw),
  I_U8 ("Start screen", startScreen,   0,  3,   1,   fScreen,  nullptr),
  I_BOOL("24h clock",   clock24h,      chRedraw),
  I_BOOL("Invert colors", invertColors, chDisplay),
};
static const Item P_TOUCH[] = {
  I_U16("Press force", touchThreshold, 200, 1500, 50, fForce, nullptr),
  I_U16("Long press",  longPressMs,    300, 2000, 100, fMs,   nullptr),
  I_U16("Debounce",    touchDebounce,  20,  200,  10,  fMs,   nullptr),
  I_BOOL("Touch beep", touchBeep, nullptr),
  I_ACT("Calibrate touch", aCalibrate),
  I_ACT("Touch test",      aTouchTest),
};
static const Item P_FOCUS[] = {
  I_U8 ("Focus",       pomoWork,   5, 90, 5, fMin, chPomo),
  I_U8 ("Short break", pomoShort,  1, 30, 1, fMin, chPomo),
  I_U8 ("Long break",  pomoLong,   5, 60, 5, fMin, chPomo),
  I_U8 ("Cycles",      pomoCycles, 2, 8,  1, fInt, chRedraw),
  I_BOOL("Auto-start next", pomoAutoStart, nullptr),
  I_ACT("Reset cycles", aPomoReset),
};
static const Item P_AIR[] = {
  I_U16("CO2 fair at", co2Warn, 600, 2000, 50,  fPpm, chRedraw),
  I_U16("CO2 poor at", co2Bad,  800, 5000, 100, fPpm, chRedraw),
  { "Temp offset", K_F10, &cfg.tempOffset, -50, 50, 1, fOffset, nullptr, nullptr, nullptr },
  I_BOOL("Fahrenheit", useFahrenheit, chRedraw),
  I_BOOL("CO2 alarm",  co2Alarm, nullptr),
  I_ACT("Re-learn VOC baseline", aVoc),
};
static const Item P_SYSTEM[] = {
  I_INFO("WiFi", iWifi),
  I_INFO("Password", iPass),
  I_INFO("IP", iIp),
  I_INFO("Web", iWeb),
  I_INFO("Firmware", iVer),
  I_ACT("Restart (hold)", aRestart),
};
static const Item P_RESET[] = {
  I_BOOL("Flip screen 180", flipScreen, chDisplay),
  I_BOOL("Focus sounds", pomoSound, nullptr),
  I_ACT("Factory reset (hold)", aFactory),
};

static void chPrinter()          { bambuReconfigure(); fullRedraw = true; }
static void aPrReconnect(bool)   { bambuReconfigure(); uiToast("Reconnecting to printer", C_GOOD); }
static void iPrStatus(char* o)   { strlcpy(o, bambuActive() ? printer.linkMsg : "Set up in web admin", 24); }
static void iPrIp(char* o)       { strlcpy(o, bcfg.ip[0] ? bcfg.ip : "-", 24); }
static void iPrJob(char* o) {
  if (!printer.valid) { strcpy(o, "-"); return; }
  snprintf(o, 24, "%s %u%%", bambuJobName(printer.job), printer.percent);
}

static const Item P_PRINTER[] = {
  { "Show printer", K_BOOL, &bcfg.enabled, 0, 1, 1, nullptr, nullptr, nullptr, chPrinter },
  I_INFO("Status", iPrStatus),
  I_INFO("IP", iPrIp),
  I_INFO("Job", iPrJob),
  I_ACT("Reconnect", aPrReconnect),
};

struct Page { const char* title; const Item* items; uint8_t n; };
#define PAGE(t, a) { t, a, sizeof(a) / sizeof(a[0]) }
static const Page PAGES[] = {
  PAGE("Display", P_DISPLAY), PAGE("Touch", P_TOUCH), PAGE("Focus timer", P_FOCUS),
  PAGE("Air", P_AIR), PAGE("Printer", P_PRINTER), PAGE("System", P_SYSTEM), PAGE("Advanced", P_RESET),
};
static const uint8_t PAGE_COUNT = sizeof(PAGES) / sizeof(PAGES[0]);

static const int16_t ROW_Y0 = 60, ROW_H = 38;

static int32_t itemGet(const Item& it) {
  switch (it.kind) {
    case K_U8:   return *(uint8_t*)it.ptr;
    case K_U16:  return *(uint16_t*)it.ptr;
    case K_F10:  return lroundf(*(float*)it.ptr * 10);
    case K_BOOL: return *(bool*)it.ptr;
    default:     return 0;
  }
}

static void itemSet(const Item& it, int32_t v) {
  v = constrain(v, it.mn, it.mx);
  switch (it.kind) {
    case K_U8:   *(uint8_t*)it.ptr = v; break;
    case K_U16:  *(uint16_t*)it.ptr = v; break;
    case K_F10:  *(float*)it.ptr = v / 10.0f; break;
    case K_BOOL: *(bool*)it.ptr = v; break;
    default: break;
  }
  settingsMarkDirty();
  if (it.changed) it.changed();
}

static void drawRow(uint8_t i) {
  const Item& it = PAGES[setupPage].items[i];
  int y = ROW_Y0 + i * ROW_H;
  tft.fillRect(0, y, W, ROW_H, C_BG);
  if (i) tft.drawFastHLine(10, y, W - 20, C_CARD);

  tft.setTextDatum(ML_DATUM);
  int cy = y + ROW_H / 2 + 1;
  char buf[32];

  switch (it.kind) {
    case K_U8: case K_U16: case K_F10: {
      tft.setTextColor(C_TEXT, C_BG);
      tft.drawString(it.label, 10, cy, 2);
      int32_t v = itemGet(it);
      if (it.fmt) it.fmt(v, buf); else fInt(v, buf);
      tft.setTextDatum(MR_DATUM);
      tft.setTextColor(uiAccent(), C_BG);
      tft.drawString(buf, 154, cy, 2);
      button(160, y + 4, 34, 30, "-", C_TEXT, v > it.mn ? C_CARD2 : C_CARD, 4);
      button(200, y + 4, 34, 30, "+", C_TEXT, v < it.mx ? C_CARD2 : C_CARD, 4);
      break;
    }
    case K_BOOL: {
      tft.setTextColor(C_TEXT, C_BG);
      tft.drawString(it.label, 10, cy, 2);
      bool on = itemGet(it);
      int sx = 186, sy = y + 8;
      tft.fillRoundRect(sx, sy, 46, 22, 11, on ? uiAccent() : C_CARD2);
      tft.fillCircle(on ? sx + 34 : sx + 11, sy + 11, 8, C_TEXT);
      break;
    }
    case K_ACT: {
      bool danger = strstr(it.label, "Factory") != nullptr;
      button(8, y + 3, W - 16, ROW_H - 6, it.label, danger ? C_BAD : C_TEXT, C_CARD);
      break;
    }
    case K_INFO: {
      tft.setTextColor(C_MUTED, C_BG);
      tft.drawString(it.label, 10, cy, 2);
      it.info(buf);
      tft.setTextDatum(MR_DATUM);
      tft.setTextColor(C_TEXT, C_BG);
      tft.drawString(buf, W - 10, cy, 2);
      break;
    }
  }
}

static uint32_t setupInfoAt = 0;

static void drawSetup(bool full) {
  const Page& pg = PAGES[setupPage];
  if (full) {
    tft.fillRect(0, TOP_H, W, NAV_Y - TOP_H, C_BG);
    button(6, TOP_H + 4, 40, 28, "<", C_TEXT, C_CARD2, 4);
    button(W - 46, TOP_H + 4, 40, 28, ">", C_TEXT, C_CARD2, 4);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(C_TEXT, C_BG);
    tft.drawString(pg.title, W / 2, TOP_H + 14, 2);
    // page dots
    int x0 = W / 2 - (PAGE_COUNT - 1) * 5;
    for (int i = 0; i < PAGE_COUNT; i++)
      tft.fillCircle(x0 + i * 10, TOP_H + 29, 2, i == setupPage ? uiAccent() : C_CARD2);
    for (uint8_t i = 0; i < pg.n; i++) drawRow(i);
    setupInfoAt = millis();
  }
  // live info rows refresh every 2s
  if (millis() - setupInfoAt > 2000) {
    setupInfoAt = millis();
    for (uint8_t i = 0; i < pg.n; i++) if (pg.items[i].kind == K_INFO) drawRow(i);
  }
}

static void touchSetup(const TouchEvent& e) {
  if (e.type == T_TAP && hit(e, 0, TOP_H, 56, 34)) {
    setupPage = (setupPage + PAGE_COUNT - 1) % PAGE_COUNT; settingsSave(); drawSetup(true); return;
  }
  if (e.type == T_TAP && hit(e, W - 56, TOP_H, 56, 34)) {
    setupPage = (setupPage + 1) % PAGE_COUNT; settingsSave(); drawSetup(true); return;
  }
  const Page& pg = PAGES[setupPage];
  if (e.y < ROW_Y0) return;
  int i = (e.y - ROW_Y0) / ROW_H;
  if (i < 0 || i >= pg.n) return;
  const Item& it = pg.items[i];
  int y = ROW_Y0 + i * ROW_H;
  bool step = e.type == T_TAP || e.type == T_LONG || e.type == T_REPEAT;

  switch (it.kind) {
    case K_U8: case K_U16: case K_F10:
      if (!step) return;
      if (hit(e, 156, y, 42, ROW_H)) { itemSet(it, itemGet(it) - it.step); drawRow(i); }
      else if (hit(e, 198, y, 42, ROW_H)) { itemSet(it, itemGet(it) + it.step); drawRow(i); }
      break;
    case K_BOOL:
      if (e.type == T_TAP) { itemSet(it, !itemGet(it)); if (!fullRedraw) drawRow(i); }
      break;
    case K_ACT:
      if (e.type == T_TAP) it.act(false);
      else if (e.type == T_LONG) it.act(true);
      break;
    default: break;
  }
}

// ====================================================================
// TOUCH TEST
// ====================================================================
static void drawTouchTestFrame() {
  tft.fillScreen(TFT_BLACK);
  for (int x = 0; x < W; x += 40) tft.drawFastVLine(x, 0, H, RGB565(30, 30, 30));
  for (int y = 0; y < H; y += 40) tft.drawFastHLine(0, y, W, RGB565(30, 30, 30));
  tft.setTextDatum(TC_DATUM);
  tft.setTextColor(C_MUTED, TFT_BLACK);
  tft.drawString("Draw anywhere. Tap Done to exit.", W / 2, 6, 2);
  button(80, 284, 80, 30, "Done", C_BG, uiAccent());
}

static void loopTouchTest() {
  uint16_t x, y;
  if (tft.getTouch(&x, &y, cfg.touchThreshold)) {
    lastActivity = millis();
    if (x >= 80 && x < 160 && y >= 284) {
      touchSuppressUntilRelease();
      uiGoto(SCR_SETUP);
      return;
    }
    tft.fillCircle(x, y, 2, uiAccent());
    char b[40];
    snprintf(b, sizeof(b), "x %3u  y %3u  z %4u", x, y, tft.getTouchRawZ());
    tft.setTextDatum(TC_DATUM);
    tft.setTextColor(C_TEXT, TFT_BLACK);
    tft.setTextPadding(200);
    tft.drawString(b, W / 2, 26, 2);
    tft.setTextPadding(0);
  }
}

// ====================================================================
// PRINT (Bambu Lab printer, layout "A - ring")
// ====================================================================
static const int16_t PR_X = 62, PR_Y = 112, PR_R = 50, PR_IR = 40;
static uint16_t prRingCol = 0;

static uint16_t rgbTo565(uint32_t rgb) {
  return RGB565((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
}

static bool isLight(uint32_t rgb) {
  uint32_t r = (rgb >> 16) & 0xFF, g = (rgb >> 8) & 0xFF, b = rgb & 0xFF;
  return (r * 299 + g * 587 + b * 114) / 1000 > 150;
}

static void drawPrintRing(uint8_t pct, uint16_t col) {
  int deg = constrain(pct * 360 / 100, 0, 360);
  if (deg == prRingDeg && col == prRingCol) return;
  prRingDeg = deg; prRingCol = col;
  if (deg >= 360) { tft.drawArc(PR_X, PR_Y, PR_R, PR_IR, 0, 360, col, C_BG, true); return; }
  if (deg <= 0)   { tft.drawArc(PR_X, PR_Y, PR_R, PR_IR, 0, 360, C_TRACK, C_BG, true); return; }
  uint32_t a0 = 180, a1 = (180 + deg) % 360;      // 180 = 12 o'clock, clockwise
  tft.drawArc(PR_X, PR_Y, PR_R, PR_IR, a0, a1, col, C_BG, true);
  tft.drawArc(PR_X, PR_Y, PR_R, PR_IR, a1, a0, C_TRACK, C_BG, true);
}

static void drawPrintMessage(const char* title, const char* line1, const char* line2) {
  tft.fillRect(0, TOP_H, W, NAV_Y - TOP_H, C_BG);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_TEXT, C_BG);
  tft.drawString(title, W / 2, 130, 4);
  tft.setTextColor(C_MUTED, C_BG);
  tft.drawString(line1, W / 2, 165, 2);
  if (line2) tft.drawString(line2, W / 2, 185, 2);
}

static void drawPrint(bool full) {
  if (!bambuActive()) {
    if (full) drawPrintMessage("No printer", "Set it up on the admin page:", "http://airdeck.local/admin");
    return;
  }
  if (!printer.valid) {
    char sig[48];
    snprintf(sig, sizeof(sig), "msg|%s", printer.linkMsg);
    if (!full && !strcmp(sig, sigPrint)) return;
    strlcpy(sigPrint, sig, sizeof(sigPrint));
    prRingDeg = -1;
    drawPrintMessage("Printer", printer.linkMsg, bcfg.ip);
    return;
  }

  bool online = printer.link == PL_ONLINE;
  PrinterJob job = online ? printer.job : PJ_UNKNOWN;
  uint16_t col = jobColor(job);
  bool active = job == PJ_RUNNING || job == PJ_PAUSE || job == PJ_PREPARE;

  char eta[12] = "--:--";
  if (active && printer.remainingMin && timeValid()) {
    time_t t = time(nullptr) + printer.remainingMin * 60;
    struct tm tm; localtime_r(&t, &tm);
    int h = tm.tm_hour;
    if (!cfg.clock24h) { h %= 12; if (!h) h = 12; }
    snprintf(eta, sizeof(eta), "%02d:%02d", h, tm.tm_min);
  }

  char sig[160];
  snprintf(sig, sizeof(sig), "%d|%d|%s|%u|%u|%u|%u|%.0f|%.0f|%.0f|%.0f|%u|%d|%s|%lu|%x%x%x%x",
           online, job, printer.jobName, printer.percent, printer.remainingMin, printer.layer,
           printer.totalLayers, printer.nozzle, printer.nozzleTarget, printer.bed, printer.bedTarget,
           printer.speedLvl, printer.trayNow, eta, (unsigned long)printer.printError,
           printer.tray[0].rgb & 0xF, printer.tray[1].rgb & 0xF, printer.tray[2].rgb & 0xF, printer.tray[3].rgb & 0xF);
  if (!full && !strcmp(sig, sigPrint)) return;
  bool layoutChange = full || strncmp(sigPrint, "msg|", 4) == 0 || sigPrint[0] == 0;
  strlcpy(sigPrint, sig, sizeof(sigPrint));
  if (layoutChange) { tft.fillRect(0, TOP_H, W, NAV_Y - TOP_H, C_BG); prRingDeg = -1; }

  // --- status pill + job name
  canvasBegin(0, TOP_H + 2, W, 22, C_BG);
  const char* st = online ? bambuJobName(job) : "Offline";
  int pw = canvas->textWidth(st, 2) + 16;
  cround(8, 1, pw, 20, 10, col);
  ctext(st, 8 + pw / 2, 11, 2, C_BG, col, MC_DATUM);
  char name[48];
  strlcpy(name, printer.jobName[0] ? printer.jobName : "-", sizeof(name));
  while (strlen(name) > 3 && canvas->textWidth(name, 2) > W - pw - 26) {   // ellipsize
    size_t n = strlen(name);
    name[n - 1] = 0; name[n - 2] = '.'; name[n - 3] = '.';
  }
  ctext(name, 16 + pw, 11, 2, C_TEXT, C_BG, ML_DATUM);
  canvasEnd();

  // --- ring + centre text
  drawPrintRing(active || job == PJ_FINISH ? printer.percent : 0, col);
  canvasBegin(PR_X - 34, PR_Y - 24, 68, 48, C_BG);
  char b[24];
  snprintf(b, sizeof(b), "%u%%", printer.percent);
  ctext(b, 34, 16, 4, C_TEXT, C_BG, MC_DATUM);
  snprintf(b, sizeof(b), "%u / %u", printer.layer, printer.totalLayers);
  ctext(b, 34, 38, 2, C_MUTED, C_BG, MC_DATUM);
  canvasEnd();

  // --- right column: time left / done / speed
  canvasBegin(124, 66, 112, 92, C_BG);
  ctext("Time left", 0, 0, 2, C_MUTED, C_BG);
  if (active) snprintf(b, sizeof(b), "%uh %02um", printer.remainingMin / 60, printer.remainingMin % 60);
  else strlcpy(b, "--", sizeof(b));
  ctext(b, 0, 18, 4, C_TEXT, C_BG);
  snprintf(b, sizeof(b), "Done ~%s", eta);
  ctext(active ? b : bambuJobName(job), 0, 52, 2, C_MUTED, C_BG);
  ctext(bambuSpeedName(printer.speedLvl), 0, 70, 2, C_MUTED, C_BG);
  canvasEnd();

  // --- temperatures
  struct { const char* label; float cur, tgt; int x; } temps[2] = {
    { "Nozzle", printer.nozzle, printer.nozzleTarget, 8 },
    { "Bed",    printer.bed,    printer.bedTarget,    124 },
  };
  for (auto& t : temps) {
    canvasBegin(t.x, 172, 108, 44, C_BG);
    cround(0, 0, 108, 44, 10, C_CARD);
    ctext(t.label, 8, 5, 2, C_MUTED, C_CARD);
    snprintf(b, sizeof(b), "%.0f", t.cur);
    ctext(b, 8, 21, 4, C_TEXT, C_CARD);
    int vx = 8 + canvas->textWidth(b, 4);
    degreeMark(vx + 4, 24, C_TEXT);
    snprintf(b, sizeof(b), "/ %.0f", t.tgt);
    ctext(b, vx + 10, 27, 2, C_MUTED, C_CARD);
    canvasEnd();
  }

  // --- AMS swatches
  canvasBegin(0, 224, W, 44, C_BG);
  for (int i = 0; i < 4; i++) {
    int x = 8 + i * 57;
    const AmsTray& tr = printer.tray[i];
    if (!tr.present) {
      canvas->drawRoundRect(x + cvX, 4 + cvY, 52, 36, 7, C_CARD2);
      ctext("empty", x + 26, 22, 1, C_MUTED, C_BG, MC_DATUM);
      continue;
    }
    if (i == printer.trayNow) canvas->drawRoundRect(x - 2 + cvX, 2 + cvY, 56, 40, 9, C_TEXT);
    uint16_t c = rgbTo565(tr.rgb);
    cround(x, 4, 52, 36, 7, c);
    ctext(tr.type, x + 26, 22, 2, isLight(tr.rgb) ? RGB565(30, 30, 30) : C_TEXT, c, MC_DATUM);
  }
  canvasEnd();

  // --- footer: error or connection note
  canvasBegin(0, 270, W, 16, C_BG);
  if (printer.printError) {
    snprintf(b, sizeof(b), "Printer error %08lX", (unsigned long)printer.printError);
    ctext(b, W / 2, 8, 2, C_BAD, C_BG, MC_DATUM);
  } else if (!online) {
    ctext(printer.linkMsg, W / 2, 8, 2, C_WARN, C_BG, MC_DATUM);
  }
  canvasEnd();
}

// ====================================================================
// Navigation, alerts, main loop
// ====================================================================
void uiGoto(uint8_t s) {
  if (s == SCR_SETUP && screen != SCR_SETUP) settingsSave();
  screen = s;
  fullRedraw = true;
}

static void redrawAll() {
  invalidate();
  buildTabs();
  if (screen == SCR_PRINT && !tabsWithPrinter) screen = SCR_HOME;
  if (screen == SCR_TOUCHTEST) { drawTouchTestFrame(); return; }
  tft.fillScreen(C_BG);
  drawNav();
  drawTop();
  switch (screen) {
    case SCR_HOME:  drawHome(); break;
    case SCR_FOCUS: drawFocus(true); break;
    case SCR_CHART: drawChart(true); break;
    case SCR_CLOCK: drawClock(true); break;
    case SCR_SETUP: drawSetup(true); break;
    case SCR_PRINT: drawPrint(true); break;
  }
}

static void handleAlerts() {
  PrinterJob ended;
  if (bambuTakeEvent(ended)) {
    uiWake();
    if (ended == PJ_FINISH) uiToast("Print finished", C_GOOD, 10000);
    else                    uiToast("Print failed", C_BAD, 10000);
    beepPlay(ended == PJ_FINISH ? BEEP_OK : BEEP_ALARM);
  }

  PomoPhase done;
  if (pomoTakeFinished(done)) {
    uiWake();
    if (done == PH_WORK) uiToast("Focus done - take a break!", C_GOOD, 6000);
    else                 uiToast("Break over - back to focus", uiAccent(), 6000);
    if (cfg.pomoSound) beepPlay(done == PH_WORK ? BEEP_PHASE_BREAK : BEEP_PHASE_WORK);
  }

  if (cfg.co2Alarm && air.scdValid) {
    if (!co2AlarmLatched && air.co2 >= cfg.co2Bad) {
      co2AlarmLatched = true;
      uiWake();
      char m[40]; snprintf(m, sizeof(m), "Ventilate! CO2 %u ppm", air.co2);
      uiToast(m, C_BAD, 8000);
      beepPlay(BEEP_ALARM);
    } else if (co2AlarmLatched && air.co2 < cfg.co2Warn) {
      co2AlarmLatched = false;
    }
  }
}

void uiInit() {
  tft.init();
  applyDisplay();
#if PIN_BACKLIGHT >= 0
  pinMode(PIN_BACKLIGHT, OUTPUT);
  backlight(cfg.brightness);
#endif
  tft.fillScreen(C_BG);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(uiAccent(), C_BG);
  tft.drawString(FW_NAME, W / 2, H / 2 - 14, 4);
  tft.setTextColor(C_MUTED, C_BG);
  tft.drawString("starting sensors...", W / 2, H / 2 + 14, 2);
  screen = cfg.startScreen % 4;
  buildTabs();
  lastActivity = millis();
}

void uiLoop() {
  uint32_t now = millis();

  if (displayApplyPending) { displayApplyPending = false; applyDisplay(); }
  if (calPending) {
    calPending = false;
    uiWake();
    touchCalibrate();
    fullRedraw = true;
  }

  handleAlerts();
  if (bambuActive() != tabsWithPrinter) fullRedraw = true;   // printer added/removed

  if (screen == SCR_TOUCHTEST && !sleeping) {
    if (fullRedraw) { fullRedraw = false; redrawAll(); }
    loopTouchTest();
    return;
  }

  TouchEvent e = touchPoll();
  if (e.type != T_NONE) {
    lastActivity = now;
    if (sleeping) {               // first touch only wakes the screen
      displaySleep(false);
      touchSuppressUntilRelease();
      return;
    }
    if (e.type == T_DOWN && cfg.touchBeep) beepPlay(BEEP_CLICK);
  }

  // screen timeout (never while a focus timer is on screen and running)
  bool keepOn = screen == SCR_FOCUS && pomo.running;
  if (cfg.screenTimeout && !sleeping && !keepOn && now - lastActivity > cfg.screenTimeout * 1000UL) {
    displaySleep(true);
  }
  if (sleeping) return;

  // nav bar
  if (e.type == T_TAP && e.y >= NAV_Y) {
    uint8_t i = e.x / (W / tabCount);
    if (i < tabCount && tabs[i] != screen) uiGoto(tabs[i]);
    e.type = T_NONE;
  }

  if (e.type != T_NONE) {
    switch (screen) {
      case SCR_HOME:  touchHome(e); break;
      case SCR_FOCUS: touchFocus(e); break;
      case SCR_CHART: touchChart(e); break;
      case SCR_SETUP: touchSetup(e); break;
      default: break;
    }
  }

  if (fullRedraw) {
    fullRedraw = false;
    redrawAll();
    lastFrame = now;
    return;
  }

  if (now - lastFrame < 100) return;   // ~10 fps is plenty
  lastFrame = now;

  // toast expiry needs a top-bar repaint
  bool toastNow = now < toastUntil;
  if (toastOnScreen != toastNow) { toastOnScreen = toastNow; sigTop[0] = 0; }
  drawTop();

  switch (screen) {
    case SCR_HOME:  drawHome(); break;
    case SCR_FOCUS: drawFocus(false); break;
    case SCR_CHART: drawChart(false); break;
    case SCR_CLOCK: drawClock(false); break;
    case SCR_SETUP: drawSetup(false); break;
    case SCR_PRINT: drawPrint(false); break;
  }
}
