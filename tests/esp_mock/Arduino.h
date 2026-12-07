#pragma once
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <queue>
#include <algorithm>
#include <ctime>

#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define INPUT 0
#define MSBFIRST 1
#define SPI_MODE0 0
#define ESP_ARDUINO_VERSION_MAJOR 3

inline uint32_t g_millis = 100000;
inline int64_t g_esp_timer_us = 100000000LL;
inline time_t g_utc = 1765000000LL;
inline std::map<uint8_t, int> g_gpio;
inline std::vector<std::pair<uint8_t, int>> g_gpio_log;

inline uint32_t millis() { return g_millis; }
inline void delay(uint32_t ms) { g_millis += ms; g_esp_timer_us += (int64_t)ms * 1000LL; }
inline int64_t esp_timer_get_time() { return g_esp_timer_us; }
inline void pinMode(uint8_t, uint8_t) {}
inline void digitalWrite(uint8_t pin, uint8_t val) {
  g_gpio[pin] = val;
  g_gpio_log.push_back({pin, val});
}

#define time mock_time
inline time_t mock_time(time_t *t) { if (t) *t = g_utc; return g_utc; }
inline void configTime(long, int, const char*, const char* = nullptr) {}

class String {
public:
  std::string s;
  String() {}
  String(const char* p) : s(p ? p : "") {}
  String(const std::string& v) : s(v) {}
  String(char c) : s(1, c) {}
  String(int v) : s(std::to_string(v)) {}
  String(unsigned int v) : s(std::to_string(v)) {}
  String(long v) : s(std::to_string(v)) {}
  String(unsigned long v) : s(std::to_string(v)) {}
  String(float v, int dec = 2) { char b[32]; snprintf(b, sizeof(b), "%.*f", dec, (double)v); s = b; }
  size_t length() const { return s.size(); }
  bool isEmpty() const { return s.empty(); }
  const char* c_str() const { return s.c_str(); }
  char operator[](size_t i) const { return s[i]; }
  void reserve(size_t n) { s.reserve(n); }
  void trim() {
    size_t a = 0; while (a < s.size() && (unsigned char)s[a] <= ' ') a++;
    size_t b = s.size(); while (b > a && (unsigned char)s[b-1] <= ' ') b--;
    s = s.substr(a, b - a);
  }
  void toLowerCase() { for (char &c : s) if (c >= 'A' && c <= 'Z') c += 32; }
  void toUpperCase() { for (char &c : s) if (c >= 'a' && c <= 'z') c -= 32; }
  bool startsWith(const char* p) const { return s.rfind(p, 0) == 0; }
  bool startsWith(const String& p) const { return s.rfind(p.s, 0) == 0; }
  int indexOf(char c, int from = 0) const {
    if (from < 0 || (size_t)from >= s.size()) return -1;
    auto p = s.find(c, (size_t)from); return p == std::string::npos ? -1 : (int)p;
  }
  int indexOf(const char* sub, int from = 0) const {
    if (from < 0 || (size_t)from > s.size()) return -1;
    auto p = s.find(sub, (size_t)from); return p == std::string::npos ? -1 : (int)p;
  }
  void remove(int idx, int count) {
    if (idx < 0 || (size_t)idx >= s.size()) return;
    s.erase((size_t)idx, (size_t)count);
  }
  String substring(int a, int b = -1) const {
    if (a < 0) a = 0;
    if ((size_t)a >= s.size()) return String("");
    if (b < 0 || (size_t)b > s.size()) return String(s.substr((size_t)a));
    if (b <= a) return String("");
    return String(s.substr((size_t)a, (size_t)(b - a)));
  }
  long toInt() const { return strtol(s.c_str(), nullptr, 10); }
  void toCharArray(char* buf, size_t bufsize) const {
    if (!buf || !bufsize) return;
    strncpy(buf, s.c_str(), bufsize - 1);
    buf[bufsize - 1] = '\0';
  }
  String& operator+=(const String& o) { s += o.s; return *this; }
  String& operator+=(const char* o) { if (o) s += o; return *this; }
  String& operator+=(char c) { s += c; return *this; }
  bool operator==(const String& o) const { return s == o.s; }
  bool operator==(const char* o) const { return s == (o ? o : ""); }
  bool operator!=(const String& o) const { return s != o.s; }
  bool operator!=(const char* o) const { return s != (o ? o : ""); }
};
inline String operator+(const String& a, const String& b) { return String(a.s + b.s); }
inline String operator+(const String& a, const char* b) { return String(a.s + (b ? b : "")); }
inline String operator+(const char* a, const String& b) { return String(std::string(a ? a : "") + b.s); }

class Stream {
public:
  virtual ~Stream() {}
  virtual size_t write(uint8_t) = 0;
  virtual size_t write(const uint8_t*, size_t) = 0;
  virtual int available() = 0;
  virtual int read() = 0;
  virtual int peek() = 0;
  virtual void flush() = 0;
  virtual size_t readBytes(char*, size_t) { return 0; }
};

struct MockSerial {
  void begin(unsigned long) {}
  void println(const String&) {}
  void println(const char*) {}
  void printf(const char*, ...) {}
};
inline MockSerial Serial;

struct MockESP {
  uint32_t getFreeHeap() { return 150000; }
  uint32_t getSketchSize() { return 1173200; }
  uint32_t getFreeSketchSpace() { return 1310720; }
  void restart() {}
};
inline MockESP ESP;
