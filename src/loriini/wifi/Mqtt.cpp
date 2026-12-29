#include "loriini/wifi/Mqtt.h"

#ifdef LORIINI_MQTT

#include <StreamUtils.h>
#include "loriini/wifi/WifiManager.h"
#include "loriini/Heap.h"

// With its buffer in the ESP8266's second heap, where setBufferSize() then keeps it
static PubSubClient newClient() {
  heap_iram_t iram;
  return PubSubClient();
}

CMqtt::CMqtt(CDevice *device, const std::vector<CModule*> &modules) : device(device), modules(modules), mqtt(newClient()) {
  server[0] = user[0] = password[0] = '\0';
  node = nodeId();
  mqtt.setClient(client);
  mqtt.setBufferSize(MQTT_BUFFER_SIZE);
  mqtt.setCallback([this](char *topic, uint8_t *payload, unsigned int length) { onMessage(topic, payload, length); });
}

void CMqtt::begin() {
  #ifdef MQTT_TASK
  // Core 0, beside the WiFi stack: the loop task (display, modules) has core 1 to itself
  xTaskCreatePinnedToCore(taskEntry, "mqtt", MQTT_TASK_STACK, this, 1, &task, 0);
  #endif
}

#ifdef MQTT_TASK
void CMqtt::taskEntry(void *arg) {
  CMqtt *self = static_cast<CMqtt*>(arg);
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(self->step()));
  }
}

void CMqtt::loop() {
}
#else
void CMqtt::loop() {
  if (millis() - tsStep >= stepMs) {
    stepMs = step();
    tsStep = millis();
  }
}
#endif

void CMqtt::stop(unsigned long timeoutMs, bool announceOffline) {
  stopOffline = announceOffline;
  stopRequested = true;
  #ifdef MQTT_TASK
  if (!task) return;
  unsigned long ts = millis();
  while (!stopped && millis() - ts < timeoutMs) {
    delay(10);
  }
  #else
  (void)timeoutMs;
  step();
  #endif
}

String CMqtt::baseTopic() {
  return String(configuration.mqttTopic) + "/" + CONFIG_getDeviceId();
}

String CMqtt::nodeId() {
  return String(LORIINI_DEVICE_NAME) + "_" + CONFIG_getDeviceId();
}

const char* CMqtt::stateText(int code) {
  switch (code) {
    case MQTT_CONNECTION_TIMEOUT: return "no answer from the broker";
    case MQTT_CONNECTION_LOST: return "connection lost";
    case MQTT_CONNECT_FAILED: return "can't reach the broker";
    case MQTT_DISCONNECTED: return "disconnected";
    case MQTT_CONNECTED: return "connected";
    case MQTT_CONNECT_BAD_PROTOCOL: return "protocol not supported by the broker";
    case MQTT_CONNECT_BAD_CLIENT_ID: return "client id rejected";
    case MQTT_CONNECT_UNAVAILABLE: return "broker unavailable";
    case MQTT_CONNECT_BAD_CREDENTIALS: return "wrong username or password";
    case MQTT_CONNECT_UNAUTHORIZED: return "not authorized";
    default: return "unknown";
  }
}

String CMqtt::discoveryTopic(const char *objectId) const {
  const char *slash = strchr(objectId, '/');
  String topic(MQTT_DISCOVERY_PREFIX "/");
  if (slash) {
    topic.concat(objectId, slash - objectId);
    objectId = slash + 1;
  } else {
    topic += "sensor";
  }
  return topic + "/" + node + "/" + objectId + "/config";
}

bool CMqtt::networkUp() {
  return WiFi.status() == WL_CONNECTED && !(WiFi.getMode() & WIFI_AP);
}

void CMqtt::applySettings() {
  disconnect();
  strlcpy(server, configuration.mqttServer, sizeof(server));
  port = configuration.mqttPort;
  strlcpy(user, configuration.mqttUser, sizeof(user));
  strlcpy(password, configuration.mqttPassword, sizeof(password));
  discovery = configuration.mqttDiscovery;
  base = baseTopic();
  enabled = strlen(server) > 0;
  tsConnect = 0;
  if (enabled) {
    Log.noticeln("MQTT server '%s:%u', topics under '%s'", server, port, base.c_str());
  } else {
    Log.noticeln("MQTT off (no server set)");
  }
}

