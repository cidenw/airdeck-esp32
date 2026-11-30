/*
  Air Quality Monitor Dashboard
  - ESP32
  - TFT_eSPI + XPT2046 (SPIFFS calibration)
  - Portrait 240x320
  - SCD41: CO2 / Temp / Humidity
  - MQ-135: Relative VOC index
*/

#include "FS.h"
#include <SPI.h>
#include <Wire.h>
#include <TFT_eSPI.h>
#include <SensirionI2cScd4x.h>

// ======================================================
// Globals
// ======================================================
TFT_eSPI tft;
SensirionI2cScd4x scd4x;

// ======================================================
// Files
// ======================================================
#define CALIBRATION_FILE "/TouchCalDataAQ"
#define BASELINE_FILE    "/mq135_baseline"
#define REPEAT_CAL false

// ======================================================
// MQ-135
// ======================================================
#define MQ135_PIN 34
#define MQ_SAMPLES 10
#define BASELINE_WINDOW_MS 10000UL

long mqAvgAcc = 0;
int  lastMqAvg = 0;

int  baseline = 0;
bool baselineReady = false;
unsigned long baselineStartMs = 0;
long baselineSum = 0;
int  baselineCount = 0;

// ======================================================
// SCD41
// ======================================================
#define SCD_INTERVAL_MS 5000

uint16_t scdCO2 = 0;
float scdTemp = 0.0;
float scdHum  = 0.0;
unsigned long lastSCDRead = 0;

// ======================================================
// UI / Colors (RGB565)
// ======================================================
#define COLOR_WHITE    0x0000
#define COLOR_GREY     0x9a73
#define COLOR_SHADOW   0x0000
#define COLOR_TEXT     0xffff
#define COLOR_SUBTEXT  0xC618

#define COLOR_RED      0x07ff
#define COLOR_ORANGE   0xFD20
#define COLOR_BLUE     0xffe0

#define STATIC_BG COLOR_WHITE
#define VAL_BG_NORMAL COLOR_GREY

// ======================================================
// Fonts
// ======================================================
#define FONT_TITLE  2
#define FONT_LABEL  1
#define FONT_VALUE  3

// ======================================================
// Pomodoro config
// ======================================================
#define POMO_WORK_MIN   25
#define POMO_BREAK_MIN  5
#define POMO_WARN_SEC   60   // change color when < 60s left

// ======================================================
// Thresholds
// ======================================================
#define CO2_NORMAL_MAX 1000
#define CO2_WARN_MAX   1500

// ======================================================
// Runtime state
// ======================================================
int vocIndex = 0;
uint16_t lastCO2CardBg = 0xFFFF;
uint16_t lastVOCCardBg = 0xFFFF;
uint16_t currentBG     = STATIC_BG;
// ======================================================
// Pomodoro state
// ======================================================
bool pomoRunning = false;
bool pomoIsWork  = true;

unsigned long pomoStartMs = 0;
unsigned long pomoPausedMs = 0;

unsigned long lastTapMs = 0;
#define DOUBLE_TAP_MS 350

// ======================================================
// Baseline persistence
// ======================================================
bool loadBaseline() {
  if (!SPIFFS.exists(BASELINE_FILE)) return false;
  File f = SPIFFS.open(BASELINE_FILE, "r");
  if (!f) return false;

  int val = f.parseInt();
  f.close();

  if (val > 3) {
    baseline = val;
    baselineReady = true;
    Serial.printf("Loaded VOC baseline: %d\n", baseline);
    return true;
  }
  return false;
}

void saveBaseline() {
  File f = SPIFFS.open(BASELINE_FILE, "w");
  if (!f) return;
  f.print(baseline);
  f.close();
  Serial.printf("Saved VOC baseline: %d\n", baseline);
}

// ======================================================
// SCD41 init
// ======================================================
bool initSCD41() {
  Wire.begin(21, 22);
  scd4x.begin(Wire, 0x62);

  int16_t err = scd4x.stopPeriodicMeasurement();
  if (err != 0 && err != 0x10C) {
    Serial.printf("[SCD41] stop error: 0x%X\n", err);
  }

  delay(500);

  err = scd4x.startPeriodicMeasurement();
  if (err != 0) {
    Serial.printf("[SCD41] start error: 0x%X\n", err);
    return false;
  }

  delay(5500);
  Serial.println("[SCD41] Measurement started");
  return true;
}

