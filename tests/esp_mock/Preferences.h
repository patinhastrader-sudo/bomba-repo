#pragma once
#include <Arduino.h>
#include <map>
#include <set>
inline std::map<std::string, std::map<std::string, uint32_t>> g_nvs_u32;
inline std::map<std::string, std::map<std::string, uint8_t>> g_nvs_u8;
inline std::map<std::string, std::map<std::string, long>> g_nvs_long;
inline std::map<std::string, std::map<std::string, std::string>> g_nvs_str;
inline bool g_nvs_fail_prot = false;
inline std::set<std::string> g_nvs_fail_keys;

class Preferences {
  std::string ns;
  bool open = false;
public:
  bool begin(const char* name, bool){
    ns = name;
    if (ns == "bombaProt" && g_nvs_fail_prot) { open = false; return false; }
    open = true; return true;
  }
  void end(){ open = false; }
  bool isKey(const char* k){
    return g_nvs_u32[ns].count(k) || g_nvs_u8[ns].count(k) || g_nvs_long[ns].count(k) || g_nvs_str[ns].count(k);
  }
  uint32_t getUInt(const char* k, uint32_t d=0){ return g_nvs_u32[ns].count(k) ? g_nvs_u32[ns][k] : d; }
  size_t putUInt(const char* k, uint32_t v){
    if(!open || (ns=="bombaProt" && (g_nvs_fail_prot || g_nvs_fail_keys.count(k)))) return 0;
    g_nvs_u32[ns][k]=v; return sizeof(uint32_t);
  }
  uint8_t getUChar(const char* k, uint8_t d=0){ return g_nvs_u8[ns].count(k) ? g_nvs_u8[ns][k] : d; }
  size_t putUChar(const char* k, uint8_t v){
    if(!open || (ns=="bombaProt" && (g_nvs_fail_prot || g_nvs_fail_keys.count(k)))) return 0;
    g_nvs_u8[ns][k]=v; return sizeof(uint8_t);
  }
  long getLong(const char* k, long d=0){ return g_nvs_long[ns].count(k) ? g_nvs_long[ns][k] : d; }
  size_t putLong(const char* k, long v){ if(!open) return 0; g_nvs_long[ns][k]=v; return sizeof(long); }
  String getString(const char* k, const char* d=""){ return g_nvs_str[ns].count(k) ? String(g_nvs_str[ns][k]) : String(d); }
  size_t putString(const char* k, const char* v){ if(!open) return 0; g_nvs_str[ns][k]=v; return strlen(v); }
};
