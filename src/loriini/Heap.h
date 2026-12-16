#pragma once

#include <Arduino.h>
#include "loriini/Configuration.h"

#ifdef LORIINI_WIFI
  #include <ArduinoJson.h>
#endif

// The ESP8266's second heap. Its main heap has about 10KB free once WiFi and MQTT run, shared with the
// TCP connections; built with -D PIO_FRAMEWORK_ARDUINO_MMU_CACHE16_IRAM48_SECHEAP_SHARED the core gives
// 16KB of the flash cache to the program instead, and what the code leaves of it is a heap of its own.
// While a heap_iram_t is in scope, allocations come from there. Only for plain data (text, JSON,
// buffers): it's slow to access other than 32 bits at a time, and unusable from interrupts. Keep the scope to
// the allocation: no WiFi or TCP calls in it. Without the build flag, or on the ESP32, it does nothing.
#ifdef ESP8266
  #include <umm_malloc/umm_heap_select.h>
  typedef HeapSelectIram heap_iram_t;
#else
  struct heap_iram_t { heap_iram_t() {} ~heap_iram_t() {} };
#endif

// malloc() / realloc() preferring the second heap, the main one when it's full. realloc() stays in
// the heap the block is in. free() works for both.
inline void* HEAP_alloc(size_t size) {
  {
    heap_iram_t iram;
    if (void *p = malloc(size)) return p;
  }
  #ifdef ESP8266
  return malloc(size);
  #else
  return nullptr;
  #endif
}

#ifdef LORIINI_WIFI
// For a JsonDocument built in the second heap: JsonDocument json(HEAP_jsonAllocator());
ArduinoJson::Allocator* HEAP_jsonAllocator();
#endif