// ======================================================
// Setup
// ======================================================
void setup() {
  Serial.begin(115200);
  delay(1000);

  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  if (!SPIFFS.begin()) {
    SPIFFS.format();
    SPIFFS.begin();
  }

  loadBaseline();
  initSCD41();

  tft.init();
  tft.setRotation(2);
  touch_calibrate();   // <-- REQUIRED
  drawLayout();
  drawValues();
}

// ======================================================
// Loop
// ======================================================
void loop() {
  readSCD41();
  vocIndex = readMQ135VOC();

  handlePomodoroTouch();
  updateBackground();
  drawValues();

  delay(1000);
}

// ======================================================
// Card color helpers
// ======================================================
uint16_t getCO2CardBg() {
  if (scdCO2 == 0) return COLOR_GREY;
  if (scdCO2 <= CO2_NORMAL_MAX) return COLOR_GREY;
  if (scdCO2 <= CO2_WARN_MAX)   return COLOR_ORANGE;
  return COLOR_RED;
}

uint16_t getVOCCardBg() {
  if (!baselineReady) return COLOR_GREY;
  if (vocIndex <= 50)  return COLOR_GREY;
  if (vocIndex <=150)  return COLOR_ORANGE;
  return COLOR_RED;
}

// ======================================================
// Background update
// ======================================================
void updateBackground() {
  uint16_t co2Bg = getCO2CardBg();
  uint16_t vocBg = getVOCCardBg();

  if (co2Bg != lastCO2CardBg || vocBg != lastVOCCardBg) {
    lastCO2CardBg = co2Bg;
    lastVOCCardBg = vocBg;
    drawLayout();
  }
}

// ======================================================
// UI
// ======================================================
void drawLayout() {
  tft.fillScreen(currentBG);

  tft.setTextDatum(TC_DATUM);
  tft.setTextColor(COLOR_TEXT, currentBG);
  tft.setTextSize(FONT_TITLE);
  tft.drawString("Air Quality Monitor", 120, 16);

  drawMuiCard(12,  40, 216, 60, getCO2CardBg());
  drawMuiCard(12, 110, 100, 60, getVOCCardBg());
  drawMuiCard(128,110, 100, 60, COLOR_GREY);
  drawMuiCard(12, 180, 100, 60, COLOR_GREY);
  drawMuiCard(128,180,100, 60, COLOR_GREY);

  drawMuiCard(12, 250, 216, 60, COLOR_GREY);

}

void drawMuiCard(int x, int y, int w, int h, uint16_t bg) {
  tft.fillRoundRect(x + 3, y + 4, w, h, 10, COLOR_SHADOW);
  tft.fillRoundRect(x, y, w, h, 10, bg);
}

void drawMuiCardContent(
  int x, int y, int w,
  const char* label,
  const String& value,
  const char* unit,
  uint16_t bg
) {
  
  // Determine if value is normal (for CO2 and VOC)
  bool abnormal = false;
  if (strcmp(label, "CO2 (ppm)") == 0) {
    int co2Val = value.toInt();
    abnormal = (co2Val > CO2_NORMAL_MAX);
  } else if (strcmp(label, "VOC Index") == 0) {
    int vocVal = value.toInt();
    abnormal = (vocVal > 50); // Use your own threshold if needed
  }

  tft.fillRect(x + 8, y + 24, w - 16, 40, bg);


  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(abnormal ? COLOR_WHITE : COLOR_SUBTEXT, bg);
  tft.setTextSize(FONT_LABEL);
  tft.drawString(label, x + 12, y + 8);

  tft.setTextSize(FONT_VALUE);
  tft.setTextColor(abnormal ? COLOR_WHITE : COLOR_TEXT, bg);
  tft.drawString(value, x + 12, y + 28);

  if (unit && *unit) {
    int unitX = x + 12 + tft.textWidth(value) + 4;
    tft.setTextSize(1);
    tft.setTextColor(abnormal ? COLOR_WHITE : COLOR_TEXT, bg);
    tft.drawString(unit, unitX, y + 34);
  }
}

void drawValues() {
  drawMuiCardContent(12, 40, 216, "CO2 (ppm)",
    scdCO2 ? String(scdCO2) : "--", "ppm", getCO2CardBg());

  drawMuiCardContent(12,110,100,
    baselineReady ? "VOC Index" : "Calibrating...",
    baselineReady ? String(vocIndex) : String(lastMqAvg),
    baselineReady ? "" : "raw", getVOCCardBg());

  drawMuiCardContent(128,110,100, "VOC Raw", String(lastMqAvg), "", COLOR_GREY);
  drawMuiCardContent(12,180,100, "Temperature",
    scdTemp ? String(scdTemp,1) : "--", "°C", COLOR_GREY);
  drawMuiCardContent(128,180,100, "Humidity",
    scdHum ? String(scdHum,1) : "--", "%", COLOR_GREY);

  drawPomodoro();

}