unsigned long CMqtt::step() {
  if (stopRequested) {
    if (!stopped) {
      disconnect(stopOffline);
      stopped = true;
    }
    return 1000;
  }
  if (reconfigureRequested.exchange(false)) {
    applySettings();
  }

  for (CModule *m : modules) {
    m->mqttSample(*this);
  }

  if (!enabled || !networkUp()) {
    if (mqtt.connected()) {
      mqtt.disconnect();
    }
    connected = false;
    wasConnected = false;
    stateCode = MQTT_DISCONNECTED;
    return MQTT_TASK_MS * 4;
  }

  if (!mqtt.connected()) {
    connected = false;
    if (wasConnected) {
      wasConnected = false;
      Log.warningln("MQTT connection lost (state %i)", mqtt.state());
      tsConnect = millis();   // Retry after the usual delay, not in a tight loop
    }
    if (!tsConnect || millis() - tsConnect > MQTT_RECONNECT_MS) {
      tsConnect = millis();
      connect();
    }
    stateCode = mqtt.state();
    if (!mqtt.connected()) {
      return MQTT_TASK_MS * 4;
    }
  }

  mqtt.loop();
  stateCode = mqtt.state();
  if (!mqtt.connected()) {
    return 0;
  }

  if (announceDevice) {
    announceDiagnostics();
  }

  if (collectingStale && millis() - tsConnected > MQTT_CLEANUP_MS) {
    cleanupStale();
  }

  if (!tsTelemetry || millis() - tsTelemetry > MQTT_TELEMETRY_MS) {
    publishTelemetry();
  }

  // Every interval; modules send what they haven't since connecting as soon as they have it
  unsigned long interval = (unsigned long)configuration.mqttIntervalSec * 1000;
  const bool due = forceStates || millis() - tsPublish >= interval;
  if (due) {
    tsPublish = millis();
  }
  for (CModule *m : modules) {
    m->mqttPublish(*this, due, forceStates);
  }
  forceStates = false;

  checkReported();
  return MQTT_TASK_MS;
}

void CMqtt::checkReported() {
  if (reported || announceDevice || !tsTelemetry || millis() - tsConnected < MQTT_SETTLE_MS) {
    return;
  }
  for (CModule *m : modules) {
    if (!m->mqttReported()) {
      return;
    }
  }
  Log.noticeln("MQTT: everything published");
  reported = true;
}

void CMqtt::connect() {
  String clientId = node;
  String availability = topic("availability");
  bool auth = strlen(user) > 0;

  Log.noticeln("Connecting to MQTT '%s:%u' as '%s'", server, port, clientId.c_str());
  mqtt.setServer(server, port);
  if (!mqtt.connect(clientId.c_str(), auth ? user : nullptr, auth ? password : nullptr,
      availability.c_str(), 0, true, "offline")) {
    Log.warningln("MQTT connect failed: %s (%i), retrying in %i s", stateText(mqtt.state()), mqtt.state(), MQTT_RECONNECT_MS / 1000);
    return;
  }

  Log.noticeln("MQTT connected, topics under '%s'", base.c_str());
  connected = true;
  reported = false;
  wasConnected = true;
  tsConnected = millis();
  mqtt.publish(availability.c_str(), "online", true);
  mqtt.subscribe(topic("config").c_str());
  mqtt.subscribe(topic("command/+").c_str());
  mqtt.subscribe(MQTT_DISCOVERY_PREFIX "/status");

  // Retained discovery under our node arrives right after subscribing; what isn't announced again
  // by MQTT_CLEANUP_MS belongs to things (or settings) that are gone, and is removed then
  stale.clear();
  collectingStale = true;
  mqtt.subscribe(discoveryTopic("+/+").c_str());

  announceDevice = true;
  for (CModule *m : modules) {
    m->mqttConnected(*this);
  }
  tsTelemetry = 0;
  forceStates = true;
}

void CMqtt::disconnect(bool announceOffline) {
  if (mqtt.connected()) {
    if (announceOffline) {
      mqtt.publish(topic("availability").c_str(), "offline", true);
    }
    mqtt.disconnect();
    Log.noticeln("MQTT disconnected");
  }
  connected = false;
  wasConnected = false;
}

void CMqtt::rediscover() {
  announceDevice = true;
  for (CModule *m : modules) {
    m->mqttRediscover(*this);
  }
}

bool CMqtt::publish(const String &topic, const char *payload, bool retain) {
  return mqtt.publish(topic.c_str(), payload, retain);
}

