#pragma once
#include <deque>
#include <vector>
#include <cstring>
struct MockQueue {
  size_t cap, itemSize;
  std::deque<std::vector<uint8_t>> q;
};
typedef MockQueue* QueueHandle_t;
inline QueueHandle_t xQueueCreate(size_t len, size_t itemSize){ return new MockQueue{len, itemSize, {}}; }
inline int xQueueSend(QueueHandle_t h, const void* item, uint32_t){
  if (!h || h->q.size() >= h->cap) return 0;
  std::vector<uint8_t> b(h->itemSize);
  memcpy(b.data(), item, h->itemSize);
  h->q.push_back(std::move(b));
  return 1;
}
inline int xQueueReceive(QueueHandle_t h, void* item, uint32_t){
  if (!h || h->q.empty()) return 0;
  if (item) memcpy(item, h->q.front().data(), h->itemSize);
  h->q.pop_front();
  return 1;
}
inline size_t uxQueueSpacesAvailable(QueueHandle_t h){ return h ? h->cap - h->q.size() : 0; }
