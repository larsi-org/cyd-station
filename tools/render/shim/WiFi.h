// WiFi.h: always connected, at a made-up LAN address for the footer.
#pragma once
#include <Arduino.h>
#define WL_CONNECTED 3
#define WIFI_STA 1
struct HostIp { String toString() const { return "192.168.1.42"; } };
struct HostWiFi {
  HostIp localIP() { return HostIp(); }
  int status() { return WL_CONNECTED; }
  void mode(int) {}
  void begin(const char *, const char *) {}
  void disconnect() {}
  void reconnect() {}
};
extern HostWiFi WiFi;
inline void configTime(long, int, const char *, const char *) {}
