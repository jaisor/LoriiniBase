#pragma once

#include <Arduino.h>
#include "loriini/Configuration.h"

#ifdef LORIINI_WIFI

// printf templates - a literal percent sign is written %%, and the arguments are listed above each
// template in HTMLAssets.cpp. They're in flash (PROGMEM): on the ESP8266 they would otherwise take RAM,
// so print them with printf_P and measure them with strlen_P.
extern const char htmlTop[];
extern const char htmlBottom[];
extern const char htmlMain[];
extern const char htmlMainFooter[];   // Plain text, not a template
extern const char htmlWifi[];
extern const char htmlDeviceTop[];
extern const char htmlDeviceForm[];   // Plain text, not a template
extern const char htmlDeviceBottom[];
#ifdef LORIINI_MQTT
extern const char htmlMqttTop[];
extern const char htmlMqttBottom[];
#endif

extern const char cssPico[];  // CSSAssets.cpp, served as is

#endif
