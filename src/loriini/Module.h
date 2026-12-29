#pragma once

#include <functional>
#include <vector>
#include "loriini/Configuration.h"
#include "loriini/Settings.h"

#ifdef LORIINI_WIFI
  #include <ArduinoJson.h>
  class AsyncWebServer;
  class CWebPage;

// A web page of a module's own (CModule::webPages()), at /<path>. The base prints everything around it:
// the header, the title, the form for the settings registered on it (CSettings::page()), and the footer.
struct web_page_t {
  const char *path;     // Letters, digits, '-' and '_', and not one of the base's pages. No slashes.
  const char *title;    // Heading and menu entry, e.g. "Sensors", plain text. Both have to stay put (literals).
  std::function<void(CWebPage &page)> print;   // What's above the settings (WebPage.h), or nullptr for only those
};
#endif
#ifdef LORIINI_MQTT
  class CMqtt;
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
  // Extra routes, once, before the server starts and before the base's own routes, so a module's
  // /api/something isn't taken by the base's /api (whose handler matches the paths under it)
  virtual void webSetup(AsyncWebServer &server) {}
  // Pages of the module's own, in the menu above the base's. Asked for once, when the server starts,
  // after webSetup(). Links and requests on them are relative ("eyes/look", "api"), and forms of their
  // own have no method attribute, which marks the settings form
  virtual std::vector<web_page_t> webPages() { return {}; }
  virtual void printDashboardHtml(Print &out) {}     // Top of the status page (/), above the status
  virtual void printStatusHtml(Print &out) {}        // Fieldsets on the status page, after the base's
  virtual void printDeviceHtml(Print &out) {}        // Fieldsets on the Device page, above the settings
  virtual void statusJson(JsonObject json) {}        // Fields in the status JSON (/api)
  #endif

  #ifdef LORIINI_MQTT
  // MQTT (Mqtt.h). These run in the MQTT task (core 0 on the ESP32; the loop on the ESP8266), not in
  // the module's loop(): share data with loop() under a lock, or through atomics. Topics a module
  // publishes go under CMqtt::topic(); Home Assistant entities through CMqtt::publishDiscovery().
  //
  // Every round (MQTT_TASK_MS), connected or not: take in new readings, e.g. into the averages the
  // next publish sends
  virtual void mqttSample(CMqtt &mqtt) {}
  // Connected anew: announce (discovery, availability) and publish everything again
  virtual void mqttConnected(CMqtt &mqtt) {}
  // Home Assistant restarted, or the device's name changed: announce discovery again
  virtual void mqttRediscover(CMqtt &mqtt) {}
  // Every round while connected. due: the publish interval (configuration.mqttIntervalSec) passed;
  // force: send the latest values even without new readings (right after connecting)
  virtual void mqttPublish(CMqtt &mqtt, bool due, bool force) {}
  // Everything there is has been published since connecting (deep sleep waits for it)
  virtual bool mqttReported() { return true; }
  // A message on <base>/command/<command>. Hand it to the module's own task or loop(), and don't take
  // long: nothing else is received meanwhile. A retained one comes again with every connection.
  virtual void mqttCommand(CMqtt &mqtt, const char *command, const char *payload) {}
  // The discovery object ids the module announces now: retained discovery under the device that
  // isn't announced is removed after connecting (devices removed while it was offline). Entities other
  // than sensors with their component in front, e.g. "button/blink".
  virtual void mqttEntities(std::function<void(const char *objectId)> f) {}
  // Fields of the device diagnostics, <base>/json
  virtual void mqttTelemetry(JsonObject json) {}
  #endif

  #ifdef LORIINI_DEEP_SLEEP
  // A reason to stay awake now (shown on the status page, e.g. "no sensors found"), or nullptr to
  // let the device sleep once it has reported. Checked from the loop.
  virtual const char* keepAwake() { return nullptr; }
  // Right before deep sleep: put the module's hardware into its lowest power state
  virtual void powerDown() {}
  #endif
};
