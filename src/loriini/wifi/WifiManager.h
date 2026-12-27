#pragma once

#include "loriini/Configuration.h"

#ifdef LORIINI_WIFI

#include <vector>
#include <atomic>
#ifndef ESP8266
  #include <mutex>
#endif
#include "loriini/wifi/WiFiCompat.h"
#include <DNSServer.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include <Print.h>

#include "loriini/Device.h"
#include "loriini/Module.h"
#include "loriini/wifi/WebPage.h"
#include "loriini/wifi/WebServer.h"
#ifdef LORIINI_MQTT
  #include "loriini/wifi/Mqtt.h"
#endif

int dBmtoPercentage(int dBm);   // 0-100 from RSSI

// A static file from flash (PROGMEM), cached by the browser for a day: link it with ?v=<version> so a
// firmware update gets the new one
void WEB_sendStatic(AsyncWebServerRequest *request, const char *contentType, const char *data);
// The same for a gzipped one
void WEB_sendStaticGz(AsyncWebServerRequest *request, const char *contentType, const uint8_t *data, size_t size);
// 503, try again: there's no memory for the response now
void WEB_sendBusy(AsyncWebServerRequest *request);

typedef enum {
  WF_CONNECTING = 0,
  WF_LISTENING = 1
} wifi_status;

#define WIFI_SCAN_MAX 20   // Networks the WiFi page lists

// A network found by a scan, the strongest access point of it
struct wifi_network_t {
  char ssid[33];
  int8_t rssi;
  bool open;
};

// Joins the configured network, or runs a soft AP (<LORIINI_DEVICE_NAME>_<chip id>) when there is none
// or it can't be reached - a captive portal leading to the WiFi page - and serves the configuration web
// UI, JSON API and OTA updates on either. The modules add their own routes, status page sections and
// /api fields; settings come from the registry. Owns the MQTT client, and decides when the device
// may deep sleep.
class CWifiManager {

private:
  bool rebootNeeded;
  uint8_t wifiRetries;
  unsigned long tMillis;
  unsigned long tsRssi;
  wifi_status status;
  char softAP_SSID[40];
  char SSID[33];
  unsigned long tsAPReboot;
  DNSServer *dns = nullptr;           // Captive portal in AP mode: every name resolves to the device
  std::atomic<uint8_t> disconnectReason{0};   // Why the station last dropped (WiFi event)
  bool txPowerStepDown = false;       // Authentication failed at the configured power: joining lower
  #ifdef ESP8266
  WiFiEventHandler staDisconnectedHandler;
  #endif

  // WiFi page network list: scanned in loop() (scanLoop), read by the web task
  #ifdef ESP8266
  struct no_lock_t { void lock() {} void unlock() {} };   // One thread: web callbacks run between loops
  no_lock_t scanLock;
  #else
  std::mutex scanLock;                // scanResults, scanCount, tsScan
  #endif
  wifi_network_t scanResults[WIFI_SCAN_MAX];
  uint8_t scanCount = 0;
  unsigned long tsScan = 0;          // Results from, 0 = none yet
  unsigned long tsScanStart = 0;
  std::atomic<bool> scanRequested{false};
  bool scanRunning = false;

  CWebServer* server;
  bool serverStarted = false;  // Routes are registered once; the server stays up across WiFi drops
  std::atomic<unsigned long> tsWebActivity{0};   // Last web request (deep sleep waits)
  std::atomic<bool> otaActive{false};
  std::atomic<const char*> awakeReason{nullptr};  // A module's reason to stay awake (deep sleep), last seen

  JsonDocument deviceJson;

  CDevice *device;
  const std::vector<CModule*> &modules;
  std::vector<web_page_t> pages;      // The modules' own; unchanged once the server runs
  String pagesMenu;                   // Their menu items (HTML)
  #ifdef LORIINI_MQTT
  CMqtt mqtt;
  #endif

  String currentIP();
  void connect();
  void listen();
  void startServer();
  void collectPages();
  int8_t txPower();      // configuration.wifiPower, or lower while stepped down
  void applyTxPower();
  void scanLoop();

  void handleRoot(AsyncWebServerRequest *request);
  void handleWifi(AsyncWebServerRequest *request);
  void handleWifiScan(AsyncWebServerRequest *request);
  void handleDevice(AsyncWebServerRequest *request);
  void handlePage(AsyncWebServerRequest *request, const web_page_t &p);
  void handleSettingsForm(AsyncWebServerRequest *request, const char *page);   // POST; nullptr = the Device page
  #ifdef LORIINI_MQTT
  void handleMqtt(AsyncWebServerRequest *request);
  #endif
  void handleFactoryReset(AsyncWebServerRequest *request);
  void handleReboot(AsyncWebServerRequest *request);

  void handleRestAPI_Status(AsyncWebServerRequest *request);
  void handleRestAPI_Config(AsyncWebServerRequest *request);
  void fillStatusJson(JsonDocument &json);

  void printHTMLTop(CWebPage &p);
  void printHTMLBottom(CWebPage &p);
  void printSettingsForm(CWebPage &p, const char *page);   // nullptr = the Device page
  String mqttStatusHtml();
  void sendError(AsyncWebServerRequest *request, const String &error);

  // Applies settings (POST /config, /wifi, /device, /mqtt, the MQTT config topic): all valid or none,
  // then saved; time zone and MQTT changes take effect right away. wifiChanged: the WiFi network or
  // power changed, which takes a reboot.
  bool applySettings(JsonObjectConst json, String &error, bool *wifiChanged = nullptr);
  #ifdef LORIINI_MQTT
  void applyConfigFromMqtt(JsonDocument &json);
  #endif

  bool isApMode();
  bool sleepEnabled();   // Deep sleep set, with MQTT to report to

public:
  CWifiManager(CDevice *device, const std::vector<CModule*> &modules);
  void loop();

  bool isRebootNeeded() const { return rebootNeeded; }

  #ifdef LORIINI_DEEP_SLEEP
  // From the loop: everything reported, nothing to stay awake for (Configuration.h, SLEEP_*)
  bool isSleepDue();
  // Disconnects MQTT (without "offline") and turns WiFi off
  void prepareSleep();
  #endif
};

#endif
