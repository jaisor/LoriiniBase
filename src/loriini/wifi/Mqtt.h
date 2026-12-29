#pragma once

#include "loriini/Configuration.h"

#ifdef LORIINI_MQTT

#include "loriini/wifi/WiFiCompat.h"
#include <WiFiClient.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <atomic>
#include <functional>
#include <vector>
#include "loriini/Device.h"
#include "loriini/Module.h"

#ifndef ESP8266
  #define MQTT_TASK           // Its own FreeRTOS task; the ESP8266 has none, so it runs from loop()
#endif
#define MQTT_TASK_MS          50      // Task cadence: client loop and the modules' sampling
#define MQTT_TASK_STACK       8192
#define MQTT_RECONNECT_MS     15000   // Between connection attempts (they block only the MQTT task)
#define MQTT_TELEMETRY_MS     60000   // Device diagnostics (<base>/json)
#define MQTT_CLEANUP_MS       20000   // After connecting, remove discovery of entities no longer announced
                                      // (time for modules to find their hardware, e.g. a bus scan)
#define MQTT_STALE_MAX        64      // Retained discovery topics collected for that cleanup
#define MQTT_SETTLE_MS        2000    // After connecting, before counting as reported: retained
                                      // configuration on <base>/config arrives by then

// x rounded to that many decimals, for JSON payloads (a float prints all its noise digits)
inline double MQTT_round(float x, uint8_t decimals) {
  const double scale = pow(10, decimals);
  return round(x * scale) / scale;
}

// A Home Assistant entity: one value of a state topic's JSON
struct mqtt_entity_t {
  char objectId[40];        // Unique within the device, e.g. "bme280_76_temperature"
  char name[48];
  char valueTemplate[80];   // e.g. "{{ value_json.temperature_c }}"
  const char *deviceClass;  // Or nullptr
  const char *unit;         // Or nullptr; with a unit, state_class is "measurement"
  int8_t precision;         // suggested_display_precision, -1 for none
  const char *icon;         // Or nullptr
  bool diagnostic;
};

// MQTT with Home Assistant discovery: the device's availability and diagnostics, configuration in,
// and whatever the modules publish (Module.h). Runs in its own task, so a broker that's slow or
// unreachable never stalls the display: connecting blocks for seconds. The ESP8266 has no tasks:
// there loop() runs it, and connecting blocks the loop (it has no display to stall).
//
// Topics, all under <base> = <configuration.mqttTopic>/<device id>:
//   availability   "online" / "offline" (last will), retained
//   json           device diagnostics (IP, signal, battery, memory, the modules' fields), every
//                  MQTT_TELEMETRY_MS, retained
//   config         configuration JSON in (same fields as POST /config), applied and cleared
//   command/<name> for the modules (CModule::mqttCommand())
// Discovery: <MQTT_DISCOVERY_PREFIX>/<component>/<node>/<entity>/config, with <node> =
// LORIINI_DEVICE_NAME_<device id>; after connecting, entities no one announces any more are removed.
class CMqtt {

public:
  CMqtt(CDevice *device, const std::vector<CModule*> &modules);

  void begin();      // Starts the task; it waits for the network and a configured server
  void loop();       // From the main loop: runs the client without MQTT_TASK, nothing with it
  void reconfigure() { reconfigureRequested = true; }   // Settings changed (any task)
  // Disconnect for good, before a reboot ("offline" published) or deep sleep (not published: the
  // device is still there, and a clean disconnect keeps the broker from sending the last will)
  void stop(unsigned long timeoutMs, bool announceOffline = true);

  // Configuration JSON received on <base>/config, from the MQTT task
  void onConfig(std::function<void(JsonDocument&)> f) { configHandler = f; }

  // Any task
  bool isEnabled() const { return enabled.load(); }
  bool isConnected() const { return connected.load(); }
  int getStateCode() const { return stateCode.load(); }   // PubSubClient state()
  // Since connecting: diagnostics and everything of the modules published, and MQTT_SETTLE_MS passed
  bool hasReported() const { return reported.load(); }
  static const char* stateText(int code);
  static String baseTopic();    // From the saved settings
  static String nodeId();       // LORIINI_DEVICE_NAME_<device id>

  // For the modules' MQTT hooks (the MQTT task only) ---------------------------------------------
  bool isUp() { return mqtt.connected(); }
  String topic(const char *suffix) const { return base + "/" + suffix; }   // <base>/<suffix>
  bool publish(const String &topic, const char *payload, bool retain = true);
  void publishJson(const String &topic, JsonDocument &doc, bool retain = true);   // Any size
  void publishEmpty(const String &topic);   // Clears a retained message
  bool discoveryEnabled() const { return discovery; }
  // An entity of a state topic. availability: an extra availability topic of the entity's own (e.g. a
  // sensor that can stop answering); the entity is available while both say "online".
  void publishDiscovery(const mqtt_entity_t &e, const String &stateTopic, const String *availability = nullptr);
  // Any other Home Assistant component ("button", "number", "select", ...), its own fields in doc, e.g.
  // command_topic. The rest is added: name, unique id, availability, device.
  void publishDiscovery(const char *component, const char *objectId, const char *name, JsonDocument &doc);
  void removeDiscovery(const char *objectId);   // As in CModule::mqttEntities()

private:
  CDevice *device;
  const std::vector<CModule*> &modules;
  WiFiClient client;
  PubSubClient mqtt;
  #ifdef MQTT_TASK
  TaskHandle_t task = nullptr;
  #else
  unsigned long tsStep = 0, stepMs = 0;
  #endif
  std::function<void(JsonDocument&)> configHandler;

  std::atomic<bool> reconfigureRequested{true};
  std::atomic<bool> stopRequested{false};
  std::atomic<bool> stopOffline{true};
  std::atomic<bool> stopped{false};
  std::atomic<bool> enabled{false};
  std::atomic<bool> connected{false};
  std::atomic<bool> reported{false};
  std::atomic<int> stateCode{MQTT_DISCONNECTED};

  // Settings in use, copied when (re)configured: PubSubClient keeps the server pointer
  char server[sizeof(configuration.mqttServer)];
  uint16_t port = MQTT_PORT;
  char user[sizeof(configuration.mqttUser)];
  char password[sizeof(configuration.mqttPassword)];
  bool discovery = true;
  String base;             // <topic>/<device id>
  String node;             // LORIINI_DEVICE_NAME_<device id>: discovery node and unique id prefix

  unsigned long tsConnect = 0;     // Last attempt, 0 = try now
  unsigned long tsConnected = 0;
  unsigned long tsTelemetry = 0;
  unsigned long tsPublish = 0;
  bool wasConnected = false;
  bool announceDevice = false;     // Diagnostics discovery pending
  bool forceStates = false;        // Modules publish everything now, new readings or not
  bool collectingStale = false;
  std::vector<String> stale;       // Retained discovery object ids found under our node

  #ifdef MQTT_TASK
  static void taskEntry(void *arg);
  #endif
  unsigned long step();   // One round; returns the ms until the next
  void applySettings();
  bool networkUp();
  void connect();
  void disconnect(bool announceOffline = true);
  void rediscover();
  void checkReported();
  void onMessage(char *topic, uint8_t *payload, unsigned int length);

  // objectId: a sensor's, or "<component>/<object id>"
  String discoveryTopic(const char *objectId) const;
  void addDevice(JsonDocument &doc, const String *availability = nullptr) const;
  void forEachDeviceEntity(std::function<void(const mqtt_entity_t&)> f) const;
  void announceDiagnostics();
  void publishTelemetry();
  void cleanupStale();
};

#endif
