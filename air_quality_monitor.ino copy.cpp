#include <Arduino.h>
/*
  Air Quality Monitor Dashboard
  - ESP32
  - TFT_eSPI
  - XPT2046 touch (calibration stored)
  - Portrait mode (240x320)
  - SCD41: CO2 / Temp / Humidity
  - MQ-135: VOC index (relative)
  - Dynamic VOC-based background
*/

#include "FS.h"
#include <SPI.h>
#include <Wire.h>
#include <TFT_eSPI.h>
#include <SensirionI2cScd4x.h>

TFT_eSPI tft = TFT_eSPI();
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
int lastMqAvg = 0;

int baseline = 0;
bool baselineReady = false;
unsigned long baselineStartMs = 0;
long baselineSum = 0;
int baselineCount = 0;

// ======================================================
// SCD41
// ======================================================
uint16_t scdCO2 = 0;
float scdTemp = 0.0;
float scdHum  = 0.0;

unsigned long lastSCDRead = 0;
#define SCD_INTERVAL_MS 5000

// ======================================================
// Colors (dark UI)
// ======================================================
#define BG_CLEAN   0xF81F
#define COLOR_WHITE  0x0000

#define COLOR_GREY      0x18E3
#define COLOR_SHADOW    0x0000
#define COLOR_RED   TFT_CYAN
#define COLOR_TEXT      TFT_WHITE
#define COLOR_SUBTEXT   0xC618

// CO2 thresholds (ppm)
#define CO2_NORMAL_MAX 1000
#define CO2_WARN_MAX   1500

// Status colors for value backgrounds
#define VAL_BG_NORMAL  COLOR_GREY
#define COLOR_DARK_BLUE    0xFFE0
#define COLOR_CYAN     0xF800
#define COLOR_RED  0x001F
#define COLOR_ORANGE  0x053F
// ======================================================
// Fonts
// ======================================================
#define FONT_TITLE   2
#define FONT_LABEL   1
#define FONT_VALUE   3

#define STATIC_BG COLOR_WHITE


#define COLOR_GREY  0x18E3
#define CARD_BG_WARN    0xFFE0   // yellow
#define CARD_BG_BAD     0xF800   // red

// ======================================================
// Runtime state
// ======================================================
int vocIndex = 0;
uint16_t lastBG = 0xFFFF;

uint16_t currentBG = BG_CLEAN;
uint16_t lastCO2CardBg = 0xFFFF;
uint16_t lastVOCCardBg = 0xFFFF;

// ======================================================
// Baseline persistence
// ======================================================
bool loadBaseline();
void saveBaseline();
bool initSCD41();
void setup();
void loop();
uint16_t getCO2CardBg();
uint16_t getVOCCardBg();
void updateBackground();
void drawLayout();
void drawMuiCard(int x, int y, int w, int h, uint16_t bgColor);
uint16_t getCO2ValueBg();
uint16_t getVOCValueBg();
void drawMuiCardContent( int x, int y, int cardW, const char* label, String value, const char* unit, uint16_t cardBg );
void drawValues();
int readMQ135VOC();
void readSCD41();
void touch_calibrate();
bool loadBaseline() {
  if (!SPIFFS.exists(BASELINE_FILE)) return false;
  File f = SPIFFS.open(BASELINE_FILE, "r");
  if (!f) return false;

  int val = f.parseInt();
  f.close();

  if (val > 3) {
    baseline = val;
    baselineReady = true;
    Serial.print("Loaded VOC baseline: ");
    Serial.println(baseline);
    return true;
  }
  return false;
}

void saveBaseline() {
  File f = SPIFFS.open(BASELINE_FILE, "w");
  if (!f) return;
  f.print(baseline);
  f.close();
  Serial.print("Saved VOC baseline: ");
  Serial.println(baseline);
}

// init scd41
bool initSCD41() {
  Wire.begin(21, 22);

  scd4x.begin(Wire, 0x62);

  // Force a clean state
  int16_t err = scd4x.stopPeriodicMeasurement();
  if (err != 0 && err != 0x10C) { // 0x10C can happen if it wasn't measuring yet
    Serial.print("[SCD41] stopPeriodicMeasurement error: 0x");
    Serial.println(err, HEX);
  }

  delay(500);

  err = scd4x.startPeriodicMeasurement();
  if (err != 0) {
    Serial.print("[SCD41] startPeriodicMeasurement error: 0x");
    Serial.println(err, HEX);
    return false;
  }

  Serial.println("[SCD41] Periodic measurement started");
  delay(5500); // allow first measurement cycle to complete

  return true;
}



// ======================================================
// Setup
// ======================================================
void setup() {
  currentBG = STATIC_BG;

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


  // TFT
  tft.init();
  tft.setRotation(2);
  touch_calibrate();

  drawLayout();
  drawValues();
}

