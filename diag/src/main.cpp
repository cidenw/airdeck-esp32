/*
  Touch + I2C diagnostic (no hardware changes needed)

  Tests whether touch and the SCD41 can work at the same time while
  GPIO21 was both TOUCH_CS and I2C SDA; SDA now on GPIO27. Init order matches the old sketch:
  Wire first, then the TFT.

  Three phases, 20 s each. Tap the screen repeatedly during each one:
    A  as booted       (Wire.begin, then tft.init)
    B  after Wire.begin(SDA_PIN,22) runs again (what the old 0x10C re-init did)
    C  after pinMode(TOUCH_CS, OUTPUT) gives the pin back to the touch chip

  Serial (115200) prints a line every 2 s plus a summary at the end.
  The screen shows the same numbers.
*/
#include <Arduino.h>
#include <FS.h>
#include <SPIFFS.h>
#include <Wire.h>
#include <TFT_eSPI.h>
#include <SensirionI2cScd4x.h>

#define SDA_PIN 27   // moved off GPIO21 (touch CS)
TFT_eSPI tft;
SensirionI2cScd4x scd;

struct Stats {
  uint32_t touches = 0;      // getTouch() true
  uint16_t maxZ = 0;         // highest raw pressure seen
  uint32_t scdReads = 0;     // successful CO2 readings
  uint32_t scdErrors = 0;    // I2C errors
  uint16_t lastCo2 = 0;
};

static const char* PHASE_NAME[3] = {
  "A as booted", "B after Wire.begin again", "C after pinMode(TOUCH_CS)"
};
static const uint32_t PHASE_MS = 20000;

Stats st[3];
int phase = 0;
uint32_t phaseStart = 0, lastPrint = 0, lastScd = 0;

void loadCal() {
  uint16_t cal[5];
  if (SPIFFS.begin() && SPIFFS.exists("/TouchCalDataAQ")) {
    fs::File f = SPIFFS.open("/TouchCalDataAQ", "r");
    if (f && f.readBytes((char*)cal, sizeof(cal)) == sizeof(cal)) {
      tft.setTouch(cal);
      Serial.println("calibration: loaded /TouchCalDataAQ");
      return;
    }
  }
  Serial.println("calibration: none found (touch coordinates may be off, presses still count)");
}

void drawScreen() {
  tft.fillRect(0, 60, 240, 200, TFT_BLACK);
  tft.setTextDatum(TL_DATUM);
  for (int p = 0; p < 3; p++) {
    int y = 64 + p * 64;
    uint16_t c = p == phase ? TFT_YELLOW : (p < phase ? TFT_WHITE : TFT_DARKGREY);
    tft.setTextColor(c, TFT_BLACK);
    tft.drawString(PHASE_NAME[p], 8, y, 2);
    char b[48];
    snprintf(b, sizeof(b), "touch %lu  z %u", (unsigned long)st[p].touches, st[p].maxZ);
    tft.drawString(b, 16, y + 18, 2);
    snprintf(b, sizeof(b), "CO2 ok %lu err %lu  %u ppm", (unsigned long)st[p].scdReads,
             (unsigned long)st[p].scdErrors, st[p].lastCo2);
    tft.drawString(b, 16, y + 36, 2);
  }
}

void enterPhase(int p) {
  phase = p;
  phaseStart = millis();
  if (p == 1) {
    Wire.begin(SDA_PIN, 22);
    Serial.println("\n>>> phase B: called Wire.begin(SDA_PIN,22) again");
  } else if (p == 2) {
    pinMode(TOUCH_CS, OUTPUT);
    digitalWrite(TOUCH_CS, HIGH);
    Serial.println("\n>>> phase C: called pinMode(TOUCH_CS, OUTPUT)");
  }
  tft.fillRect(0, 0, 240, 56, TFT_NAVY);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_NAVY);
  tft.drawString("TAP THE SCREEN", 120, 18, 4);
  tft.drawString(PHASE_NAME[p], 120, 42, 2);
}

void summary() {
  Serial.println("\n================ SUMMARY ================");
  for (int p = 0; p < 3; p++) {
    Serial.printf("%-28s touches %-5lu maxZ %-5u CO2 ok %-3lu err %lu\n", PHASE_NAME[p],
                  (unsigned long)st[p].touches, st[p].maxZ,
                  (unsigned long)st[p].scdReads, (unsigned long)st[p].scdErrors);
  }
  Serial.println("Both touch and CO2 working in one phase = they can share GPIO21 that way.");
  Serial.println("=========================================");
  tft.fillRect(0, 0, 240, 56, TFT_DARKGREEN);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_DARKGREEN);
  tft.drawString("DONE", 120, 18, 4);
  tft.drawString("see serial summary", 120, 42, 2);
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== touch + I2C diagnostic ===");
  Serial.printf("TOUCH_CS = GPIO%d, I2C SDA = GPIO%d, SCL = GPIO22\n", TOUCH_CS, SDA_PIN);

  // Same order as the old sketch
  Wire.begin(SDA_PIN, 22);
  scd.begin(Wire, 0x62);
  scd.stopPeriodicMeasurement();
  delay(500);
  int16_t e = scd.startPeriodicMeasurement();
  Serial.printf("SCD41 start: %s (err %d)\n", e ? "FAILED" : "ok", e);

  tft.init();
  tft.setRotation(2);
  tft.invertDisplay(false);
  tft.fillScreen(TFT_BLACK);
  loadCal();
  enterPhase(0);
  drawScreen();
}

void loop() {
  if (phase > 2) { delay(100); return; }
  Stats& s = st[phase];

  uint16_t x, y;
  if (tft.getTouch(&x, &y)) {
    s.touches++;
    tft.fillCircle(x, y, 3, TFT_GREEN);
  }
  uint16_t z = tft.getTouchRawZ();
  if (z > s.maxZ) s.maxZ = z;

  if (millis() - lastScd > 1000) {
    lastScd = millis();
    bool ready = false;
    int16_t err = scd.getDataReadyStatus(ready);
    if (err) s.scdErrors++;
    else if (ready) {
      uint16_t co2; float t, h;
      err = scd.readMeasurement(co2, t, h);
      if (err) s.scdErrors++;
      else if (co2) { s.scdReads++; s.lastCo2 = co2; }
    }
  }

  if (millis() - lastPrint > 2000) {
    lastPrint = millis();
    Serial.printf("[%s] touches %lu maxZ %u | CO2 ok %lu err %lu last %u ppm\n",
                  PHASE_NAME[phase], (unsigned long)s.touches, s.maxZ,
                  (unsigned long)s.scdReads, (unsigned long)s.scdErrors, s.lastCo2);
    drawScreen();
  }

  if (millis() - phaseStart > PHASE_MS) {
    if (phase < 2) enterPhase(phase + 1);
    else { phase = 3; summary(); }
  }
  delay(20);
}
