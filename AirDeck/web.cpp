#include "web.h"
#include "web_pages.h"
#include "config.h"
#include "settings.h"
#include "sensors.h"
#include "pomodoro.h"
#include "net.h"
#include "ui.h"
#include "bambu.h"
#include <WebServer.h>
#include <Update.h>
#include <WiFi.h>
#include <time.h>

static WebServer server(80);
static uint32_t  restartAt = 0;

// ------------------------------------------------------------------ helpers
static bool auth() {
  if (server.authenticate(ADMIN_USER, cfg.adminPass)) return true;
  server.requestAuthentication(BASIC_AUTH, FW_NAME " admin");
  return false;
}

static void sendJson(const String& s, int code = 200) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json", s);
}

static void ok(const char* msg = "ok") {
  sendJson(String("{\"ok\":true,\"msg\":\"") + msg + "\"}");
}

static void fail(const char* msg, int code = 400) {
  sendJson(String("{\"ok\":false,\"msg\":\"") + msg + "\"}", code);
}

// ------------------------------------------------------------------ pages
static void handleIndex() {
  if (netMode() == NET_AP && !cfg.wifiSsid[0]) {   // first-time setup
    server.sendHeader("Location", "/admin");
    server.send(302, "text/plain", "");
    return;
  }
  server.send_P(200, "text/html", INDEX_HTML);
}

static void handleAdmin() {
  if (!auth()) return;
  server.send_P(200, "text/html", ADMIN_HTML);
}

static void handleNotFound() {
  if (netMode() == NET_AP) {     // captive portal
    server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/admin");
    server.send(302, "text/plain", "");
    return;
  }
  server.send(404, "text/plain", "Not found");
}

// ------------------------------------------------------------------ api
static String printerJson() {
  char b[600];
  String trays = "[";
  for (int i = 0; i < 4; i++) {
    const AmsTray& t = printer.tray[i];
    if (i) trays += ',';
    if (!t.present) { trays += "null"; continue; }
    char tb[64];
    snprintf(tb, sizeof(tb), "{\"type\":\"%s\",\"color\":\"%06lX\",\"remain\":%d}",
             jsonEscape(t.type).c_str(), (unsigned long)t.rgb, t.remain);
    trays += tb;
  }
  trays += ']';
  snprintf(b, sizeof(b),
    "{\"active\":%s,\"online\":%s,\"msg\":\"%s\",\"valid\":%s,\"job\":%d,\"state\":\"%s\","
    "\"name\":\"%s\",\"pct\":%u,\"remain\":%u,\"layer\":%u,\"layers\":%u,"
    "\"nozzle\":%.1f,\"nozzleT\":%.0f,\"bed\":%.1f,\"bedT\":%.0f,\"speed\":\"%s\","
    "\"trayNow\":%d,\"error\":%lu,\"trays\":",
    bambuActive() ? "true" : "false", printer.link == PL_ONLINE ? "true" : "false",
    jsonEscape(printer.linkMsg).c_str(), printer.valid ? "true" : "false", printer.job,
    bambuJobName(printer.job), jsonEscape(printer.jobName).c_str(), printer.percent,
    printer.remainingMin, printer.layer, printer.totalLayers, printer.nozzle, printer.nozzleTarget,
    printer.bed, printer.bedTarget, bambuSpeedName(printer.speedLvl), printer.trayNow,
    (unsigned long)printer.printError);
  return String(b) + trays + "}";
}

