#include "loriini/wifi/WifiManager.h"

#ifdef LORIINI_WIFI

#include <Arduino.h>
#include <WiFiClient.h>
#include <time.h>
#include <StreamUtils.h>
#include <AsyncJson.h>
#include "loriini/Configuration.h"
#include "loriini/Settings.h"
#include "loriini/wifi/HTMLAssets.h"
#include "loriini/Device.h"

// OTA at /update with whichever ElegantOTA the gadget lists in its lib_deps (README, OTA updates):
// the paid Pro version, the free one, or neither (no /update)
#if __has_include(<ElegantOTAPro.h>)
  #include <ElegantOTAPro.h>
  #define LORIINI_OTA
#elif __has_include(<ElegantOTA.h>)
  #include <ElegantOTA.h>
  #define LORIINI_OTA
#endif

#define MAX_CONNECT_TIMEOUT_MS 15000 // Time to connect before retrying / creating its own AP
#define RSSI_UPDATE_MS 5000
#define AP_REBOOT_IDLE_MS 60000      // In AP mode with a network configured, reboot to retry it after this long without clients

const int RSSI_MAX = -50; // define maximum strength of signal in dBm
const int RSSI_MIN = -100; // define minimum strength of signal in dBm

int dBmtoPercentage(int dBm) {
  if (dBm <= RSSI_MIN) return 0;
  if (dBm >= RSSI_MAX) return 100;
  return 2 * (dBm + 100);
}

CWifiManager::CWifiManager(CDevice *device, const std::vector<CModule*> &modules)
: rebootNeeded(false), wifiRetries(0), tMillis(0), tsRssi(0), status(WF_CONNECTING), tsAPReboot(0), device(device),
  modules(modules) {

  deviceJson["dev_name"] = configuration.name;
  deviceJson["version"] = CONFIG_getVersion();
  deviceJson["version_short"] = CONFIG_getVersionShort();
  deviceJson["base_version"] = CONFIG_getBaseVersion();
  deviceJson["board"] = BOARD_NAME;
  deviceJson["chip_model"] = CONFIG_getChipModel();
  deviceJson["chip_revision"] = CONFIG_getChipRevision();
  deviceJson["flash_size_bytes"] = CONFIG_getFlashChipSize();

  strlcpy(SSID, configuration.wifiSsid, sizeof(SSID));
  server = new AsyncWebServer(WEB_SERVER_PORT);
  connect();
}

// WiFi.localIP() is 0.0.0.0 while running as a soft AP, so the reachable address has to be
// picked per mode rather than read from localIP() unconditionally.
String CWifiManager::currentIP() {
  return isApMode() ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
}

void CWifiManager::connect() {

  status = WF_CONNECTING;
  strcpy(softAP_SSID, "");
  tMillis = millis();

  uint32_t deviceId = CONFIG_getDeviceId();
  deviceJson["device_id"] = deviceId;
  Log.infoln("Device ID: '%i'", deviceId);

  if (strlen(SSID)) {

    // Join AP from Config
    Log.infoln("Connecting to WiFi: '%s' with power %i", SSID, configuration.wifiPower);
    if (device) {
      device->setNetworkInfo(SSID, "");
      if (device->getState() != DeviceState::WIFI_OFFLINE) {
        device->setState(DeviceState::WIFI_CONNECTING);
      }
    }
    WiFi.begin(SSID, configuration.wifiPassword);
    wifi_power_t txPower = WIFI_POWER_19_5dBm; // default
    switch (configuration.wifiPower) {
      case 76: txPower = WIFI_POWER_19dBm; break;   // 19dBm
      case 74: txPower = WIFI_POWER_18_5dBm; break; // 18.5dBm
      case 68: txPower = WIFI_POWER_17dBm; break;   // 17dBm
      case 60: txPower = WIFI_POWER_15dBm; break;   // 15dBm
      case 52: txPower = WIFI_POWER_13dBm; break;   // 13dBm
      case 44: txPower = WIFI_POWER_11dBm; break;   // 11dBm
      case 34: txPower = WIFI_POWER_8_5dBm; break;  // 8.5dBm
      case 28: txPower = WIFI_POWER_7dBm; break;    // 7dBm
      case 20: txPower = WIFI_POWER_5dBm; break;    // 5dBm
      case 8:  txPower = WIFI_POWER_2dBm; break;    // 2dBm
      case -4: txPower = WIFI_POWER_MINUS_1dBm; break; // -1dBm
      default: txPower = WIFI_POWER_19_5dBm; // 19.5dBm
    }
    WiFi.setTxPower(txPower);
    // Modem sleep (the ESP32 default) misses ARP requests and incoming connections between beacons
    WiFi.setSleep(false);
    wifiRetries = 0;

  } else {

    // Create AP using fallback and chip ID
    snprintf(softAP_SSID, sizeof(softAP_SSID), "%s_%u", WIFI_FALLBACK_SSID, deviceId);
    Log.infoln("Creating WiFi: '%s' / '%s'", softAP_SSID, WIFI_FALLBACK_PASS);

    if (WiFi.softAP(softAP_SSID, WIFI_FALLBACK_PASS)) {
      wifiRetries = 0;
      tsAPReboot = millis();
      Log.infoln("Wifi AP '%s' created, listening on '%s'", softAP_SSID, WiFi.softAPIP().toString().c_str());
      if (device) {
        device->setNetworkInfo(softAP_SSID, WiFi.softAPIP().toString().c_str(), WIFI_FALLBACK_PASS);
      }
    } else {
      Log.errorln("Wifi AP failed");
    }
  }
}