void CMqtt::publishJson(const String &topic, JsonDocument &doc, bool retain) {
  // Streamed, so messages aren't limited by the client buffer
  if (!mqtt.beginPublish(topic.c_str(), measureJson(doc), retain)) {
    Log.warningln("MQTT publish to '%s' failed", topic.c_str());
    return;
  }
  BufferingPrint buffered(mqtt, 64);
  serializeJson(doc, buffered);
  buffered.flush();
  mqtt.endPublish();
}

void CMqtt::publishEmpty(const String &topic) {
  mqtt.publish(topic.c_str(), "", true);
}

void CMqtt::onMessage(char *topic, uint8_t *payload, unsigned int length) {
  Log.verboseln("MQTT message on '%s', %u bytes", topic, length);

  if (!strcmp(topic, MQTT_DISCOVERY_PREFIX "/status")) {
    // Home Assistant (re)started and may have lost retained discovery: send it again
    if (length == 6 && !memcmp(payload, "online", 6)) {
      rediscover();
      forceStates = true;
    }
    return;
  }

  String t(topic);
  if (t.startsWith(MQTT_DISCOVERY_PREFIX "/")) {   // <prefix>/<component>/<node>/<object id>/config
    const String middle = "/" + node + "/";
    const int at = t.indexOf(middle);
    if (at > 0 && t.endsWith("/config") && collectingStale && length > 0 && stale.size() < MQTT_STALE_MAX) {
      const String component = t.substring(strlen(MQTT_DISCOVERY_PREFIX "/"), at);
      String objectId = t.substring(at + middle.length(), t.length() - strlen("/config"));
      if (component != "sensor") objectId = component + "/" + objectId;
      for (auto &s : stale) {
        if (s == objectId) return;
      }
      stale.push_back(objectId);
    }
    return;
  }

  const String commands = this->topic("command/");
  if (t.startsWith(commands)) {
    // Copied: the client's buffer is used again by the next publish
    String text;
    text.concat((const char*)payload, length);
    for (CModule *m : modules) {
      m->mqttCommand(*this, t.c_str() + commands.length(), text.c_str());
    }
    return;
  }

  if (this->topic("config") == t) {
    if (length == 0) {
      return;   // Our own clearing of the retained message
    }
    // Copies the payload, which lives in the client buffer the next publish reuses
    JsonDocument json;
    DeserializationError de = deserializeJson(json, (const uint8_t*)payload, length);
    // Clear a retained message so it isn't applied again on every reconnect
    publishEmpty(this->topic("config"));
    if (de || !json.is<JsonObject>()) {
      Log.errorln("Invalid configuration JSON on MQTT: %s", de ? de.c_str() : "not an object");
      return;
    }
    if (configHandler) {
      configHandler(json);
    }
    rediscover();   // The name may have changed
  }
}

// Home Assistant -------------------------------------------------------------------------------

void CMqtt::publishDiscovery(const mqtt_entity_t &e, const String &stateTopic, const String *entityAvailability) {
  JsonDocument doc;
  doc["name"] = e.name;
  doc["unique_id"] = node + "_" + e.objectId;
  doc["state_topic"] = stateTopic;
  doc["value_template"] = e.valueTemplate;
  if (e.deviceClass) doc["device_class"] = e.deviceClass;
  if (e.unit) {
    doc["unit_of_measurement"] = e.unit;
    doc["state_class"] = "measurement";
  }
  if (e.precision >= 0) doc["suggested_display_precision"] = e.precision;
  if (e.icon) doc["icon"] = e.icon;
  if (e.diagnostic) doc["entity_category"] = "diagnostic";
  #ifdef LORIINI_DEEP_SLEEP
  if (configuration.deepSleepDurationSec) {
    // Stays "online" while asleep: values that miss two wakes are shown as unavailable instead
    doc["expire_after"] = 2 * configuration.deepSleepDurationSec + SLEEP_MAX_AWAKE_MS / 1000;
  }
  #endif

  addDevice(doc, entityAvailability);
  publishJson(discoveryTopic(e.objectId), doc, true);
}

void CMqtt::publishDiscovery(const char *component, const char *objectId, const char *name, JsonDocument &doc) {
  doc["name"] = name;
  doc["unique_id"] = node + "_" + objectId;
  addDevice(doc);
  publishJson(discoveryTopic((String(component) + "/" + objectId).c_str()), doc, true);
}

