#pragma once

#include "loriini/Configuration.h"

#ifdef LORIINI_WIFI

#include <memory>
#include "loriini/wifi/WiFiCompat.h"
#include <ESPAsyncWebServer.h>

#ifndef ESP8266

typedef AsyncWebServer CWebServer;

#else

#define WEB_MAX_ACTIVE 2             // Requests handled at once
#define WEB_MAX_WAITING 5            // As many connections as the TCP stack has
// Free heap, and the largest block of it, to start another request beside one that's running
#define WEB_NEXT_FREE 6000
#define WEB_NEXT_FREE_BLOCK 2048

// AsyncWebServer for the ESP8266's memory. A request takes about 2KB of the main heap while it's
// answered, a browser sends up to six at once, and running out restarts the device. Here only a few
// run at a time: the other connections wait, with what they've sent, until one is done - a few hundredths
// of a second. One that hasn't sent anything (browsers open spare ones) only waits. A finished request is
// let go of right away, not at the TCP stack's next poll (500ms). loop() has to run often.
class CWebServer : public AsyncWebServer {

public:
  explicit CWebServer(uint16_t port);
  void loop();

private:
  struct waiting_t {
    AsyncClient *client;
    pbuf *data;        // Received meanwhile
  };
  waiting_t waiting[WEB_MAX_WAITING];   // In order of arrival
  uint8_t waitingCount = 0;
  std::weak_ptr<AsyncWebServerRequest> active[WEB_MAX_ACTIVE];

  bool canStart() const;
  void accept(AsyncClient *client);
  static void protectConnections();
  void start(AsyncClient *client, pbuf *data);
  void remove(uint8_t index);
};

#endif

#endif