static void handleState() {
  char buf[1024];
  char timeStr[24] = "";
  if (timeValid()) {
    time_t t = time(nullptr); struct tm tm; localtime_r(&t, &tm);
    strftime(timeStr, sizeof(timeStr), "%Y-%m-%d %H:%M:%S", &tm);
  }
  snprintf(buf, sizeof(buf),
    "{\"air\":{\"ok\":%s,\"valid\":%s,\"co2\":%u,\"temp\":%.2f,\"hum\":%.1f,"
    "\"voc\":%d,\"vocReady\":%s,\"mqRaw\":%d,\"mqBase\":%d,\"co2Level\":%d,\"vocLevel\":%d,\"age\":%lu},"
    "\"pomo\":{\"phase\":%d,\"running\":%s,\"remaining\":%lu,\"duration\":%lu,\"cycle\":%u,\"cycles\":%u,"
    "\"done\":%u,\"focusMin\":%lu,\"ver\":%lu},"
    "\"sys\":{\"name\":\"%s\",\"ver\":\"%s\",\"uptime\":%lu,\"heap\":%u,\"rssi\":%d,\"ip\":\"%s\",\"mode\":%d,\"time\":\"%s\"},"
    "\"cfg\":{\"co2Warn\":%u,\"co2Bad\":%u,\"vocWarn\":%u,\"vocBad\":%u,\"fahrenheit\":%s,\"accent\":%u}}",
    air.scdOk ? "true" : "false", air.scdValid ? "true" : "false", air.co2, air.tempC, air.hum,
    air.voc, air.vocReady ? "true" : "false", air.mqRaw, air.mqBaseline, co2Level(), vocLevel(),
    (unsigned long)((millis() - air.scdAt) / 1000),
    pomo.phase, pomo.running ? "true" : "false", (unsigned long)pomo.remainingMs,
    (unsigned long)pomoDurationMs(pomo.phase), pomo.cycle, cfg.pomoCycles, pomo.completedToday,
    (unsigned long)(pomo.focusMsToday / 60000), (unsigned long)pomo.version,
    jsonEscape(cfg.hostname).c_str(), FW_VERSION, (unsigned long)(millis() / 1000), ESP.getFreeHeap(),
    netRssi(), netIp().c_str(), netMode(), timeStr,
    cfg.co2Warn, cfg.co2Bad, cfg.vocWarn, cfg.vocBad, cfg.useFahrenheit ? "true" : "false", cfg.accent);
  // append printer block
  String j(buf);
  j.remove(j.length() - 1);                 // drop final '}'
  j += ",\"printer\":";
  j += printerJson();
  j += '}';
  sendJson(j);
}

static void handleHistory() {
  // Streams 4 arrays without building a giant String.
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", "");
  char b[16];
  String chunk;
  chunk.reserve(1200);
  auto flush = [&]() { if (chunk.length()) { server.sendContent(chunk); chunk = ""; } };

  snprintf(b, sizeof(b), "%lu", (unsigned long)(HISTORY_INTERVAL_MS / 1000));
  chunk = String("{\"interval\":") + b;
  const char* names[4] = { "co2", "temp", "hum", "voc" };
  for (int k = 0; k < 4; k++) {
    chunk += ",\""; chunk += names[k]; chunk += "\":[";
    for (int i = 0; i < hist.count; i++) {
      int idx = histIndex(i);
      if (i) chunk += ',';
      switch (k) {
        case 0: chunk += hist.co2[idx]; break;
        case 1: snprintf(b, sizeof(b), "%.1f", hist.temp10[idx] / 10.0f); chunk += b; break;
        case 2: chunk += hist.hum[idx]; break;
        case 3: chunk += hist.voc[idx]; break;
      }
      if (chunk.length() > 1000) flush();
    }
    chunk += ']';
  }
  chunk += '}';
  flush();
  server.sendContent("");
}

static void handlePomo() {
  String a = server.arg("action");
  if      (a == "toggle")   pomoToggle();
  else if (a == "start")    pomoStart();
  else if (a == "pause")    pomoPause();
  else if (a == "reset")    pomoReset();
  else if (a == "resetall") pomoResetAll();
  else if (a == "skip")     pomoSkip();
  else if (a == "phase")    pomoSetPhase((PomoPhase)constrain(server.arg("p").toInt(), 0, 2));
  else return fail("unknown action");
  uiWake();
  ok();
}

static void handleGetSettings() {
  if (!auth()) return;
  sendJson(settingsToJson());
}

