#include "net.h"
#include "config.h"
#include "settings.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <DNSServer.h>
#include <time.h>

static NetMode   mode = NET_OFF;
static uint32_t  connectStart = 0;
static uint32_t  lastRetry = 0;
static DNSServer dns;
static bool      dnsRunning = false;
static bool      mdnsRunning = false;

// Full WiFi TX power (~20 dBm) draws current spikes that brown out this board
// on USB power together with the display and MQ-135 heater. 11 dBm is plenty
// for a room and cuts the peaks substantially.
static void lowerTxPower() { WiFi.setTxPower(WIFI_POWER_11dBm); }

String apName() {
  uint64_t mac = ESP.getEfuseMac();
  char buf[24];
  snprintf(buf, sizeof(buf), "AirDeck-%04X", (uint16_t)(mac >> 32));
  return String(buf);
}

static void startMdns() {
  if (mdnsRunning) return;
  if (MDNS.begin(cfg.hostname)) {
    MDNS.addService("http", "tcp", 80);
    mdnsRunning = true;
  }
}

static void startAp() {
  WiFi.mode(cfg.wifiSsid[0] ? WIFI_AP_STA : WIFI_AP);
  lowerTxPower();
  WiFi.softAP(apName().c_str(), AP_PASSWORD);
  lowerTxPower();
  dns.start(53, "*", WiFi.softAPIP());   // captive portal: every name -> us
  dnsRunning = true;
  mode = NET_AP;
  startMdns();
  Serial.printf("[net] hotspot %s  pass %s  ip %s\n", apName().c_str(), AP_PASSWORD,
                WiFi.softAPIP().toString().c_str());
}

static void stopAp() {
  if (dnsRunning) { dns.stop(); dnsRunning = false; }
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
}

void netApplyTime() {
  configTzTime(cfg.tz, cfg.ntp, "time.google.com");
}

void netInit() {
  WiFi.persistent(false);
  WiFi.setHostname(cfg.hostname);
  netApplyTime();

  if (!cfg.wifiSsid[0]) {
    startAp();
    return;
  }
  WiFi.mode(WIFI_STA);
  lowerTxPower();
  WiFi.setAutoReconnect(true);
  WiFi.begin(cfg.wifiSsid, cfg.wifiPass);
  mode = NET_CONNECTING;
  connectStart = millis();
  Serial.printf("[net] connecting to %s\n", cfg.wifiSsid);
}

void netLoop() {
  if (dnsRunning) dns.processNextRequest();

  bool linked = WiFi.status() == WL_CONNECTED;

  switch (mode) {
    case NET_CONNECTING:
      if (linked) {
        mode = NET_STA;
        startMdns();
        Serial.printf("[net] connected, ip %s\n", WiFi.localIP().toString().c_str());
      } else if (millis() - connectStart > WIFI_CONNECT_TIMEOUT_MS) {
        Serial.println("[net] connect timeout, starting hotspot (still retrying)");
        startAp();
        lastRetry = millis();
      }
      break;

    case NET_AP:
      // Configured network came back? drop the hotspot.
      if (linked && cfg.wifiSsid[0] && WiFi.softAPgetStationNum() == 0) {
        stopAp();
        mode = NET_STA;
        Serial.printf("[net] connected, ip %s\n", WiFi.localIP().toString().c_str());
      } else if (cfg.wifiSsid[0] && !linked && millis() - lastRetry > 60000UL &&
                 WiFi.softAPgetStationNum() == 0) {
        lastRetry = millis();
        WiFi.begin(cfg.wifiSsid, cfg.wifiPass);
      }
      break;

    case NET_STA:
      if (!linked) { mode = NET_CONNECTING; connectStart = millis(); }
      break;

    default: break;
  }
}

NetMode netMode() { return mode; }

String netIp() {
  if (mode == NET_STA) return WiFi.localIP().toString();
  if (mode == NET_AP)  return WiFi.softAPIP().toString();
  return "-";
}

String netSsid() {
  if (mode == NET_AP) return apName();
  return String(cfg.wifiSsid);
}

int netRssi() { return mode == NET_STA ? WiFi.RSSI() : 0; }

bool timeValid() { return time(nullptr) > 1700000000; }
