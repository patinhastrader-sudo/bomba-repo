#pragma once
inline void vTaskDelay(uint32_t){}
inline int xTaskCreatePinnedToCore(void(*)(void*), const char*, uint32_t, void*, int, void*, int){ return 1; }
