#include "settings.h"
#include <Preferences.h>

Settings cfg;
BambuCfg bcfg;

static const uint32_t CFG_MAGIC = 0xA1D3C000u | (uint32_t)sizeof(Settings);
static const uint32_t BAMBU_MAGIC = 0xBB1D0000u | (uint32_t)sizeof(BambuCfg);
static bool     dirty = false;
static uint32_t dirtyAt = 0;

#define FSTR(k, n, sec, rb)        { k, F_STR,   (void*)cfg.n,  sizeof(cfg.n), 0, 0, sec, rb }
#define FU8(k, n, lo, hi)          { k, F_U8,    (void*)&cfg.n, 1, lo, hi, false, false }
#define FU16(k, n, lo, hi)         { k, F_U16,   (void*)&cfg.n, 2, lo, hi, false, false }
#define FBOOL(k, n)                { k, F_BOOL,  (void*)&cfg.n, 1, 0, 1, false, false }
#define FFLT(k, n, lo, hi)         { k, F_FLOAT, (void*)&cfg.n, 4, lo, hi, false, false }

const SettingField SETTING_FIELDS[] = {
  FSTR("wifiSsid",  wifiSsid,  false, true),
  FSTR("wifiPass",  wifiPass,  true,  true),
  FSTR("hostname",  hostname,  false, true),
  FSTR("adminPass", adminPass, true,  false),
  FSTR("tz",        tz,        false, false),
  FSTR("ntp",       ntp,       false, false),

  FU8 ("pomoWork",   pomoWork,   1, 120),
  FU8 ("pomoShort",  pomoShort,  1, 60),
  FU8 ("pomoLong",   pomoLong,   1, 90),
  FU8 ("pomoCycles", pomoCycles, 1, 12),
  FBOOL("pomoAutoStart", pomoAutoStart),
  FBOOL("pomoSound",     pomoSound),

  FU16("co2Warn", co2Warn, 400, 5000),
  FU16("co2Bad",  co2Bad,  400, 10000),
  FU16("vocWarn", vocWarn, 1, 300),
  FU16("vocBad",  vocBad,  1, 300),
  FFLT("tempOffset", tempOffset, -10, 10),
  FBOOL("useFahrenheit", useFahrenheit),
  FU16("altitude", altitude, 0, 3000),
  FBOOL("scdAsc",   scdAsc),
  FBOOL("co2Alarm", co2Alarm),

  FU8 ("brightness",    brightness,    10, 100),
  FU16("screenTimeout", screenTimeout, 0, 3600),
  FBOOL("invertColors", invertColors),
  FBOOL("flipScreen",   flipScreen),
  FU8 ("accent",        accent,        0, 5),
  FU8 ("startScreen",   startScreen,   0, 3),
  FBOOL("clock24h",     clock24h),

  FU16("touchThreshold", touchThreshold, 100, 2000),
  FU16("touchDebounce",  touchDebounce,  10, 300),
  FU16("longPressMs",    longPressMs,    250, 3000),
  FBOOL("touchBeep",     touchBeep),

  { "bambuOn",     F_BOOL, (void*)&bcfg.enabled, 1, 0, 1, false, false },
  { "bambuIp",     F_STR,  (void*)bcfg.ip,     sizeof(bcfg.ip),     0, 0, false, false },
  { "bambuSerial", F_STR,  (void*)bcfg.serial, sizeof(bcfg.serial), 0, 0, false, false },
  { "bambuCode",   F_STR,  (void*)bcfg.code,   sizeof(bcfg.code),   0, 0, true,  false },
};
const size_t SETTING_FIELD_COUNT = sizeof(SETTING_FIELDS) / sizeof(SETTING_FIELDS[0]);

void settingsDefaults() {
  memset(&cfg, 0, sizeof(cfg));
  strlcpy(cfg.hostname,  "airdeck", sizeof(cfg.hostname));
  strlcpy(cfg.adminPass, "airdeck", sizeof(cfg.adminPass));
  strlcpy(cfg.tz,        "UTC0",    sizeof(cfg.tz));
  strlcpy(cfg.ntp,       "pool.ntp.org", sizeof(cfg.ntp));

  cfg.pomoWork = 25;  cfg.pomoShort = 5;  cfg.pomoLong = 15;  cfg.pomoCycles = 4;
  cfg.pomoAutoStart = false;
  cfg.pomoSound = true;

  cfg.co2Warn = 1000; cfg.co2Bad = 1500;
  cfg.vocWarn = 50;   cfg.vocBad = 150;
  cfg.tempOffset = 0;
  cfg.useFahrenheit = false;
  cfg.altitude = 0;
  cfg.scdAsc = true;
  cfg.co2Alarm = true;

  cfg.brightness = 100;
  cfg.screenTimeout = 0;
  cfg.invertColors = false;   // panel inverts by default; INVOFF gives true colours
  cfg.flipScreen = false;     // rotation 2 like the original sketch
  cfg.accent = 0;
  cfg.startScreen = 0;
  cfg.clock24h = true;

  cfg.touchThreshold = 600;   // TFT_eSPI default
  cfg.touchDebounce = 40;
  cfg.longPressMs = 700;
  cfg.touchBeep = true;

  memset(&bcfg, 0, sizeof(bcfg));
}

