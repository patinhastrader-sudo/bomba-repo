#pragma once
#include <cstddef>
#include <cstdint>
#define U_FLASH 0
struct MockUpdate {
  bool begin(size_t, int){ return true; }
  size_t write(uint8_t*, size_t n){ return n; }
  bool end(){ return true; }
  bool isFinished(){ return true; }
  void abort(){}
  int getError(){ return 0; }
};
inline MockUpdate Update;
