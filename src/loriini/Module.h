#pragma once

#include "loriini/Configuration.h"
#include "loriini/Settings.h"

#ifdef LORIINI_WIFI
  #include <ArduinoJson.h>
  class AsyncWebServer;
#endif

class CDevice;

// A gadget's own hardware or logic, run by the base. Register it with Loriini.addModule() before
// Loriini.begin(). addModule() calls addSettings() right away, so the settings are registered before
// they load; begin() then calls begin() once the board is up (power latched, display, buttons, touch
// and the I2C bus on I2C_SDA / I2C_SCL started, settings loaded) and before WiFi starts; loop() then
// runs every main loop iteration, after the device and WiFi. Keep loop() quick: the display, buttons
// and touch run in the same loop. When data the screen shows changes, call device.dataChanged().
class CModule {

public:
  virtual ~CModule() {}

  virtual const char* getName() const = 0;

  // Register the module's persisted settings (Settings.h), e.g. settings.addInt(...)
  virtual void addSettings(CSettings &settings) {}

  virtual void begin(CDevice &device) {}
  virtual void loop() {}

  #ifdef LORIINI_WIFI
  // Web server. The handlers run on the AsyncTCP task, not the loop: don't drive hardware or the
  // display from them, hand the work to loop() (see CLAUDE.md).
  virtual void webSetup(AsyncWebServer &server) {}   // Extra routes, once, before the server starts
  virtual void printStatusHtml(Print &out) {}        // Fieldsets on the status page (/)
  virtual void statusJson(JsonObject json) {}        // Fields in the status JSON (/api)
  #endif
};