void CWifiManager::listen() {

  status = WF_LISTENING;
  if (!serverStarted) {
    serverStarted = true;
    startServer();
  }
  Log.infoln("Web server listening on http://%s:%i", currentIP().c_str(), WEB_SERVER_PORT);

  deviceJson["ip"] = currentIP();
  deviceJson["mac_address"] = WiFi.macAddress();

  if (device) {
    if (isApMode()) {
      device->setNetworkInfo(softAP_SSID, WiFi.softAPIP().toString().c_str(), WIFI_FALLBACK_PASS);
    } else {
      device->setNetworkInfo(WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
      device->setRssi(WiFi.RSSI());
    }
    device->setState(isApMode() ? DeviceState::WIFI_AP_CREATED : DeviceState::WIFI_CONNECTED);
  }

  // NTP - Using POSIX timezone string for automatic DST handling
  const char* timezone = CONFIG_getTzString(configuration.gmtOffset_sec);
  Log.infoln("Configuring time from %s with timezone %s (GMT offset: %l)", configuration.ntpServer, timezone, configuration.gmtOffset_sec);
  configTzTime(timezone, configuration.ntpServer);
}

// Runs once. The server listens on any address, so it keeps working across WiFi drops; restarting it
// on reconnect fails to bind port 80 while earlier connections are still open or in TIME_WAIT.
void CWifiManager::startServer() {
  // Web
  server->on("/", HTTP_GET, [this](AsyncWebServerRequest *request) { handleRoot(request); });
  server->on("/style.css", HTTP_GET, [this](AsyncWebServerRequest *request) { handleStyleCSS(request); });
  server->on("/favicon.ico", HTTP_GET, [](AsyncWebServerRequest *request){ request->send(404); });

  server->on("/wifi", HTTP_GET | HTTP_POST, [this](AsyncWebServerRequest *request) { handleWifi(request); });
  server->on("/device", HTTP_GET | HTTP_POST, [this](AsyncWebServerRequest *request) { handleDevice(request); });

  server->on("/factory_reset", HTTP_POST, [this](AsyncWebServerRequest *request) { handleFactoryReset(request); });
  server->on("/reboot", HTTP_POST, [this](AsyncWebServerRequest *request) { handleReboot(request); });
#ifdef LORIINI_WEB_LOGGING
  server->on("/log", HTTP_GET, [](AsyncWebServerRequest *request){
    Log.traceln("handleLog");
    AsyncResponseStream *response = request->beginResponseStream("text/plain; charset=UTF-8", 16384);
    response->println(logStream.str().c_str());
    logStream.str(""); // Clear after reading to free memory
    request->send(response);
  });
#endif
  server->on("/config", HTTP_GET, [this](AsyncWebServerRequest *request) { handleRestAPI_Config(request); });
  AsyncCallbackJsonWebHandler* configHandler = new AsyncCallbackJsonWebHandler("/config", [this](AsyncWebServerRequest *request, JsonVariant &json) {
    String error;
    if (!json.is<JsonObject>()) {
      sendError(request, "ERROR: Invalid configuration data: not a JSON object");
    } else if (applySettings(json.as<JsonObjectConst>(), error)) {
      handleRestAPI_Config(request);
      tMillis = millis();
      rebootNeeded = true;
    } else {
      sendError(request, "ERROR: Invalid configuration data: " + error);
    }
  });
  server->addHandler(configHandler);

  server->on("/api", HTTP_GET, [this](AsyncWebServerRequest *request) { handleRestAPI_Status(request); });

  for (CModule *m : modules) {
    m->webSetup(*server);
  }

  server->begin();

  #ifdef LORIINI_OTA
  ElegantOTA.begin(server);
  ElegantOTA.onStart([this]() {
    if (device) device->showMessage("Updating firmware", 120000);
  });
  ElegantOTA.onEnd([this](bool success) {
    if (device) device->showMessage(success ? "Update done, rebooting" : "Update failed", 5000);
  });
  #endif
}

void CWifiManager::loop() {

  #ifdef LORIINI_OTA
  ElegantOTA.loop();
  #endif

  if (rebootNeeded && millis() - tMillis > 300) {
    Log.noticeln("Rebooting...");
    ESP.restart();
    return;
  }

  if (WiFi.status() == WL_CONNECTED || isApMode()) {
    // WiFi is connected

    if (status != WF_LISTENING) {
      if (isApMode()) {
        Log.noticeln("WiFi AP '%s' ready, IP address: %s", softAP_SSID, WiFi.softAPIP().toString().c_str());
      } else {
        Log.noticeln("WiFi connected to '%s', IP address: %s, gateway: %s, subnet: %s, RSSI: %i dBm",
          WiFi.SSID().c_str(),
          WiFi.localIP().toString().c_str(),
          WiFi.gatewayIP().toString().c_str(),
          WiFi.subnetMask().toString().c_str(),
          WiFi.RSSI());
      }
      // Start listening for requests
      listen();
      return;
    }

    if (!isApMode() && device && millis() - tsRssi > RSSI_UPDATE_MS) {
      tsRssi = millis();
      device->setRssi(WiFi.RSSI());
    }

    if (isApMode() && strlen(configuration.wifiSsid)) {
      if (WiFi.softAPgetStationNum() > 0) {
        tsAPReboot = millis();
      } else if (millis() - tsAPReboot > AP_REBOOT_IDLE_MS) {
        // Reboot if in AP mode and no connected clients, in hope of connecting to real AP
        Log.infoln(F("Rebooting after a minute in AP with no connections"));
        rebootNeeded = true;
      }
    }

  } else if (WiFi.status() == WL_NO_SSID_AVAIL && !isApMode()) {
    // Can't find desired AP
    if (millis() - tMillis > MAX_CONNECT_TIMEOUT_MS) {
      tMillis = millis();
      if (++wifiRetries > 1) {
        Log.warningln("Failed to find previous AP (wifi status %i), create an AP instead", WiFi.status());
        strcpy(SSID, "");
        WiFi.disconnect(false, true);
        connect();
      } else {
        Log.warningln("Can't find previous AP (wifi status %i) trying again attempt: %i", WiFi.status(), wifiRetries);
      }
    }
  } else {
    // WiFi is down
    switch (status) {
      case WF_LISTENING: {
        Log.infoln("Disconnected, reconnecting");
        if (device) {
          device->setState(DeviceState::WIFI_OFFLINE);
        }
        connect();
      } break;
      case WF_CONNECTING: {
        if (millis() - tMillis > MAX_CONNECT_TIMEOUT_MS) {
          tMillis = millis();
          if (++wifiRetries > 3) {
            Log.warningln("Connecting failed (wifi status %i), create an AP instead", WiFi.status());
            strcpy(SSID, "");
          }
          connect();
        }
      } break;
    } // switch
  }
}

bool CWifiManager::applySettings(JsonObjectConst json, String &error) {
  const long oldOffset = configuration.gmtOffset_sec;
  const String oldNtp = configuration.ntpServer;
  if (!CONFIG_settings().fromJson(json, error)) {
    Log.warningln("Settings rejected: %s", error.c_str());
    return false;
  }
  CONFIG_save();
  if (device) device->configChanged();   // Name, clock and such on screen
  if (configuration.gmtOffset_sec != oldOffset || oldNtp != configuration.ntpServer) {
    Log.infoln("Time zone offset %l, time server %s", configuration.gmtOffset_sec, configuration.ntpServer);
    configTzTime(CONFIG_getTzString(configuration.gmtOffset_sec), configuration.ntpServer);
  }
  return true;
}

void CWifiManager::sendError(AsyncWebServerRequest *request, const String &error) {
  AsyncResponseStream *response = request->beginResponseStream("text/plain; charset=UTF-8", 256);
  response->print(error);
  response->setCode(400);
  request->send(response);
}

void CWifiManager::handleRoot(AsyncWebServerRequest *request) {
  Log.traceln("handleRoot");

  const network_info_t &net = device->getNetworkInfo();

  String currentTimeStr = "not synchronized";
  struct tm timeinfo;
  if (CONFIG_isTimeSynced() && getLocalTime(&timeinfo, 0)) {
    char timeBuf[64];
    strftime(timeBuf, sizeof(timeBuf), "%A, %B %d %Y %I:%M %p", &timeinfo);
    currentTimeStr = timeBuf;
  }

  unsigned long sec = CONFIG_getUpTime() / 1000;

  AsyncResponseStream *response = request->beginResponseStream("text/html; charset=UTF-8", 6144);
  printHTMLTop(response);
  response->printf(htmlMain,
    deviceStateToString(device->getState()),
    isApMode() ? "Access point" : "Network", HTML_escape(net.ssid).c_str(),
    net.ip,
    isApMode() ? 0 : WiFi.RSSI(), isApMode() ? 0 : dBmtoPercentage(WiFi.RSSI()),
    currentTimeStr.c_str(),
    (unsigned)(sec / 86400), (unsigned)((sec / 3600) % 24), (unsigned)((sec / 60) % 60), (unsigned)(sec % 60),
    device->getBatteryVoltage(),
    (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(ESP.getHeapSize() / 1024),
    (unsigned)(ESP.getFreePsram() / 1024), (unsigned)(ESP.getPsramSize() / 1024)
  );
  for (CModule *m : modules) {
    m->printStatusHtml(*response);
  }
  response->print(htmlMainFooter);
  printHTMLBottom(response);
  request->send(response);
}

void CWifiManager::handleWifi(AsyncWebServerRequest *request) {
  Log.traceln("handleWifi: %i - %s", request->method(), request->methodToString());

  if (request->method() == HTTP_POST) {
    JsonDocument doc;
    JsonObject json = doc.to<JsonObject>();
    json["wifiSsid"] = request->arg("ssid");
    json["wifiPassword"] = request->arg("password");
    String power = request->arg("wifiPower");
    json["wifiPower"] = power.length() ? power.toInt() : WIFI_DEFAULT_POWER;

    String error;
    if (!applySettings(json, error)) {
      sendError(request, error);
      return;
    }
    Log.noticeln("Saved WiFi network '%s', power %i", configuration.wifiSsid, configuration.wifiPower);

    AsyncResponseStream *response = request->beginResponseStream("text/html; charset=UTF-8", 2048);
    printHTMLTop(response);
    response->printf("<p>Connecting to '%s' ... see you on the other side!</p>", HTML_escape(configuration.wifiSsid).c_str());
    printHTMLBottom(response);
    request->send(response);

    strlcpy(SSID, configuration.wifiSsid, sizeof(SSID));
    tMillis = millis();
    rebootNeeded = true;
  } else {
    // WiFi power options with current selection marked
    String wifiPowerOptions;
    CSetting *power = CONFIG_settings().find("wifiPower");
    if (power) {
      // The setting's own drop-down, without its label
      StringPrint field;
      power->printField(field);
      wifiPowerOptions = field.str();
    }
    AsyncResponseStream *response = request->beginResponseStream("text/html; charset=UTF-8", 4096);
    printHTMLTop(response);
    response->printf(htmlWifi, HTML_escape(configuration.wifiSsid).c_str(), wifiPowerOptions.c_str());
    printHTMLBottom(response);
    request->send(response);
  }
}

void CWifiManager::handleDevice(AsyncWebServerRequest *request) {
  Log.traceln("handleDevice: %s", request->methodToString());

  if (request->method() == HTTP_POST) {
    // The form's fields, as the JSON the settings take
    JsonDocument doc;
    JsonObject json = doc.to<JsonObject>();
    for (CSetting *s : CONFIG_settings().all()) {
      if (s->isWeb()) {
        s->formToJson(request->hasArg(s->key), request->arg(s->key), json);
      }
    }
    String error;
    if (!applySettings(json, error)) {
      sendError(request, error);
      return;
    }
    Log.infoln("Device settings saved, name: %s", configuration.name);

    AsyncResponseStream *response = request->beginResponseStream("text/plain; charset=UTF-8", 64);
    response->print("OK");
    request->send(response);
  } else {
    AsyncResponseStream *response = request->beginResponseStream("text/html; charset=UTF-8", 8192);
    printHTMLTop(response);
    response->printf(htmlDeviceTop,
      BOARD_NAME,
      CONFIG_getChipModel().c_str(), (unsigned)CONFIG_getChipRevision(),
      (unsigned)(CONFIG_getFlashChipSize() / (1024 * 1024)), (unsigned)(ESP.getPsramSize() / (1024 * 1024)),
      WiFi.macAddress().c_str(), CONFIG_getBaseVersion());
    CONFIG_settings().printForm(*response);
    response->printf(htmlDeviceBottom, HTML_escape(configuration.name).c_str());
    printHTMLBottom(response);
    request->send(response);
  }
}

void CWifiManager::handleFactoryReset(AsyncWebServerRequest *request) {
  Log.traceln("handleFactoryReset");

  AsyncResponseStream *response = request->beginResponseStream("text/plain; charset=UTF-8", 64);
  response->setCode(200);
  response->print("OK");

  CONFIG_wipe();
  tMillis = millis();
  rebootNeeded = true;

  request->send(response);
}

void CWifiManager::handleReboot(AsyncWebServerRequest *request) {
  Log.traceln("handleReboot");

  AsyncResponseStream *response = request->beginResponseStream("text/plain; charset=UTF-8", 64);
  response->setCode(200);
  response->print("OK");

  tMillis = millis();
  rebootNeeded = true;

  request->send(response);
}

void CWifiManager::fillStatusJson(JsonDocument &json) {
  json.set(deviceJson);  // Static device info
  json["dev_name"] = configuration.name;   // Can change from the web page
  const network_info_t &net = device->getNetworkInfo();
  json["state"] = deviceStateToString(device->getState());
  json["ap_mode"] = isApMode();
  json["ssid"] = net.ssid;
  json["ip"] = net.ip;
  if (!isApMode()) {
    json["wifi_rssi"] = WiFi.RSSI();
    json["wifi_percent"] = dBmtoPercentage(WiFi.RSSI());
  }
  json["battery_v"] = device->getBatteryVoltage();
  json["battery_percent"] = device->getBatteryPercent();
  json["uptime_millis"] = CONFIG_getUpTime();
  json["heap_free"] = ESP.getFreeHeap();
  json["psram_free"] = ESP.getFreePsram();
  json["time_synced"] = CONFIG_isTimeSynced();
  if (CONFIG_isTimeSynced()) {
    time_t now;
    time(&now);
    char buf[sizeof "2011-10-08T07:07:09Z"];
    strftime(buf, sizeof buf, "%FT%TZ", gmtime(&now));
    json["timestamp_iso8601"] = String(buf);
  }
  JsonObject root = json.as<JsonObject>();
  for (CModule *m : modules) {
    m->statusJson(root);
  }
}

void CWifiManager::handleRestAPI_Status(AsyncWebServerRequest *request) {
  Log.traceln("handleRestAPI_Status");
  JsonDocument json;
  fillStatusJson(json);
  AsyncResponseStream *response = request->beginResponseStream("application/json; charset=UTF-8", 2048);
  serializeJson(json, *response);
  request->send(response);
}

void CWifiManager::handleRestAPI_Config(AsyncWebServerRequest *request) {
  Log.traceln("handleRestAPI_Config: %s", request->methodToString());

  // Every exported setting, base and gadget; the WiFi password is never exported
  JsonDocument configJson;
  CONFIG_settings().toJson(configJson.to<JsonObject>());

  AsyncResponseStream *response = request->beginResponseStream("application/json; charset=UTF-8", 1024);
  serializeJson(configJson, *response);
  request->send(response);
}

void CWifiManager::handleStyleCSS(AsyncWebServerRequest *request) {
  Log.traceln("handleStyleCSS");
  // Served from flash as is; the browser may cache it for a day
  AsyncWebServerResponse *response = request->beginResponse(200, "text/css; charset=UTF-8",
    (const uint8_t *)cssPico, strlen(cssPico));
  response->addHeader("Cache-Control", "max-age=86400");
  request->send(response);
}

bool CWifiManager::isApMode() {
  return WiFi.getMode() == WIFI_AP || WiFi.getMode() == WIFI_MODE_APSTA;
}

void CWifiManager::printHTMLTop(Print *p) {
  unsigned long sec = CONFIG_getUpTime() / 1000;
  const String name = HTML_escape(configuration.name);
  p->printf(htmlTop,
    name.c_str(),
    HTML_escape(isApMode() ? softAP_SSID : SSID).c_str(), isApMode() ? 100 : dBmtoPercentage(WiFi.RSSI()),
    (int)(sec / 3600), (int)((sec / 60) % 60), (int)(sec % 60),
    name.c_str(),
    #ifdef LORIINI_OTA
    htmlMenuUpdate
    #else
    ""
    #endif
  );
}

void CWifiManager::printHTMLBottom(Print *p) {
  p->printf(htmlBottom, CONFIG_getVersion(), CONFIG_getBaseVersion());
}

#endif