static void handlePostSettings() {
  if (!auth()) return;
  bool changed = false, reboot = false, timeChg = false, dispChg = false, pomoChg = false, scdChg = false,
       bambuChg = false;

  for (size_t i = 0; i < SETTING_FIELD_COUNT; i++) {
    const SettingField& f = SETTING_FIELDS[i];
    if (!server.hasArg(f.key)) continue;
    if (!settingsSetField(f, server.arg(f.key))) continue;
    changed = true;
    String k = f.key;
    if (f.reboot) reboot = true;
    if (k == "tz" || k == "ntp") timeChg = true;
    if (k == "brightness" || k == "invertColors" || k == "flipScreen") dispChg = true;
    if (k.startsWith("pomo")) pomoChg = true;
    if (k == "altitude" || k == "scdAsc") scdChg = true;
    if (k.startsWith("bambu")) bambuChg = true;
  }
  if (cfg.co2Bad <= cfg.co2Warn) cfg.co2Bad = cfg.co2Warn + 100;
  if (cfg.vocBad <= cfg.vocWarn) cfg.vocBad = min(300, cfg.vocWarn + 10);

  if (changed) {
    settingsSave();
    if (timeChg) netApplyTime();
    if (dispChg) uiRequestDisplayApply();
    if (pomoChg) pomoSettingsChanged();
    if (scdChg)  sensorsApplyConfig();
    if (bambuChg) bambuReconfigure();
    uiRequestRedraw();
  }
  if (reboot) restartAt = millis() + 1500;
  sendJson(String("{\"ok\":true,\"changed\":") + (changed ? "true" : "false") +
           ",\"reboot\":" + (reboot ? "true" : "false") + "}");
}

static void handleAction() {
  if (!auth()) return;
  String a = server.arg("a");
  if (a == "restart") {
    restartAt = millis() + 800;
    ok("restarting");
  } else if (a == "voc") {
    sensorsResetVocBaseline();
    ok("VOC baseline will be re-learned (keep the room ventilated for 10 s)");
  } else if (a == "frc") {
    uint16_t ppm = constrain(server.arg("ppm").toInt(), 400, 2000);
    int16_t corr = 0;
    if (sensorsForceCo2Cal(ppm, corr)) {
      char m[64]; snprintf(m, sizeof(m), "CO2 calibrated, correction %d ppm", corr);
      ok(m);
    } else fail("calibration failed (sensor must run 3+ min first)");
  } else if (a == "touchcal") {
    uiRequestCalibration();
    ok("calibration started on the device screen");
  } else if (a == "pomoreset") {
    pomoResetAll();
    ok("focus cycles reset");
  } else if (a == "factory") {
    settingsDefaults();
    settingsSave();
    restartAt = millis() + 800;
    ok("factory defaults restored, restarting");
  } else {
    fail("unknown action");
  }
}

// ------------------------------------------------------------------ OTA
static void handleUpdateDone() {
  if (!auth()) return;
  bool good = !Update.hasError();
  sendJson(good ? "{\"ok\":true,\"msg\":\"update done, restarting\"}"
                : "{\"ok\":false,\"msg\":\"update failed\"}");
  if (good) restartAt = millis() + 1000;
}

static void handleUpdateUpload() {
  if (!server.authenticate(ADMIN_USER, cfg.adminPass)) return;
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    Serial.printf("[ota] %s\n", up.filename.c_str());
    uiToast("Updating firmware...", C_WARN, 60000);
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) Update.printError(Serial);
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (Update.write(up.buf, up.currentSize) != up.currentSize) Update.printError(Serial);
  } else if (up.status == UPLOAD_FILE_END) {
    if (Update.end(true)) Serial.printf("[ota] ok, %u bytes\n", up.totalSize);
    else Update.printError(Serial);
  }
}

// ------------------------------------------------------------------ public
void webInit() {
  server.on("/", HTTP_GET, handleIndex);
  server.on("/admin", HTTP_GET, handleAdmin);
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/api/history", HTTP_GET, handleHistory);
  server.on("/api/pomo", HTTP_POST, handlePomo);
  server.on("/api/settings", HTTP_GET, handleGetSettings);
  server.on("/api/settings", HTTP_POST, handlePostSettings);
  server.on("/api/action", HTTP_POST, handleAction);
  server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  server.onNotFound(handleNotFound);
  server.begin();
  Serial.println("[web] server started on port 80");
}

void webLoop() {
  server.handleClient();
  if (restartAt && (int32_t)(millis() - restartAt) > 0) {
    settingsSave();
    ESP.restart();
  }
}
