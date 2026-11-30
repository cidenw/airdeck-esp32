#include "sensors.h"
#include "settings.h"
#include <Wire.h>
#include <FS.h>
#include <SPIFFS.h>
#include <SensirionI2cScd4x.h>

AirData air;
History hist;

static SensirionI2cScd4x scd;
static uint32_t lastScdPoll = 0;
static uint32_t lastMqSample = 0;
static uint32_t lastHistory = 0;
static float    mqEma = -1;

static uint32_t baselineStart = 0;
static long     baselineSum = 0;
static int      baselineCount = 0;
static bool     baselineDirty = false;
static uint32_t baselineSavedAt = 0;

// ------------------------------------------------------------------ SCD41
static bool scdStart() {
  // Harmless if the bus is already running; recovers it if it was reset.
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  scd.begin(Wire, SCD41_ADDR);
  scd.wakeUp();
  scd.stopPeriodicMeasurement();
  delay(500);
  scd.reinit();
  delay(30);

  if (cfg.altitude) scd.setSensorAltitude(cfg.altitude);
  scd.setAutomaticSelfCalibrationEnabled(cfg.scdAsc ? 1 : 0);

  int16_t err = scd.startPeriodicMeasurement();
  if (err) {
    Serial.printf("[scd41] start failed: %d\n", err);
    air.scdOk = false;
    return false;
  }
  Serial.println("[scd41] periodic measurement started");
  air.scdOk = true;
  air.scdAt = millis();   // give it time before declaring stale
  return true;
}

void sensorsApplyConfig() {
  // settings that need the sensor idle
  scd.stopPeriodicMeasurement();
  delay(500);
  scd.setSensorAltitude(cfg.altitude);
  scd.setAutomaticSelfCalibrationEnabled(cfg.scdAsc ? 1 : 0);
  scd.startPeriodicMeasurement();
  air.scdAt = millis();
}

bool sensorsForceCo2Cal(uint16_t ppm, int16_t& correction) {
  // Sensor must have been running in fresh air for >3 minutes beforehand.
  scd.stopPeriodicMeasurement();
  delay(500);
  uint16_t frc = 0;
  int16_t err = scd.performForcedRecalibration(ppm, frc);
  scd.startPeriodicMeasurement();
  air.scdAt = millis();
  if (err || frc == 0xFFFF) return false;
  correction = (int16_t)(frc - 0x8000);
  return true;
}

static void scdPoll() {
  if (millis() - lastScdPoll < SCD_POLL_MS) return;
  lastScdPoll = millis();

  bool ready = false;
  int16_t err = scd.getDataReadyStatus(ready);
  if (!err && ready) {
    uint16_t co2; float t, h;
    err = scd.readMeasurement(co2, t, h);
    if (!err && co2 > 0) {
      air.co2 = co2;
      air.tempC = t + cfg.tempOffset;
      air.hum = h;
      air.scdAt = millis();
      air.scdOk = true;
      air.scdValid = true;
    }
  }
  if (millis() - air.scdAt > SCD_STALE_MS) {
    Serial.println("[scd41] no data, re-initialising");
    air.scdOk = false;
    scdStart();
  }
}

// ------------------------------------------------------------------ MQ-135
static void saveBaseline() {
  fs::File f = SPIFFS.open(BASELINE_FILE, "w");
  if (!f) return;
  f.print(air.mqBaseline);
  f.close();
  baselineDirty = false;
  baselineSavedAt = millis();
  Serial.printf("[mq135] baseline saved: %d\n", air.mqBaseline);
}

static void loadBaseline() {
  if (!SPIFFS.exists(BASELINE_FILE)) return;
  fs::File f = SPIFFS.open(BASELINE_FILE, "r");
  if (!f) return;
  bool hasData = f.size() > 0;
  int v = f.parseInt();
  f.close();
  // 0 is a legitimate clean-air baseline: this module's output in clean air is
  // below the ESP32 ADC's ~0.1 V floor, so it reads 0 until gas is present.
  if (hasData && v >= 0 && v <= 4095) {
    air.mqBaseline = v;
    air.vocReady = true;
    Serial.printf("[mq135] baseline loaded: %d\n", v);
  }
}

