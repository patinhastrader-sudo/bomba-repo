#pragma once
#include <Arduino.h>
struct SPISettings { SPISettings(uint32_t, int, int){} };
inline uint8_t g_regs[128] = {};
inline uint8_t g_last_reg = 0;
inline bool g_spi_next_read = false;
struct MockSPI {
  void begin(uint8_t,uint8_t,uint8_t,uint8_t){}
  void end(){}
  void beginTransaction(const SPISettings&){ g_spi_next_read = false; }
  uint8_t transfer(uint8_t v){
    if (!g_spi_next_read) { g_last_reg = v & 0x7F; g_spi_next_read = true; return 0; }
    g_spi_next_read = false;
    return g_regs[g_last_reg];
  }
  void endTransaction(){}
};
inline MockSPI SPI;
