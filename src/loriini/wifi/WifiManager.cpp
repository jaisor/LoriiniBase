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
#include "loriini/Heap.h"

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
#ifdef ESP8266
  // A request is turned away with a 503 when less heap is free, or no block of it this large: the server
  // and TCP need about this much for one, and running out in there restarts the device. CWebServer
  // (WebServer.h) keeps it from getting here by running few at once.
  #define WEB_MIN_FREE 3000
  #define WEB_MIN_FREE_BLOCK 1300
#endif
#define AP_REBOOT_IDLE_MS 60000      // In AP mode with a network configured, reboot to retry it after this long without clients
#define DNS_PORT 53
#define WIFI_SCAN_MAX_AGE_MS 30000   // The WiFi page asks for a new scan when the last one is older
#define WIFI_SCAN_TIMEOUT_MS 15000   // A scan that hasn't finished by then is given up on
// Transmit power (0.25 dBm steps) to retry at when authentication fails: many ESP32-C3 boards (the C3 SuperMini
// especially) distort their signal at high power and fail the handshake with a correct password
#define WIFI_STEP_DOWN_POWER 34      // 8.5 dBm

// Disconnect reasons of a failed authentication / key handshake; the codes are the same in ESP-IDF
// (wifi_err_reason_t) and the ESP8266 SDK: AUTH_EXPIRE, 4WAY_HANDSHAKE_TIMEOUT, AUTH_FAIL, HANDSHAKE_TIMEOUT
static bool isAuthFailure(uint8_t reason) {
  return reason == 2 || reason == 15 || reason == 202 || reason == 204;
}

// Stops joining the network, and the core's own reconnecting, before joining again or starting the AP
static void stopStation() {
  #ifdef ESP8266
  WiFi.disconnect();
  #else
  WiFi.disconnect(false, true);
  #endif
}

const int RSSI_MAX = -50; // define maximum strength of signal in dBm
const int RSSI_MIN = -100; // define minimum strength of signal in dBm

int dBmtoPercentage(int dBm) {
  if (dBm <= RSSI_MIN) return 0;
  if (dBm >= RSSI_MAX) return 100;
  return 2 * (dBm + 100);
}

void WEB_sendStatic(AsyncWebServerRequest *request, const char *contentType, const char *data) {
  // Served from flash as is
  AsyncWebServerResponse *response = request->beginResponse(200, contentType, (const uint8_t *)data, strlen_P(data));
  response->addHeader("Cache-Control", "max-age=86400");
  request->send(response);
}

void WEB_sendStaticGz(AsyncWebServerRequest *request, const char *contentType, const uint8_t *data, size_t size) {
  AsyncWebServerResponse *response = request->beginResponse(200, contentType, data, size);
  response->addHeader("Content-Encoding", "gzip");
  response->addHeader("Cache-Control", "max-age=86400");
  request->send(response);
}

void WEB_sendBusy(AsyncWebServerRequest *request) {
  AsyncWebServerResponse *response = request->beginResponse(503, "text/plain", "Low on memory, try again");
  response->addHeader("Retry-After", "1");
  request->send(response);
}

