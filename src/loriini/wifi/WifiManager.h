#pragma once

#include "loriini/Configuration.h"

#ifdef LORIINI_WIFI

#include <vector>
#include <WiFi.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include <Print.h>

#include "loriini/Device.h"
#include "loriini/Module.h"

int dBmtoPercentage(int dBm);   // 0-100 from RSSI

typedef enum {
  WF_CONNECTING = 0,
  WF_LISTENING = 1
} wifi_status;

// Joins the configured network, or runs a soft AP (<LORIINI_DEVICE_NAME>_<chip id>) when there is none
// or it can't be reached, and serves the configuration web UI, JSON API and OTA updates on either. The
// modules add their own routes, status page sections and /api fields; settings come from the registry.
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

  AsyncWebServer* server;
  bool serverStarted = false;  // Routes are registered once; the server stays up across WiFi drops

  JsonDocument deviceJson;

  CDevice *device;
  const std::vector<CModule*> &modules;

  String currentIP();
  void connect();
  void listen();
  void startServer();

  void handleRoot(AsyncWebServerRequest *request);
  void handleWifi(AsyncWebServerRequest *request);
  void handleDevice(AsyncWebServerRequest *request);
  void handleFactoryReset(AsyncWebServerRequest *request);
  void handleReboot(AsyncWebServerRequest *request);
  void handleStyleCSS(AsyncWebServerRequest *request);

  void handleRestAPI_Status(AsyncWebServerRequest *request);
  void handleRestAPI_Config(AsyncWebServerRequest *request);
  void fillStatusJson(JsonDocument &json);

  void printHTMLTop(Print *p);
  void printHTMLBottom(Print *p);
  void sendError(AsyncWebServerRequest *request, const String &error);

  // Applies settings (POST /config, /wifi, /device): all valid or none, then saved; time zone changes
  // take effect right away
  bool applySettings(JsonObjectConst json, String &error);

  bool isApMode();

public:
  CWifiManager(CDevice *device, const std::vector<CModule*> &modules);
  void loop();

  bool isRebootNeeded() const { return rebootNeeded; }
};

#endif
