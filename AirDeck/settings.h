#pragma once
#include <Arduino.h>

// All runtime-configurable options. Persisted to NVS (Preferences).
struct Settings {
  // ---- network / system ----
  char wifiSsid[33];
  char wifiPass[65];
  char hostname[32];
  char adminPass[33];
  char tz[64];          // POSIX TZ string
  char ntp[48];

  // ---- pomodoro ----
  uint8_t pomoWork;     // minutes
  uint8_t pomoShort;
  uint8_t pomoLong;
  uint8_t pomoCycles;   // work sessions before a long break
  bool    pomoAutoStart;
  bool    pomoSound;

  // ---- air ----
  uint16_t co2Warn;
  uint16_t co2Bad;
  uint16_t vocWarn;
  uint16_t vocBad;
  float    tempOffset;  // degC added to SCD41 reading
  bool     useFahrenheit;
  uint16_t altitude;    // metres, SCD41 pressure compensation
  bool     scdAsc;      // SCD41 automatic self calibration
  bool     co2Alarm;

  // ---- display ----
  uint8_t  brightness;    // 10..100 %
  uint16_t screenTimeout; // seconds, 0 = never
  bool     invertColors;
  bool     flipScreen;
  uint8_t  accent;        // palette index
  uint8_t  startScreen;
  bool     clock24h;

  // ---- touch ----
  uint16_t touchThreshold; // XPT2046 pressure threshold (lower = more sensitive)
  uint16_t touchDebounce;  // ms
  uint16_t longPressMs;
  bool     touchBeep;
};

extern Settings cfg;

// Bambu Lab printer (local MQTT, read-only). Kept in its own NVS record so
// adding it doesn't change sizeof(Settings) and reset existing configs.
struct BambuCfg {
  bool enabled;
  char ip[16];
  char serial[24];
  char code[16];        // LAN access code (secret)
};

extern BambuCfg bcfg;

enum FieldType : uint8_t { F_STR, F_U8, F_U16, F_BOOL, F_FLOAT };

struct SettingField {
  const char* key;
  FieldType   type;
  void*       ptr;
  uint16_t    size;     // buffer size for strings
  float       minV, maxV;
  bool        secret;   // never sent back to the browser
  bool        reboot;   // change requires restart
};

extern const SettingField SETTING_FIELDS[];
extern const size_t       SETTING_FIELD_COUNT;

void   settingsDefaults();
void   settingsLoad();
void   settingsSave();
void   settingsMarkDirty();        // save a few seconds later (debounced)
void   settingsLoop();
bool   settingsSetField(const SettingField& f, const String& value); // true if changed
String settingsToJson();
String jsonEscape(const char* s);
