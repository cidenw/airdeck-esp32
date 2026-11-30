#pragma once
#include <Arduino.h>
#include "config.h"

enum AirLevel : uint8_t { AIR_UNKNOWN, AIR_GOOD, AIR_WARN, AIR_BAD };

struct AirData {
  bool     scdOk;        // sensor responding
  bool     scdValid;     // have at least one reading
  uint16_t co2;
  float    tempC;        // offset already applied
  float    hum;
  uint32_t scdAt;        // millis of last reading

  int      mqRaw;        // smoothed ADC value
  int      mqBaseline;
  bool     vocReady;
  int      voc;          // relative index 0..300
};

struct History {
  uint16_t co2[HISTORY_LEN];
  int16_t  temp10[HISTORY_LEN]; // degC x10
  uint8_t  hum[HISTORY_LEN];
  uint16_t voc[HISTORY_LEN];
  uint16_t count;               // valid samples
  uint16_t head;                // next write index
  uint32_t seq;                 // increments on every new sample
};

extern AirData air;
extern History hist;

void     sensorsInit();
void     sensorsLoop();
void     sensorsApplyConfig();            // altitude / ASC after settings change
void     sensorsResetVocBaseline();
bool     sensorsForceCo2Cal(uint16_t ppm, int16_t& correction);
AirLevel co2Level();
AirLevel vocLevel();
AirLevel overallLevel();
const char* levelName(AirLevel l);
float    displayTemp(float c);            // converts to F if configured
const char* tempUnit();
// index 0 = oldest sample
int      histIndex(int i);
