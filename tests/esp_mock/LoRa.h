#pragma once
#include <Arduino.h>
inline std::string g_lora_rx;
inline size_t g_lora_pos = 0;
inline bool g_lora_begin_ok = true;
struct MockLoRa {
  void setPins(int,int,int){}
  void setSPIFrequency(uint32_t){}
  bool begin(long){
    if (!g_lora_begin_ok) return false;
    g_regs[0x42]=0x12; g_regs[0x01]=0x86; g_regs[0x06]=0x6C; g_regs[0x07]=0x40; g_regs[0x08]=0x00;
    g_regs[0x1D]=0x72; g_regs[0x1E]=0xC0; g_regs[0x26]=0x0C; g_regs[0x39]=0x12; g_regs[0x12]=0x00; g_regs[0x1B]=64;
    return true;
  }
  void setSpreadingFactor(int){}
  void setSignalBandwidth(long){}
  void setCodingRate4(int){}
  void setSyncWord(int){}
  void disableCrc(){}
  int parsePacket(){
    if (g_lora_rx.empty()) return 0;
    g_lora_pos = 0;
    return (int)g_lora_rx.size();
  }
  int available(){ return (int)(g_lora_rx.size() - g_lora_pos); }
  int read(){
    if (g_lora_pos >= g_lora_rx.size()) return -1;
    int c = (unsigned char)g_lora_rx[g_lora_pos++];
    if (g_lora_pos >= g_lora_rx.size()) g_lora_rx.clear();
    return c;
  }
  int packetRssi(){ return -95; }
  float packetSnr(){ return 7.5f; }
};
inline MockLoRa LoRa;
