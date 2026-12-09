#pragma once

// Loriini Base: everything a gadget uses, in one include. See README.md and examples/Gadget.

#include "loriini/Configuration.h"
#include "loriini/Settings.h"
#include "loriini/Device.h"
#include "loriini/Module.h"
#include "loriini/App.h"

#ifdef LORIINI_WIFI
  #include "loriini/wifi/WifiManager.h"   // WEB_sendStatic(), for a module's routes
#endif
#ifdef LORIINI_MQTT
  #include "loriini/wifi/Mqtt.h"          // CMqtt, for a module's MQTT hooks
#endif

#ifdef LORIINI_SCREEN
  #include "loriini/display/Display.h"
  #include "loriini/display/Screen.h"
  #include "loriini/display/UI.h"
  #include "loriini/display/pages/Page.h"
  #include "loriini/display/pages/HelpPage.h"
#endif
