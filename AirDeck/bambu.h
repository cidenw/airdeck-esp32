#pragma once
#include <Arduino.h>

// Read-only Bambu Lab printer status over local MQTT (TLS :8883, user "bblp",
// password = LAN access code). Never sends print/control commands.

enum PrinterLink : uint8_t { PL_OFF, PL_CONNECTING, PL_ONLINE, PL_ERROR };

enum PrinterJob : uint8_t {
  PJ_UNKNOWN, PJ_IDLE, PJ_PREPARE, PJ_RUNNING, PJ_PAUSE, PJ_FINISH, PJ_FAILED
};

struct AmsTray {
  bool     present;
  char     type[8];      // "PLA", "PETG" ...
  uint32_t rgb;          // 0xRRGGBB
  int8_t   remain;       // %, -1 = unknown
};

struct PrinterState {
  PrinterLink link;
  char        linkMsg[40];   // human-readable reason when not online
  bool        valid;         // received at least one full status
  PrinterJob  job;
  char        jobName[48];
  uint8_t     percent;
  uint16_t    remainingMin;
  uint16_t    layer, totalLayers;
  float       nozzle, nozzleTarget, bed, bedTarget;
  uint8_t     speedLvl;      // 1 silent, 2 standard, 3 sport, 4 ludicrous
  int16_t     wifiDbm;
  AmsTray     tray[4];
  int8_t      trayNow;       // active slot 0-3, -1 none
  uint32_t    printError;
  uint32_t    lastMsgAt;
  uint32_t    version;       // bumps on every change, for UI refresh
};

extern PrinterState printer;

void        bambuInit();
void        bambuLoop();
void        bambuReconfigure();   // settings changed: reconnect
bool        bambuActive();        // enabled + configured
const char* bambuJobName(PrinterJob j);
const char* bambuSpeedName(uint8_t lvl);
bool        bambuTakeEvent(PrinterJob& ended);   // RUNNING -> FINISH / FAILED, once
