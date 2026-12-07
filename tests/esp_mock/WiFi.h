#pragma once
#include <Arduino.h>
#define WL_CONNECTED 3
#define WIFI_STA 1
#define WIFI_OFF 0
struct IPAddress {
  uint8_t a,b,c,d;
  IPAddress(uint8_t x=192,uint8_t y=168,uint8_t z=1,uint8_t w=10):a(x),b(y),c(z),d(w){}
  bool operator!=(const IPAddress& o) const { return a!=o.a||b!=o.b||c!=o.c||d!=o.d; }
  String toString() const { return String("192.168.1.10"); }
};
inline int g_wifi_status = WL_CONNECTED;
struct MockWiFi {
  int status() { return g_wifi_status; }
  int RSSI() { return -65; }
  IPAddress localIP() { return IPAddress(); }
  void mode(int) {}
  void setAutoReconnect(bool) {}
  void begin(const char*, const char*) {}
  void reconnect() {}
  void disconnect(bool) {}
};
inline MockWiFi WiFi;
