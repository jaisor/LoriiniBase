#pragma once

#include <Arduino.h>
#include "loriini/Configuration.h"

#ifdef LORIINI_WIFI

// printf templates - a literal percent sign is written %%, and the arguments are listed above each
// template in HTMLAssets.cpp. They're in flash (PROGMEM): on the ESP8266 they would otherwise take RAM,
// so print them with CWebPage::printTemplate() and measure them with strlen_P. Scripts and other text
// without arguments are kept apart from the templates, for CWebPage::printStatic(): sent from flash, they
// take no RAM at all.
extern const char htmlTop[];
extern const char htmlTopScript[];    // Plain text
extern const char htmlHeader[];
extern const char htmlBottom[];
extern const char htmlBottomLogo[];   // Plain text
extern const char htmlMain[];
extern const char htmlMainFooter[];   // Plain text, not a template
extern const char htmlWifi[];
extern const char htmlWifiScript[];   // Plain text
extern const char htmlDeviceTop[];
extern const char htmlSettingsForm[];
extern const char htmlSettingsFormEnd[];   // Plain text, not a template
extern const char htmlDeviceBottom[];
extern const char htmlDeviceScript[]; // Plain text
#ifdef LORIINI_MQTT
extern const char htmlMqttTop[];
extern const char htmlMqttBottom[];
#endif

extern const uint8_t* const cssPico;  // CSSAssets.cpp, gzipped (WEB_sendStaticGz)
extern const size_t cssPicoSize;
extern const uint8_t* const svgLogo;  // The same, the Loriini logo
extern const size_t svgLogoSize;

#endif