// What every entity's discovery has: when it's available, and the device it belongs to
void CMqtt::addDevice(JsonDocument &doc, const String *entityAvailability) const {
  JsonArray availability = doc["availability"].to<JsonArray>();
  availability.add<JsonObject>()["topic"] = topic("availability");
  if (entityAvailability) {
    availability.add<JsonObject>()["topic"] = *entityAvailability;
    doc["availability_mode"] = "all";   // Device online and the entity's own source answering
  }

  JsonObject dev = doc["device"].to<JsonObject>();
  dev["identifiers"][0] = node;
  dev["name"] = configuration.name;
  dev["model"] = LORIINI_DEVICE_NAME;
  dev["manufacturer"] = "Custom";
  dev["hw_version"] = BOARD_NAME;
  dev["sw_version"] = CONFIG_getVersionShort();
  dev["configuration_url"] = String("http://") + WiFi.localIP().toString() + "/";

  JsonObject origin = doc["origin"].to<JsonObject>();
  origin["name"] = LORIINI_DEVICE_NAME;
  origin["sw_version"] = CONFIG_getVersionShort();
  origin["support_url"] = LORIINI_PROJECT_URL;
}

void CMqtt::removeDiscovery(const char *objectId) {
  publishEmpty(discoveryTopic(objectId));
}

void CMqtt::forEachDeviceEntity(std::function<void(const mqtt_entity_t&)> f) const {
  static const mqtt_entity_t entities[] = {
    { "rssi", "WiFi signal", "{{ value_json.wifi_rssi }}", "signal_strength", "dBm", 0, nullptr, true },
    { "ip", "IP address", "{{ value_json.ip }}", nullptr, nullptr, -1, "mdi:ip-network", true },
    #ifdef LORIINI_BATTERY
    { "battery", "Battery", "{{ value_json.battery_pct }}", "battery", "%", 0, nullptr, true },
    { "battery_voltage", "Battery voltage", "{{ value_json.battery_v }}", "voltage", "V", 2, nullptr, true },
    #endif
  };
  for (auto &e : entities) {
    f(e);
  }
}

void CMqtt::announceDiagnostics() {
  announceDevice = false;
  if (!discovery) return;
  String state = topic("json");
  forEachDeviceEntity([&](const mqtt_entity_t &e) { publishDiscovery(e, state, nullptr); });
  Log.noticeln("Published Home Assistant discovery for device %s", node.c_str());
}

void CMqtt::publishTelemetry() {
  tsTelemetry = millis();

  JsonDocument doc;
  doc["name"] = configuration.name;
  doc["device_id"] = CONFIG_getDeviceId();
  doc["version"] = CONFIG_getVersion();
  doc["board"] = BOARD_NAME;
  doc["ip"] = WiFi.localIP().toString();
  doc["mac"] = WiFi.macAddress();
  doc["wifi_rssi"] = WiFi.RSSI();
  doc["wifi_percent"] = dBmtoPercentage(WiFi.RSSI());
  doc["uptime_millis"] = CONFIG_getUpTime();
  #ifdef LORIINI_BATTERY
  doc["battery_v"] = MQTT_round(device->getBatteryVoltage(), 3);
  doc["battery_pct"] = device->getBatteryPercent();
  #endif
  doc["heap_free"] = ESP.getFreeHeap();
  if (CONFIG_getPsramSize()) {
    doc["psram_free"] = CONFIG_getFreePsram();
  }
  JsonObject root = doc.as<JsonObject>();
  for (CModule *m : modules) {
    m->mqttTelemetry(root);
  }
  doc["publish_interval_sec"] = configuration.mqttIntervalSec;
  #ifdef LORIINI_DEEP_SLEEP
  doc["deep_sleep_sec"] = configuration.deepSleepDurationSec;
  #endif
  doc["config_topic"] = topic("config");
  publishJson(topic("json"), doc, true);
}

void CMqtt::cleanupStale() {
  collectingStale = false;
  mqtt.unsubscribe(discoveryTopic("+/+").c_str());

  std::vector<String> wanted;
  if (discovery) {
    forEachDeviceEntity([&wanted](const mqtt_entity_t &e) { wanted.push_back(e.objectId); });
    for (CModule *m : modules) {
      m->mqttEntities([&wanted](const char *objectId) { wanted.push_back(objectId); });
    }
  }

  for (auto &objectId : stale) {
    bool keep = false;
    for (auto &w : wanted) {
      if (w == objectId) { keep = true; break; }
    }
    if (!keep) {
      Log.noticeln("Removing Home Assistant entity '%s', no longer present", objectId.c_str());
      publishEmpty(discoveryTopic(objectId.c_str()));
    }
  }
  stale.clear();
}

#endif