void settingsLoad() {
  settingsDefaults();
  Preferences p;
  if (!p.begin("airdeck", true)) return;
  if (p.getUInt("magic", 0) == CFG_MAGIC && p.getBytesLength("cfg") == sizeof(Settings)) {
    p.getBytes("cfg", &cfg, sizeof(Settings));
  }
  if (p.getUInt("bmagic", 0) == BAMBU_MAGIC && p.getBytesLength("bambu") == sizeof(BambuCfg)) {
    p.getBytes("bambu", &bcfg, sizeof(BambuCfg));
  }
  p.end();
  bcfg.ip[sizeof(bcfg.ip) - 1] = 0;
  bcfg.serial[sizeof(bcfg.serial) - 1] = 0;
  bcfg.code[sizeof(bcfg.code) - 1] = 0;
  // make sure strings are terminated even if NVS was garbage
  cfg.wifiSsid[sizeof(cfg.wifiSsid) - 1] = 0;
  cfg.wifiPass[sizeof(cfg.wifiPass) - 1] = 0;
  cfg.hostname[sizeof(cfg.hostname) - 1] = 0;
  cfg.adminPass[sizeof(cfg.adminPass) - 1] = 0;
  cfg.tz[sizeof(cfg.tz) - 1] = 0;
  cfg.ntp[sizeof(cfg.ntp) - 1] = 0;
  if (!cfg.hostname[0]) strlcpy(cfg.hostname, "airdeck", sizeof(cfg.hostname));
}

void settingsSave() {
  Preferences p;
  if (!p.begin("airdeck", false)) return;
  p.putBytes("cfg", &cfg, sizeof(Settings));
  p.putUInt("magic", CFG_MAGIC);
  p.putBytes("bambu", &bcfg, sizeof(BambuCfg));
  p.putUInt("bmagic", BAMBU_MAGIC);
  p.end();
  dirty = false;
  Serial.println("[cfg] saved");
}

void settingsMarkDirty() {
  dirty = true;
  dirtyAt = millis();
}

void settingsLoop() {
  if (dirty && millis() - dirtyAt > 3000) settingsSave();
}

bool settingsSetField(const SettingField& f, const String& v) {
  switch (f.type) {
    case F_STR: {
      char* s = (char*)f.ptr;
      if (f.secret && v.length() == 0) return false;   // empty = keep current
      if (strcmp(s, v.c_str()) == 0) return false;
      strlcpy(s, v.c_str(), f.size);
      return true;
    }
    case F_BOOL: {
      bool nv = (v == "1" || v == "true" || v == "on");
      bool* b = (bool*)f.ptr;
      if (*b == nv) return false;
      *b = nv;
      return true;
    }
    case F_U8: {
      long n = constrain(v.toInt(), (long)f.minV, (long)f.maxV);
      uint8_t* p = (uint8_t*)f.ptr;
      if (*p == n) return false;
      *p = (uint8_t)n;
      return true;
    }
    case F_U16: {
      long n = constrain(v.toInt(), (long)f.minV, (long)f.maxV);
      uint16_t* p = (uint16_t*)f.ptr;
      if (*p == n) return false;
      *p = (uint16_t)n;
      return true;
    }
    case F_FLOAT: {
      float n = constrain(v.toFloat(), f.minV, f.maxV);
      float* p = (float*)f.ptr;
      if (fabsf(*p - n) < 0.001f) return false;
      *p = n;
      return true;
    }
  }
  return false;
}

String jsonEscape(const char* s) {
  String o;
  for (; *s; s++) {
    char c = *s;
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((uint8_t)c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); o += b; }
    else o += c;
  }
  return o;
}

String settingsToJson() {
  String j = "{";
  for (size_t i = 0; i < SETTING_FIELD_COUNT; i++) {
    const SettingField& f = SETTING_FIELDS[i];
    if (i) j += ',';
    j += '"'; j += f.key; j += "\":";
    switch (f.type) {
      case F_STR:
        j += '"';
        if (!f.secret) j += jsonEscape((const char*)f.ptr);
        j += '"';
        break;
      case F_BOOL:  j += *(bool*)f.ptr ? "true" : "false"; break;
      case F_U8:    j += *(uint8_t*)f.ptr; break;
      case F_U16:   j += *(uint16_t*)f.ptr; break;
      case F_FLOAT: j += String(*(float*)f.ptr, 1); break;
    }
  }
  j += '}';
  return j;
}
