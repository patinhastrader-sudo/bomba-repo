#pragma once
#include <Arduino.h>
#include <WiFiClientSecure.h>
#define HTTP_CODE_OK 200
#define HTTPC_STRICT_FOLLOW_REDIRECTS 1
class HTTPClient {
public:
  void setConnectTimeout(int){}
  void setTimeout(int){}
  void setFollowRedirects(int){}
  bool begin(WiFiClientSecure&, const String&){ return true; }
  void addHeader(const char*, const char*){}
  int POST(const String&){ return 200; }
  int GET(){ return 200; }
  int getSize(){ return 0; }
  String getString(){ return ""; }
  int writeToStream(Stream*){ return 0; }
  Stream* getStreamPtr(){ return nullptr; }
  void end(){}
};