void sensorsResetVocBaseline() {
  air.vocReady = false;
  air.voc = 0;
  baselineStart = 0;
  baselineSum = 0;
  baselineCount = 0;
  SPIFFS.remove(BASELINE_FILE);
}

static void mqPoll() {
  if (millis() - lastMqSample < MQ_SAMPLE_MS) return;
  lastMqSample = millis();

  int raw = analogRead(PIN_MQ135);
  mqEma = (mqEma < 0) ? raw : mqEma * 0.9f + raw * 0.1f;
  air.mqRaw = (int)mqEma;

  if (!air.vocReady) {
    if (!baselineStart) baselineStart = millis();
    baselineSum += air.mqRaw;
    baselineCount++;
    if (millis() - baselineStart >= MQ_BASELINE_MS) {
      int b = baselineSum / max(baselineCount, 1);
      baselineStart = 0; baselineSum = 0; baselineCount = 0;
      air.mqBaseline = b;      // may legitimately be 0 (see loadBaseline)
      air.vocReady = true;
      saveBaseline();
    }
    return;
  }

  // Clean-air tracking: if air gets cleaner than baseline, follow it down.
  if (air.mqRaw < air.mqBaseline - 2) {
    air.mqBaseline = air.mqRaw;
    baselineDirty = true;
  }
  if (baselineDirty && millis() - baselineSavedAt > 30UL * 60UL * 1000UL) saveBaseline();

  int delta = air.mqRaw - air.mqBaseline;
  air.voc = constrain(map(delta, 0, 120, 0, 300), 0, 300);
}

// ------------------------------------------------------------------ history
int histIndex(int i) {
  int start = (hist.head + HISTORY_LEN - hist.count) % HISTORY_LEN;
  return (start + i) % HISTORY_LEN;
}

static void historyPush() {
  hist.co2[hist.head]    = air.co2;
  hist.temp10[hist.head] = (int16_t)lroundf(air.tempC * 10);
  hist.hum[hist.head]    = (uint8_t)constrain(lroundf(air.hum), 0, 100);
  hist.voc[hist.head]    = air.vocReady ? air.voc : 0;
  hist.head = (hist.head + 1) % HISTORY_LEN;
  if (hist.count < HISTORY_LEN) hist.count++;
  hist.seq++;
}

static void historyPoll() {
  if (!air.scdValid) return;
  // first sample as soon as data exists, then every interval
  if (hist.count == 0 || millis() - lastHistory >= HISTORY_INTERVAL_MS) {
    lastHistory = millis();
    historyPush();
  }
}

// ------------------------------------------------------------------ public
void sensorsInit() {
  memset(&air, 0, sizeof(air));
  memset(&hist, 0, sizeof(hist));

  analogReadResolution(12);
  analogSetPinAttenuation(PIN_MQ135, ADC_11db);
  loadBaseline();

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(100000);
  scdStart();
}

void sensorsLoop() {
  scdPoll();
  mqPoll();
  historyPoll();
}

AirLevel co2Level() {
  if (!air.scdValid) return AIR_UNKNOWN;
  if (air.co2 >= cfg.co2Bad)  return AIR_BAD;
  if (air.co2 >= cfg.co2Warn) return AIR_WARN;
  return AIR_GOOD;
}

AirLevel vocLevel() {
  if (!air.vocReady) return AIR_UNKNOWN;
  if (air.voc >= cfg.vocBad)  return AIR_BAD;
  if (air.voc >= cfg.vocWarn) return AIR_WARN;
  return AIR_GOOD;
}

AirLevel overallLevel() {
  AirLevel a = co2Level(), b = vocLevel();
  return a > b ? a : b;
}

const char* levelName(AirLevel l) {
  switch (l) {
    case AIR_GOOD: return "Good";
    case AIR_WARN: return "Fair";
    case AIR_BAD:  return "Poor";
    default:       return "--";
  }
}

float displayTemp(float c) { return cfg.useFahrenheit ? c * 9.0f / 5.0f + 32.0f : c; }
const char* tempUnit() { return cfg.useFahrenheit ? "F" : "C"; }
