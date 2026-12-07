#pragma once
#include <functional>
typedef int ota_error_t;
struct MockArduinoOTA {
  void setHostname(const char*){}
  void onStart(std::function<void()>){}
  void onError(std::function<void(ota_error_t)>){}
  void begin(){}
  void handle(){}
};
inline MockArduinoOTA ArduinoOTA;