// ======================================================
// Loop
// ======================================================
void loop() {
  readSCD41();
  vocIndex = readMQ135VOC();

  updateBackground();
  drawValues();

  delay(1000);
}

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
// Background logic
// ======================================================
void updateBackground() {
  uint16_t newCO2CardBg = getCO2CardBg();
  uint16_t newVOCCardBg = getVOCCardBg();

  bool needsRedraw = false;

  if (newCO2CardBg != lastCO2CardBg) {
    lastCO2CardBg = newCO2CardBg;
    needsRedraw = true;
  }

  if (newVOCCardBg != lastVOCCardBg) {
    lastVOCCardBg = newVOCCardBg;
    needsRedraw = true;
  }

  if (needsRedraw) {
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

  drawMuiCard(12, 40, 216, 60, getCO2CardBg());
  // VOC Index and Raw side by side
  drawMuiCard(12,110, 100, 60, getVOCCardBg());
  drawMuiCard(128,110,100, 60, COLOR_GREY);
  // Temperature and Humidity side by side
  drawMuiCard(12,180, 100, 60, COLOR_GREY);
  drawMuiCard(128,180,100, 60, COLOR_GREY);
}



void drawMuiCard(int x, int y, int w, int h, uint16_t bgColor) {
  tft.fillRoundRect(x + 3, y + 4, w, h, 10, COLOR_SHADOW);
  tft.fillRoundRect(x, y, w, h, 10, bgColor);
}

uint16_t getCO2ValueBg() {
  if (scdCO2 == 0) return VAL_BG_NORMAL;

  if (scdCO2 <= CO2_NORMAL_MAX) return VAL_BG_NORMAL;
  if (scdCO2 <= CO2_WARN_MAX)   return COLOR_DARK_BLUE;
  return COLOR_CYAN;
}

uint16_t getVOCValueBg() {
  if (!baselineReady) return VAL_BG_NORMAL;

  if (vocIndex <= 60)  return VAL_BG_NORMAL;
  if (vocIndex <=120)  return COLOR_DARK_BLUE;
  return COLOR_CYAN;
}

void drawMuiCardContent(
  int x, int y, int cardW,
  const char* label,
  String value,
  const char* unit,
  uint16_t cardBg
) {
  tft.fillRect(x + 8, y + 24, cardW - 16, 40, cardBg);

  // Label (transparent)
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(COLOR_SUBTEXT);
  tft.setTextSize(FONT_LABEL);
  tft.drawString(label, x + 12, y + 8);

  // Value (transparent)
  tft.setTextColor(COLOR_RED);
  tft.setTextSize(FONT_VALUE);

  int valueX = x + 12;
  int valueY = y + 28;
  tft.drawString(value, valueX, valueY);

  // Unit (transparent)
  if (unit && strlen(unit)) {
    int valueWidth = tft.textWidth(value);

    tft.setTextSize(1);
    tft.setTextColor(COLOR_SUBTEXT);

    int unitX = valueX + valueWidth + 4;
    int unitY = valueY + 6;

    tft.drawString(unit, unitX, unitY);
  }
}



void drawValues() {
  drawMuiCardContent(
    12, 40, 216,
    "CO2 (ppm)",
    scdCO2 ? String(scdCO2) : "--",
    "ppm",
    getCO2CardBg()
  );

  // VOC Index
  drawMuiCardContent(
    12, 110, 100,
    baselineReady ? "VOC Index" : "Calibrating VOC...",
    baselineReady ? String(vocIndex) : String(lastMqAvg),
    baselineReady ? "" : "raw",
    getVOCCardBg()
  );
  // VOC Raw
  drawMuiCardContent(
    128, 110, 100,
    "VOC Raw",
    String(lastMqAvg),
    "",
    COLOR_GREY
  );

  // Temperature
  drawMuiCardContent(
    12, 180, 100,
    "Temperature",
    scdTemp ? String(scdTemp, 1) : "--",
    "°C",
    COLOR_GREY
  );

  // Humidity
  drawMuiCardContent(
    128,180,100,
    "Humidity",
    scdHum ? String(scdHum, 1) : "--",
    "%",
    COLOR_GREY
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

  // Log raw value for debugging
  Serial.print("[MQ135] Raw: ");
  Serial.println(raw);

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
  //int voc = map(delta, 0, 200, 0, 300);
  int voc = map(delta, 0, 120, 0, 300);
  // Log VOC index for debugging
  Serial.print("[MQ135] VOC Index: ");
  Serial.println(voc);
  return constrain(voc, 0, 300);
}

// ======================================================
// SCD41
// ======================================================
void readSCD41() {
  if (millis() - lastSCDRead < SCD_INTERVAL_MS) return;
  lastSCDRead = millis();

  bool dataReady = false;
  int16_t error = scd4x.getDataReadyStatus(dataReady);

  if (error == 0x10C) {
    Serial.println("[SCD41] Not measuring (0x10C) -> restarting...");
    initSCD41();
    return;
  }

  if (error != 0) {
    Serial.print("[SCD41] Status error: 0x");
    Serial.println(error, HEX);
    return;
  }

  if (!dataReady) {
    Serial.println("[SCD41] Data not ready");
    return;
  }

  uint16_t co2;
  float temp, hum;

  error = scd4x.readMeasurement(co2, temp, hum);
  if (error != 0 || co2 == 0) {
    Serial.print("[SCD41] Read error: 0x");
    Serial.println(error, HEX);
    return;
  }

  scdCO2  = co2;
  scdTemp = temp;
  scdHum  = hum;

  Serial.print("[SCD41] CO2=");
  Serial.print(co2);
  Serial.print(" ppm | Temp=");
  Serial.print(temp, 1);
  Serial.print(" C | RH=");
  Serial.print(hum, 1);
  Serial.println(" %");
}



// ======================================================
// Touch calibration
// ======================================================
void touch_calibrate() {
  uint16_t calData[5];
  bool calOK = false;

  if (SPIFFS.exists(CALIBRATION_FILE) && !REPEAT_CAL) {
    File f = SPIFFS.open(CALIBRATION_FILE, "r");
    if (f && f.readBytes((char*)calData, 14) == 14) calOK = true;
    f.close();
  }

  if (calOK) {
    tft.setTouch(calData);
  } else {
    tft.fillScreen(currentBG);
    tft.setTextColor(TFT_WHITE, currentBG);
    tft.setTextFont(2);
    tft.setCursor(20, 20);
    tft.println("Touch corners");

    tft.calibrateTouch(calData, TFT_MAGENTA, currentBG, 15);

    File f = SPIFFS.open(CALIBRATION_FILE, "w");
    if (f) {
      f.write((const unsigned char*)calData, 14);
      f.close();
    }
  }
}