void drawPomodoro() {
  long sec = getPomoRemainingSec();
  int min = sec / 60;
  int s   = sec % 60;

  char buf[16];
  sprintf(buf, "%02d:%02d", min, s);

  bool warn = sec <= POMO_WARN_SEC;

  uint16_t bg =
    warn ? COLOR_RED :
    pomoIsWork ? COLOR_BLUE : COLOR_ORANGE;

  drawMuiCardContent(
    12, 250, 216,
    pomoIsWork ? "FOCUS" : "BREAK",
    buf,
    pomoRunning ? "" : "paused",
    bg
  );
}

// ======================================================
// MQ-135
// ======================================================
int readMQ135VOC() {
  int raw = analogRead(MQ135_PIN);

  mqAvgAcc = mqAvgAcc - (mqAvgAcc / MQ_SAMPLES) + raw;
  int avg = mqAvgAcc / MQ_SAMPLES;
  lastMqAvg = avg;

  if (!baselineReady) {
    if (!baselineStartMs) baselineStartMs = millis();
    baselineSum += avg;
    baselineCount++;

    if (millis() - baselineStartMs >= BASELINE_WINDOW_MS) {
      baseline = baselineSum / baselineCount;
      baselineReady = baseline > 3;
      if (baselineReady) saveBaseline();
      baselineSum = baselineCount = 0;
      baselineStartMs = millis();
    }
    return 0;
  }

  int delta = avg - baseline;
  int voc = map(delta, 0, 120, 0, 300);
  return constrain(voc, 0, 300);
}

// ======================================================
// SCD41
// ======================================================
void readSCD41() {
  if (millis() - lastSCDRead < SCD_INTERVAL_MS) return;
  lastSCDRead = millis();

  bool ready = false;
  int16_t err = scd4x.getDataReadyStatus(ready);

  if (err == 0x10C) {
    initSCD41();
    return;
  }
  if (err || !ready) return;

  uint16_t co2;
  float t, h;
  err = scd4x.readMeasurement(co2, t, h);
  if (err || co2 == 0) return;

  scdCO2 = co2;
  scdTemp = t;
  scdHum  = h;
}

unsigned long getPomoDurationMs() {
  return (pomoIsWork ? POMO_WORK_MIN : POMO_BREAK_MIN) * 60000UL;
}

long getPomoRemainingSec() {
  if (!pomoRunning && pomoPausedMs == 0) {
    return getPomoDurationMs() / 1000;
  }

  unsigned long elapsed =
    pomoRunning
      ? millis() - pomoStartMs
      : pomoPausedMs - pomoStartMs;

  long remain = (getPomoDurationMs() - elapsed) / 1000;
  return max(remain, 0L);
}

void handlePomodoroTouch() {
  uint16_t x, y;
  if (!tft.getTouch(&x, &y)) return;

  unsigned long now = millis();

  // Double tap
  if (now - lastTapMs < DOUBLE_TAP_MS) {
    pomoRunning = false;
    pomoPausedMs = 0;
    pomoIsWork = !pomoIsWork;   // toggle mode
    lastTapMs = 0;
    drawLayout();
    return;
  }

  // Single tap (toggle start / pause)
  lastTapMs = now;

  if (!pomoRunning) {
    pomoRunning = true;
    pomoStartMs = millis() - (pomoPausedMs ? (pomoPausedMs - pomoStartMs) : 0);
  } else {
    pomoRunning = false;
    pomoPausedMs = millis();
  }
}

// ======================================================
// Touch calibration
// ======================================================
void touch_calibrate() {
  uint16_t calData[5];
  bool calOK = false;

  if (SPIFFS.exists(CALIBRATION_FILE) && !REPEAT_CAL) {
    File f = SPIFFS.open(CALIBRATION_FILE, "r");
    if (f && f.readBytes((char*)calData, 14) == 14) {
      calOK = true;
    }
    f.close();
  }

  if (calOK) {
    tft.setTouch(calData);
  } else {
    tft.fillScreen(COLOR_WHITE);
    tft.setTextColor(TFT_BLACK);
    tft.setTextFont(2);
    tft.setCursor(20, 20);
    tft.println("Touch corners");

    tft.calibrateTouch(calData, TFT_MAGENTA, COLOR_WHITE, 15);

    File f = SPIFFS.open(CALIBRATION_FILE, "w");
    if (f) {
      f.write((uint8_t*)calData, 14);
      f.close();
    }

    tft.setTouch(calData);
  }
}