CWifiManager::CWifiManager(CDevice *device, const std::vector<CModule*> &modules)
: rebootNeeded(false), wifiRetries(0), tMillis(0), tsRssi(0), status(WF_CONNECTING), tsAPReboot(0), device(device),
  modules(modules)
  #ifdef LORIINI_MQTT
  , mqtt(device, modules)
  #endif
{

  deviceJson["dev_name"] = configuration.name;
  deviceJson["version"] = CONFIG_getVersion();
  deviceJson["version_short"] = CONFIG_getVersionShort();
  deviceJson["base_version"] = CONFIG_getBaseVersion();
  deviceJson["board"] = BOARD_NAME;
  deviceJson["chip_model"] = CONFIG_getChipModel();
  deviceJson["chip_revision"] = CONFIG_getChipRevision();
  deviceJson["flash_size_bytes"] = CONFIG_getFlashChipSize();

  strlcpy(SSID, configuration.wifiSsid, sizeof(SSID));
  server = new CWebServer(WEB_SERVER_PORT);
  // The settings are stored by the registry: don't write them to the WiFi stack's flash too (on every wake)
  WiFi.persistent(false);
  // Why joining failed: decides the transmit power step-down and goes in the log
  #ifdef ESP8266
  staDisconnectedHandler = WiFi.onStationModeDisconnected([this](const WiFiEventStationModeDisconnected &e) {
    disconnectReason = (uint8_t)e.reason;
  });
  #else
  WiFi.onEvent([this](arduino_event_id_t, arduino_event_info_t info) {
    disconnectReason = (uint8_t)info.wifi_sta_disconnected.reason;
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  #endif
  connect();

  #ifdef LORIINI_MQTT
  mqtt.onConfig([this](JsonDocument &json) { applyConfigFromMqtt(json); });
  mqtt.begin();   // Connects once the network is up
  #endif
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
    // The password's length (not the password) tells a mistyped or truncated one apart
    Log.infoln("Connecting to WiFi: '%s' (password of %u characters) at %D dBm", SSID,
      (unsigned)strlen(configuration.wifiPassword), txPower() / 4.0);
    if (device) {
      device->setNetworkInfo(SSID, "");
      if (device->getState() != DeviceState::WIFI_OFFLINE) {
        device->setState(DeviceState::WIFI_CONNECTING);
      }
    }
    disconnectReason = 0;
    WiFi.mode(WIFI_STA);
    WiFi.begin(SSID, configuration.wifiPassword);
    applyTxPower();
    // Modem sleep (the default) misses ARP requests and incoming connections between beacons
    #ifdef ESP8266
    WiFi.setSleepMode(WIFI_NONE_SLEEP);
    #else
    WiFi.setSleep(false);
    #endif

  } else {

    // Create AP using fallback and chip ID
    snprintf(softAP_SSID, sizeof(softAP_SSID), "%s_%u", WIFI_FALLBACK_SSID, deviceId);
    Log.infoln("Creating WiFi: '%s' / '%s'", softAP_SSID, WIFI_FALLBACK_PASS);

    if (WiFi.softAP(softAP_SSID, WIFI_FALLBACK_PASS)) {
      wifiRetries = 0;
      tsAPReboot = millis();
      Log.infoln("Wifi AP '%s' created, listening on '%s'", softAP_SSID, WiFi.softAPIP().toString().c_str());
      if (!dns) {
        dns = new DNSServer();
        dns->setErrorReplyCode(DNSReplyCode::NoError);
        dns->start(DNS_PORT, "*", WiFi.softAPIP());
      }
      if (device) {
        device->setNetworkInfo(softAP_SSID, WiFi.softAPIP().toString().c_str(), WIFI_FALLBACK_PASS);
      }
    } else {
      Log.errorln("Wifi AP failed");
    }
  }
}

// configuration.wifiPower is in 0.25 dBm steps (78 = 19.5 dBm)
int8_t CWifiManager::txPower() {
  return txPowerStepDown ? min(configuration.wifiPower, (int8_t)WIFI_STEP_DOWN_POWER) : configuration.wifiPower;
}

void CWifiManager::applyTxPower() {
  #ifdef ESP8266
  WiFi.setOutputPower(constrain(txPower(), 0, 82) / 4.0f);
  #else
  wifi_power_t power = WIFI_POWER_19_5dBm; // default
  switch (txPower()) {
    case 76: power = WIFI_POWER_19dBm; break;   // 19dBm
    case 74: power = WIFI_POWER_18_5dBm; break; // 18.5dBm
    case 68: power = WIFI_POWER_17dBm; break;   // 17dBm
    case 60: power = WIFI_POWER_15dBm; break;   // 15dBm
    case 52: power = WIFI_POWER_13dBm; break;   // 13dBm
    case 44: power = WIFI_POWER_11dBm; break;   // 11dBm
    case 34: power = WIFI_POWER_8_5dBm; break;  // 8.5dBm
    case 28: power = WIFI_POWER_7dBm; break;    // 7dBm
    case 20: power = WIFI_POWER_5dBm; break;    // 5dBm
    case 8:  power = WIFI_POWER_2dBm; break;    // 2dBm
    case -4: power = WIFI_POWER_MINUS_1dBm; break; // -1dBm
    default: power = WIFI_POWER_19_5dBm; // 19.5dBm
  }
  WiFi.setTxPower(power);
  #endif
}

void CWifiManager::listen() {

  status = WF_LISTENING;
  wifiRetries = 0;   // A drop later starts a new round of attempts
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
  Log.infoln("Configuring time from %s with timezone %s (GMT offset: %l)", configuration.ntpServer,
    CONFIG_getTzString(configuration.gmtOffset_sec), configuration.gmtOffset_sec);
  CONFIG_applyTimezone();
}

// The modules' own pages, leaving out those that can't be served
void CWifiManager::collectPages() {
  static const char* const BASE_PAGES[] = {
    "wifi", "device", "mqtt", "update", "config", "api", "log", "reboot", "factory_reset"
  };
  for (CModule *m : modules) {
    for (const web_page_t &p : m->webPages()) {
      bool ok = p.path && *p.path && p.title;
      for (const char *c = p.path; ok && *c; c++) {
        ok = isalnum((unsigned char)*c) || *c == '-' || *c == '_';   // Goes into links as it is
      }
      for (const char *taken : BASE_PAGES) {
        ok = ok && strcmp(p.path, taken);
      }
      for (const web_page_t &other : pages) {
        ok = ok && strcmp(p.path, other.path);
      }
      if (!ok) {
        Log.errorln("Module %s: web page '%s' has no title, or its path isn't valid or is taken - ignored", m->getName(),
          p.path ? p.path : "");
        continue;
      }
      pages.push_back(p);
      pagesMenu += String("<li><a href=\"") + p.path + "\">" + HTML_escape(p.title) + "</a></li>";
    }
  }

  for (CSetting *s : CONFIG_settings().all()) {
    bool found = !s->getPage();
    for (const web_page_t &p : pages) {
      found = found || !strcmp(s->getPage(), p.path);
    }
    if (!found) {
      Log.warningln("Setting '%s' is on web page '%s', which no module has: it's only in /config", s->key, s->getPage());
    }
  }
}

// Runs once. The server listens on any address, so it keeps working across WiFi drops; restarting it
// on reconnect fails to bind port 80 while earlier connections are still open or in TIME_WAIT.
void CWifiManager::startServer() {
  // Every request keeps a sleeping device awake for a while (isSleepDue())
  server->addMiddleware([this](AsyncWebServerRequest *request, ArMiddlewareNext next) {
    tsWebActivity = millis();
    #ifdef ESP8266
    if (ESP.getFreeHeap() < WEB_MIN_FREE || ESP.getMaxFreeBlockSize() < WEB_MIN_FREE_BLOCK) {
      Log.warningln("Low memory (%u bytes free), %s turned away", (unsigned)ESP.getFreeHeap(), request->url().c_str());
      WEB_sendBusy(request);
      return;
    }
    #endif
    next();
  });

  // The modules' routes first: a handler also matches the paths under its own (/api takes /api/x)
  for (CModule *m : modules) {
    m->webSetup(*server);
  }
  collectPages();
  for (const web_page_t &p : pages) {
    // Only the path itself, so the paths under it stay free
    server->on(AsyncURIMatcher::exact(String("/") + p.path),
      CONFIG_settings().hasPage(p.path) ? HTTP_GET | HTTP_POST : HTTP_GET,
      [this, &p](AsyncWebServerRequest *request) { handlePage(request, p); });
  }

  // Web
  server->on("/", HTTP_GET, [this](AsyncWebServerRequest *request) { handleRoot(request); });
  server->on("/style.css", HTTP_GET, [](AsyncWebServerRequest *request) {
    WEB_sendStaticGz(request, "text/css; charset=UTF-8", cssPico, cssPicoSize);
  });
  // The header's logo and the browser tab's icon: one file, so that the browser asks once and keeps it
  server->on("/logo.svg", HTTP_GET, [](AsyncWebServerRequest *request) {
    WEB_sendStaticGz(request, "image/svg+xml", svgLogo, svgLogoSize);
  });
  server->on("/favicon.ico", HTTP_GET, [](AsyncWebServerRequest *request){ request->send(404); });

  // Before /wifi, whose handler also matches the paths under it
  server->on("/wifi/scan", HTTP_GET, [this](AsyncWebServerRequest *request) { handleWifiScan(request); });
  server->on("/wifi", HTTP_GET | HTTP_POST, [this](AsyncWebServerRequest *request) { handleWifi(request); });
  server->on("/device", HTTP_GET | HTTP_POST, [this](AsyncWebServerRequest *request) { handleDevice(request); });
  #ifdef LORIINI_MQTT
  server->on("/mqtt", HTTP_GET | HTTP_POST, [this](AsyncWebServerRequest *request) { handleMqtt(request); });
  #endif

  server->on("/factory_reset", HTTP_POST, [this](AsyncWebServerRequest *request) { handleFactoryReset(request); });
  server->on("/reboot", HTTP_POST, [this](AsyncWebServerRequest *request) { handleReboot(request); });
#ifdef LORIINI_WEB_LOGGING
  server->on("/log", HTTP_GET, [](AsyncWebServerRequest *request){
    Log.traceln("handleLog");
    CWebPage page;
    page.println(logStream.str().c_str());
    clearLogStream(); // After reading, to free memory
    page.send(request, "text/plain; charset=UTF-8", 200, false);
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

  // Captive portal: in setup mode every name resolves here, and whatever page a phone or laptop
  // probes for leads to the WiFi settings
  server->onNotFound([this](AsyncWebServerRequest *request) {
    if (isApMode()) {
      request->redirect(String("http://") + WiFi.softAPIP().toString() + "/wifi");
    } else {
      request->send(404, "text/plain", "Not found");
    }
  });

  server->begin();

  #ifdef LORIINI_OTA
  ElegantOTA.begin(server);
  ElegantOTA.onStart([this]() {
    otaActive = true;
    if (device) device->showMessage("Updating firmware", 120000);
  });
  ElegantOTA.onEnd([this](bool success) {
    otaActive = false;
    if (device) device->showMessage(success ? "Update done, rebooting" : "Update failed", 5000);
  });
  #endif
}

void CWifiManager::loop() {

  #ifdef ESP8266
  server->loop();
  #endif
  #ifdef LORIINI_OTA
  ElegantOTA.loop();
  #endif
  if (dns) {
    dns->processNextRequest();
  }
  #ifdef LORIINI_MQTT
  mqtt.loop();
  #endif

  scanLoop();

  if (rebootNeeded && millis() - tMillis > 300) {
    Log.noticeln("Rebooting...");
    #ifdef LORIINI_MQTT
    mqtt.stop(1000);   // "offline" now rather than when the broker's keep-alive runs out
    #endif
    ESP.restart();
    return;
  }

  if (WiFi.status() == WL_CONNECTED || isApMode()) {
    // WiFi is connected

    if (status != WF_LISTENING) {
      if (isApMode()) {
        Log.noticeln("WiFi AP '%s' ready, IP address: %s", softAP_SSID, WiFi.softAPIP().toString().c_str());
      } else {
        Log.noticeln("WiFi connected to '%s', IP address: %s, gateway: %s, subnet: %s, RSSI: %i dBm, TX power: %D dBm",
          WiFi.SSID().c_str(),
          WiFi.localIP().toString().c_str(),
          WiFi.gatewayIP().toString().c_str(),
          WiFi.subnetMask().toString().c_str(),
          WiFi.RSSI(),
          txPower() / 4.0);
        if (txPowerStepDown && configuration.wifiPower > WIFI_STEP_DOWN_POWER) {
          // Joining at the full power would fail the same way at every boot (and every deep sleep wake)
          Log.noticeln("Joined at %D dBm after authentication failed at %D dBm: saving %D dBm as the WiFi power",
            WIFI_STEP_DOWN_POWER / 4.0, configuration.wifiPower / 4.0, WIFI_STEP_DOWN_POWER / 4.0);
          configuration.wifiPower = WIFI_STEP_DOWN_POWER;
          CONFIG_save();
        }
      }
      // Start listening for requests
      listen();
      return;
    }

    if (!isApMode() && device && millis() - tsRssi > RSSI_UPDATE_MS) {
      tsRssi = millis();
      device->setRssi(WiFi.RSSI());
    }

    // Set to sleep, the device sleeps instead and retries the network when it wakes
    if (isApMode() && strlen(configuration.wifiSsid) && !sleepEnabled()) {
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
        stopStation();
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
        const uint8_t reason = disconnectReason;
        if (strlen(SSID) && isAuthFailure(reason) && !txPowerStepDown && configuration.wifiPower > WIFI_STEP_DOWN_POWER) {
          // Right away, not at the timeout: once is enough to tell
          Log.warningln("Authentication with '%s' failed (reason %u) at %D dBm, retrying at %D dBm",
            SSID, reason, configuration.wifiPower / 4.0, WIFI_STEP_DOWN_POWER / 4.0);
          txPowerStepDown = true;
          tMillis = millis();
          stopStation();
          connect();
        } else if (millis() - tMillis > MAX_CONNECT_TIMEOUT_MS) {
          tMillis = millis();
          if (++wifiRetries > 3) {
            Log.warningln("Connecting failed (wifi status %i, reason %u), create an AP instead", WiFi.status(), reason);
            if (isAuthFailure(reason)) {
              Log.warningln("Authentication kept failing: check the WiFi password, and that the network allows WPA2 on 2.4 GHz");
            }
            strcpy(SSID, "");
            stopStation();
          } else {
            Log.warningln("Connecting to '%s' timed out (wifi status %i, reason %u), attempt %i",
              SSID, WiFi.status(), reason, wifiRetries + 1);
          }
          connect();
        }
      } break;
    } // switch
  }
}

template<typename L> struct scan_guard_t {
  L &l;
  explicit scan_guard_t(L &l) : l(l) { l.lock(); }
  ~scan_guard_t() { l.unlock(); }
};

// Scans in the background (the radio leaves the network's channel for a few seconds) and keeps the
// strongest access point of each network
void CWifiManager::scanLoop() {
  if (scanRunning) {
    const int16_t n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING && millis() - tsScanStart < WIFI_SCAN_TIMEOUT_MS) {
      return;
    }
    if (n >= 0) {
      wifi_network_t found[WIFI_SCAN_MAX];
      uint8_t count = 0;
      for (int16_t i = 0; i < n; i++) {
        const String ssid = WiFi.SSID(i);
        if (!ssid.length()) {
          continue;   // Hidden
        }
        const int8_t rssi = (int8_t)constrain(WiFi.RSSI(i), -128, 0);
        // The same network's entry, else a free slot, else the weakest one if this is stronger
        int16_t slot = -1;
        for (uint8_t j = 0; j < count; j++) {
          if (!strcmp(found[j].ssid, ssid.c_str())) {
            slot = j;
            break;
          }
        }
        if (slot >= 0) {
          if (rssi <= found[slot].rssi) {
            continue;
          }
        } else if (count < WIFI_SCAN_MAX) {
          slot = count++;
        } else {
          slot = 0;
          for (uint8_t j = 1; j < count; j++) {
            if (found[j].rssi < found[slot].rssi) slot = j;
          }
          if (rssi <= found[slot].rssi) {
            continue;
          }
        }
        strlcpy(found[slot].ssid, ssid.c_str(), sizeof(found[slot].ssid));
        found[slot].rssi = rssi;
        #ifdef ESP8266
        found[slot].open = WiFi.encryptionType(i) == ENC_TYPE_NONE;
        #else
        found[slot].open = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
        #endif
      }
      // Strongest first
      for (uint8_t i = 1; i < count; i++) {
        const wifi_network_t net = found[i];
        int16_t j = i - 1;
        for (; j >= 0 && found[j].rssi < net.rssi; j--) {
          found[j + 1] = found[j];
        }
        found[j + 1] = net;
      }
      {
        scan_guard_t<decltype(scanLock)> guard(scanLock);
        memcpy(scanResults, found, sizeof(wifi_network_t) * count);
        scanCount = count;
        tsScan = millis();
      }
      Log.infoln("WiFi scan: %i access points, %u networks", n, count);
    } else {
      Log.warningln("WiFi scan failed (%i)", n);
      scan_guard_t<decltype(scanLock)> guard(scanLock);
      tsScan = millis();   // Keeps the last results; the page can ask again
    }
    WiFi.scanDelete();
    scanRunning = false;
    return;
  }

  if (scanRequested && !rebootNeeded) {
    scanRequested = false;
    tsScanStart = millis();
    // Turns the station interface on if only the AP runs. Fails while joining a network.
    const int16_t r = WiFi.scanNetworks(true);
    if (r == WIFI_SCAN_RUNNING || r >= 0) {
      scanRunning = true;
    } else {
      Log.warningln("WiFi scan didn't start (%i)", r);
      scan_guard_t<decltype(scanLock)> guard(scanLock);
      tsScan = millis();
    }
  }
}

// {"scanning": bool, "age_ms": of the results, "networks": [{"ssid", "rssi", "open"}]}, strongest first.
// Starts a scan when the results are older than WIFI_SCAN_MAX_AGE_MS, or with ?refresh.
void CWifiManager::handleWifiScan(AsyncWebServerRequest *request) {
  JsonDocument json(HEAP_jsonAllocator());
  {
    scan_guard_t<decltype(scanLock)> guard(scanLock);
    if (request->hasParam("refresh") || !tsScan || millis() - tsScan > WIFI_SCAN_MAX_AGE_MS) {
      if (!scanRunning) {
        scanRequested = true;
      }
    }
    json["age_ms"] = tsScan ? millis() - tsScan : 0;
    JsonArray networks = json["networks"].to<JsonArray>();
    for (uint8_t i = 0; i < scanCount; i++) {
      JsonObject n = networks.add<JsonObject>();
      n["ssid"] = scanResults[i].ssid;
      n["rssi"] = scanResults[i].rssi;
      n["open"] = scanResults[i].open;
    }
  }
  json["scanning"] = scanRequested || scanRunning;
  CWebPage page;
  serializeJson(json, page);
  page.send(request, "application/json", 200, false);
}

bool CWifiManager::applySettings(JsonObjectConst json, String &error, bool *wifiChanged) {
  const long oldOffset = configuration.gmtOffset_sec;
  const String oldNtp = configuration.ntpServer;
  const String oldSsid = configuration.wifiSsid, oldPassword = configuration.wifiPassword;
  const int8_t oldPower = configuration.wifiPower;
  #ifdef LORIINI_MQTT
  // Anything the MQTT connection or its discovery depends on
  auto mqttState = []() {
    String s = String(configuration.mqttServer) + '\n' + configuration.mqttPort + '\n' + configuration.mqttUser + '\n'
      + configuration.mqttPassword + '\n' + configuration.mqttTopic + '\n' + configuration.mqttDiscovery;
    #ifdef LORIINI_DEEP_SLEEP
    s += String('\n') + configuration.deepSleepDurationSec;   // Discovery expires with it
    #endif
    return s;
  };
  const String oldMqtt = mqttState();
  #endif

  if (!CONFIG_settings().fromJson(json, error)) {
    Log.warningln("Settings rejected: %s", error.c_str());
    return false;
  }
  CONFIG_save();
  if (device) device->configChanged();   // Name, clock and such on screen
  if (configuration.gmtOffset_sec != oldOffset || oldNtp != configuration.ntpServer) {
    Log.infoln("Time zone offset %l, time server %s", configuration.gmtOffset_sec, configuration.ntpServer);
    CONFIG_applyTimezone();
  }
  #ifdef LORIINI_MQTT
  if (mqttState() != oldMqtt) {
    mqtt.reconfigure();
  }
  #endif
  if (wifiChanged) {
    *wifiChanged = oldSsid != configuration.wifiSsid || oldPassword != configuration.wifiPassword
      || oldPower != configuration.wifiPower;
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
  if (CONFIG_getLocalTime(&timeinfo)) {
    char timeBuf[64];
    strftime(timeBuf, sizeof(timeBuf), "%A, %B %d %Y %I:%M %p", &timeinfo);
    currentTimeStr = timeBuf;
  }

  unsigned long sec = CONFIG_getUpTime() / 1000;

  String timeRows;
  #ifdef LORIINI_DEEP_SLEEP
  timeRows = "<br/><label>Deep sleep <kbd>";
  if (!configuration.deepSleepDurationSec) {
    timeRows += "off</kbd>";
  } else {
    char duration[16];
    CONFIG_formatDuration(configuration.deepSleepDurationSec, duration, sizeof(duration));
    String note = mqtt.isEnabled() ? "kept awake while this page is open" : "not while MQTT is off";
    const char *reason = awakeReason;
    if (mqtt.isEnabled() && reason) {
      note = String("not now: ") + reason;
    }
    timeRows += String("every ") + duration + "</kbd> <small>" + HTML_escape(note.c_str()) + "</small>";
  }
  timeRows += "</label>";
  #endif

  char row[96];
  String systemRows;
  #ifdef LORIINI_BATTERY
  snprintf(row, sizeof(row), "<label>Battery <kbd>%.2f V</kbd></label><br/>", device->getBatteryVoltage());
  systemRows += row;
  #endif
  snprintf(row, sizeof(row), "<label>Heap <kbd>%u / %u KB free</kbd></label>",
    (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(CONFIG_getHeapSize() / 1024));
  systemRows += row;
  if (CONFIG_getPsramSize()) {
    snprintf(row, sizeof(row), "<br/><label>PSRAM <kbd>%u / %u KB free</kbd></label>",
      (unsigned)(CONFIG_getFreePsram() / 1024), (unsigned)(CONFIG_getPsramSize() / 1024));
    systemRows += row;
  }

  CWebPage page;
  printHTMLTop(page);
  for (CModule *m : modules) {
    m->printDashboardHtml(page);
  }
  page.printTemplate(htmlMain,
    deviceStateToString(device->getState()),
    isApMode() ? "Access point" : "Network", HTML_escape(net.ssid).c_str(),
    net.ip,
    isApMode() ? 0 : WiFi.RSSI(), isApMode() ? 0 : dBmtoPercentage(WiFi.RSSI()),
    currentTimeStr.c_str(),
    (unsigned)(sec / 86400), (unsigned)((sec / 3600) % 24), (unsigned)((sec / 60) % 60), (unsigned)(sec % 60),
    timeRows.c_str(),
    systemRows.c_str()
  );
  for (CModule *m : modules) {
    m->printStatusHtml(page);
  }
  page.printStatic(htmlMainFooter);
  printHTMLBottom(page);
  page.send(request, "text/html; charset=UTF-8");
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
    Log.noticeln("Saved WiFi network '%s' (password of %u characters), power %i", configuration.wifiSsid,
      (unsigned)strlen(configuration.wifiPassword), configuration.wifiPower);

    CWebPage page;
    printHTMLTop(page);
    page.printf("<p>Connecting to '%s' ... see you on the other side!</p>", HTML_escape(configuration.wifiSsid).c_str());
    printHTMLBottom(page);
    page.send(request, "text/html; charset=UTF-8");

    strlcpy(SSID, configuration.wifiSsid, sizeof(SSID));
    tMillis = millis();
    rebootNeeded = true;
  } else {
    // The wifiPower setting's own drop-down
    StringPrint power;
    CSetting *setting = CONFIG_settings().find("wifiPower");
    if (setting) {
      setting->printField(power);
    }
    CWebPage page;
    printHTMLTop(page);
    page.printTemplate(htmlWifi, HTML_escape(configuration.wifiSsid).c_str(), power.str().c_str());
    page.printStatic(htmlWifiScript);
    printHTMLBottom(page);
    page.send(request, "text/html; charset=UTF-8");
  }
}

void CWifiManager::handleSettingsForm(AsyncWebServerRequest *request, const char *page) {
  // The form's fields, as the JSON the settings take. Only that page's: a switch that's missing from the
  // form counts as off
  JsonDocument doc;
  JsonObject json = doc.to<JsonObject>();
  for (CSetting *s : CONFIG_settings().all()) {
    if (s->isOnPage(page)) {
      s->formToJson(request->hasArg(s->key), request->arg(s->key), json);
    }
  }
  String error;
  if (!applySettings(json, error)) {
    sendError(request, error);
    return;
  }
  Log.infoln("Settings of the %s page saved, name: %s", page ? page : "device", configuration.name);

  AsyncResponseStream *response = request->beginResponseStream("text/plain; charset=UTF-8", 64);
  response->print("OK");
  request->send(response);
}

void CWifiManager::printSettingsForm(CWebPage &p, const char *page) {
  p.printTemplate(htmlSettingsForm, page ? page : "device");
  CONFIG_settings().printForm(p, page);
  p.printStatic(htmlSettingsFormEnd);
}

// A module's own page
void CWifiManager::handlePage(AsyncWebServerRequest *request, const web_page_t &p) {
  Log.traceln("handlePage %s: %s", p.path, request->methodToString());

  if (request->method() == HTTP_POST) {
    handleSettingsForm(request, p.path);
    return;
  }
  CWebPage page;
  printHTMLTop(page);
  page.printf("<h3>%s</h3>\n", HTML_escape(p.title).c_str());
  if (p.print) {
    p.print(page);
  }
  if (CONFIG_settings().hasPage(p.path)) {
    printSettingsForm(page, p.path);
  }
  printHTMLBottom(page);
  page.send(request, "text/html; charset=UTF-8");
}

void CWifiManager::handleDevice(AsyncWebServerRequest *request) {
  Log.traceln("handleDevice: %s", request->methodToString());

  if (request->method() == HTTP_POST) {
    handleSettingsForm(request, nullptr);
  } else {
    char memory[80];
    if (CONFIG_getPsramSize()) {
      snprintf(memory, sizeof(memory), "Flash <kbd>%u MB</kbd> PSRAM <kbd>%u MB</kbd>",
        (unsigned)(CONFIG_getFlashChipSize() / (1024 * 1024)), (unsigned)(CONFIG_getPsramSize() / (1024 * 1024)));
    } else {
      snprintf(memory, sizeof(memory), "Flash <kbd>%u MB</kbd>", (unsigned)(CONFIG_getFlashChipSize() / (1024 * 1024)));
    }
    CWebPage page;
    printHTMLTop(page);
    page.printTemplate(htmlDeviceTop,
      BOARD_NAME,
      CONFIG_getChipModel().c_str(), (unsigned)CONFIG_getChipRevision(),
      memory,
      WiFi.macAddress().c_str(), CONFIG_getBaseVersion());
    for (CModule *m : modules) {
      m->printDeviceHtml(page);
    }
    printSettingsForm(page, nullptr);
    page.printTemplate(htmlDeviceBottom, HTML_escape(configuration.name).c_str());
    page.printStatic(htmlDeviceScript);
    printHTMLBottom(page);
    page.send(request, "text/html; charset=UTF-8");
  }
}

#ifdef LORIINI_MQTT

static const char* const MQTT_KEYS[] = {
  "mqttServer", "mqttPort", "mqttUser", "mqttPassword", "mqttTopic", "mqttDiscovery", "mqttIntervalSec"
};

// Saved and applied without a reboot: the MQTT task reconnects with the new settings
void CWifiManager::handleMqtt(AsyncWebServerRequest *request) {
  Log.traceln("handleMqtt: %s", request->methodToString());

  if (request->method() == HTTP_POST) {
    JsonDocument doc;
    JsonObject json = doc.to<JsonObject>();
    for (const char *key : MQTT_KEYS) {
      CSetting *s = CONFIG_settings().find(key);
      if (s) {
        String arg = request->arg(key);
        if (strcmp(key, "mqttPassword")) arg.trim();
        s->formToJson(request->hasArg(key), arg, json);
      }
    }
    String user = request->arg("mqttUser");
    user.trim();
    if (!user.length()) {
      json["mqttPassword"] = "";   // Anonymous: no password either
    }
    String topic = json["mqttTopic"] | "";
    if (!topic.length()) {
      json["mqttTopic"] = LORIINI_MQTT_TOPIC;
    }

    String error;
    if (!applySettings(json, error)) {
      sendError(request, error);
      return;
    }
    Log.infoln("MQTT server '%s:%u', topic '%s', discovery %d, every %u s", configuration.mqttServer,
      configuration.mqttPort, configuration.mqttTopic, configuration.mqttDiscovery, configuration.mqttIntervalSec);

    AsyncResponseStream *response = request->beginResponseStream("text/plain; charset=UTF-8", 64);
    response->print("OK");
    request->send(response);
    return;
  }

  String state;
  if (!mqtt.isEnabled()) {
    state = "off (no server set)";
  } else if (isApMode()) {
    state = "waiting for the WiFi network";
  } else {
    state = CMqtt::stateText(mqtt.getStateCode());
  }
  String base = CMqtt::baseTopic();
  String node = CMqtt::nodeId();

  CWebPage page;
  printHTMLTop(page);
  page.printTemplate(htmlMqttTop, mqtt.isConnected() ? "✅" : (mqtt.isEnabled() ? "❌" : "⏸️"), state.c_str());
  for (const char *key : MQTT_KEYS) {
    CSetting *s = CONFIG_settings().find(key);
    if (s) s->printField(page);
  }
  page.printTemplate(htmlMqttBottom, base.c_str(), base.c_str(), base.c_str(), base.c_str(), base.c_str(),
    MQTT_DISCOVERY_PREFIX, node.c_str());
  printHTMLBottom(page);
  page.send(request, "text/html; charset=UTF-8");
}

// Configuration JSON on <base>/config, from the MQTT task: same as POST /config, but rebooting only
// for WiFi changes; the rest applies live
void CWifiManager::applyConfigFromMqtt(JsonDocument &json) {
  String error;
  bool wifiChanged = false;
  if (!applySettings(json.as<JsonObjectConst>(), error, &wifiChanged)) {
    Log.errorln("Rejected configuration from MQTT: %s", error.c_str());
    return;
  }
  Log.noticeln("Applied configuration from MQTT");
  if (wifiChanged) {
    Log.noticeln("WiFi settings changed, rebooting");
    tMillis = millis();
    rebootNeeded = true;
  }
}

#endif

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
  json["dev_name"] = configuration.name;   // Can change from the web page or MQTT
  const network_info_t &net = device->getNetworkInfo();
  json["state"] = deviceStateToString(device->getState());
  json["ap_mode"] = isApMode();
  json["ssid"] = net.ssid;
  json["ip"] = net.ip;
  if (!isApMode()) {
    json["wifi_rssi"] = WiFi.RSSI();
    json["wifi_percent"] = dBmtoPercentage(WiFi.RSSI());
  }
  #ifdef LORIINI_BATTERY
  json["battery_v"] = device->getBatteryVoltage();
  json["battery_percent"] = device->getBatteryPercent();
  #endif
  #ifdef LORIINI_MQTT
  JsonObject m = json["mqtt"].to<JsonObject>();
  m["enabled"] = mqtt.isEnabled();
  m["connected"] = mqtt.isConnected();
  if (mqtt.isEnabled()) {
    m["state"] = CMqtt::stateText(mqtt.getStateCode());
    m["base_topic"] = CMqtt::baseTopic();
  }
  #endif
  #ifdef LORIINI_DEEP_SLEEP
  json["deep_sleep_sec"] = configuration.deepSleepDurationSec;
  #endif
  json["uptime_millis"] = CONFIG_getUpTime();
  json["heap_free"] = ESP.getFreeHeap();
  #ifdef ESP8266
  json["heap_max_block"] = ESP.getMaxFreeBlockSize();
  #endif
  if (CONFIG_getPsramSize()) {
    json["psram_free"] = CONFIG_getFreePsram();
  }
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
  JsonDocument json(HEAP_jsonAllocator());
  fillStatusJson(json);
  CWebPage page;
  serializeJson(json, page);
  page.send(request, "application/json; charset=UTF-8");
}

void CWifiManager::handleRestAPI_Config(AsyncWebServerRequest *request) {
  Log.traceln("handleRestAPI_Config: %s", request->methodToString());

  // Every exported setting, base and gadget; passwords are never exported
  JsonDocument configJson(HEAP_jsonAllocator());
  CONFIG_settings().toJson(configJson.to<JsonObject>());

  CWebPage page;
  serializeJson(configJson, page);
  page.send(request, "application/json; charset=UTF-8");
}

bool CWifiManager::isApMode() {
  return WiFi.getMode() == WIFI_AP || WiFi.getMode() == WIFI_AP_STA;
}

bool CWifiManager::sleepEnabled() {
  #ifdef LORIINI_DEEP_SLEEP
  return configuration.deepSleepDurationSec && mqtt.isEnabled();
  #else
  return false;
  #endif
}

#ifdef LORIINI_DEEP_SLEEP
bool CWifiManager::isSleepDue() {
  // A module's reason to stay awake (e.g. nothing to report yet); kept for the status page
  const char *reason = nullptr;
  for (CModule *m : modules) {
    if ((reason = m->keepAwake())) break;
  }
  if (reason != awakeReason) {
    if (sleepEnabled()) {
      if (reason) {
        Log.noticeln("Staying awake: %s", reason);
      } else {
        Log.noticeln("Deep sleep resumes once everything is reported");
      }
    }
    awakeReason = reason;
  }

  if (!sleepEnabled() || rebootNeeded || otaActive) {
    return false;   // Without MQTT nothing would report the readings: stays awake
  }
  const unsigned long now = millis();
  // After power on or a reset there's a minute to reach the web page; a wake goes straight on
  const unsigned long minAwake = CONFIG_wokeFromDeepSleep() ? 0 : SLEEP_AWAKE_AFTER_RESET_MS;
  if (now < minAwake) {
    return false;
  }
  const unsigned long tsWeb = tsWebActivity;
  if (tsWeb && now - tsWeb < SLEEP_WEB_HOLD_MS) {
    return false;
  }
  if (isApMode() && (!strlen(configuration.wifiSsid) || WiFi.softAPgetStationNum() > 0)) {
    return false;   // Being set up
  }
  // Before the timeout below, which would otherwise sleep anyway
  if (reason) {
    return false;
  }
  if (mqtt.hasReported()) {
    return true;
  }
  if (now - minAwake > SLEEP_MAX_AWAKE_MS) {
    Log.warningln("Not reported in %u s (WiFi %s, MQTT: %s), sleeping anyway", (unsigned)(SLEEP_MAX_AWAKE_MS / 1000),
      isApMode() ? "not found" : WiFi.status() == WL_CONNECTED ? "connected" : "connecting",
      CMqtt::stateText(mqtt.getStateCode()));
    return true;
  }
  return false;
}

void CWifiManager::prepareSleep() {
  mqtt.stop(1000, false);
  delay(100);   // Lets the DISCONNECT go out: without it the broker would publish the last will ("offline")
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}
#endif

String CWifiManager::mqttStatusHtml() {
  #ifdef LORIINI_MQTT
  if (!mqtt.isEnabled() || isApMode()) {
    return "";
  }
  if (mqtt.isConnected()) {
    return "<span>MQTT ✅ ▪ </span>";
  }
  return String("<span>MQTT <a href='mqtt' title='") + CMqtt::stateText(mqtt.getStateCode())
    + "'>❌<sup>" + mqtt.getStateCode() + "</sup></a> ▪ </span>";
  #else
  return "";
  #endif
}

void CWifiManager::printHTMLTop(CWebPage &p) {
  unsigned long sec = CONFIG_getUpTime() / 1000;
  const String name = HTML_escape(configuration.name);
  const char *menu =
    #ifdef LORIINI_MQTT
    "<li><a href=\"mqtt\">MQTT 📡</a></li>"
    #endif
    #ifdef LORIINI_OTA
    "<li><a href=\"update\">Firmware update ⬆️</a></li>"
    #endif
    "";
  p.printTemplate(htmlTop, name.c_str(), LORIINI_PRODUCT_NAME);
  p.printStatic(htmlTopScript);
  p.printTemplate(htmlHeader,
    HTML_escape(isApMode() ? softAP_SSID : SSID).c_str(), isApMode() ? 100 : dBmtoPercentage(WiFi.RSSI()),
    mqttStatusHtml().c_str(),
    (int)(sec / 3600), (int)((sec / 60) % 60), (int)(sec % 60),
    name.c_str(), LORIINI_PRODUCT_NAME,
    pagesMenu.c_str(), menu
  );
}

void CWifiManager::printHTMLBottom(CWebPage &p) {
  const char *version = CONFIG_getVersion();
  p.printTemplate(htmlBottom, LORIINI_PRODUCT_NAME, isdigit((unsigned char)version[0]) ? "v" : "", version,   // Not "vdev."
    CONFIG_getBaseVersion());
  p.printStatic(htmlBottomLogo);
}

#endif
