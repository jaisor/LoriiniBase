#pragma once

#include <Arduino.h>
#include "loriini/Configuration.h"

#ifdef LORIINI_WIFI

// printf templates - a literal percent sign is written %%, and the arguments are listed above each
// template in HTMLAssets.cpp
extern const char htmlTop[];
extern const char htmlMenuUpdate[];
extern const char htmlBottom[];
extern const char htmlMain[];
extern const char htmlMainFooter[];   // Plain text, not a template
extern const char htmlWifi[];
extern const char htmlDeviceTop[];
extern const char htmlDeviceBottom[];

extern const char cssPico[];  // CSSAssets.cpp, served as is

#endif
