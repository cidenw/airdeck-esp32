#pragma once
#include <Arduino.h>

enum NetMode : uint8_t { NET_OFF, NET_CONNECTING, NET_STA, NET_AP };

void    netInit();
void    netLoop();
NetMode netMode();
String  netIp();
String  netSsid();          // connected SSID or hotspot name
int     netRssi();
bool    timeValid();
void    netApplyTime();      // re-apply TZ/NTP after settings change
String  apName();
