#include "loriini/wifi/WebServer.h"

#if defined(LORIINI_WIFI) && defined(ESP8266)

#include <ArduinoLog.h>
#include <lwip/pbuf.h>
#include <lwip/priv/tcp_priv.h>

namespace {
// What AsyncClient keeps protected: its connection, and that it's to be closed at the next poll
struct client_access_t : AsyncClient {
  static tcp_pcb* pcb(AsyncClient *c) { return c->*&client_access_t::_pcb; }
  static bool isClosing(AsyncClient *c) { return c->*&client_access_t::_close_pcb; }
  static std::shared_ptr<ACErrorTracker> tracker(AsyncClient *c) { return (c->*&client_access_t::getACErrorTracker)(); }
};
}

CWebServer::CWebServer(uint16_t port) : AsyncWebServer(port) {
  _server.onClient([](void *self, AsyncClient *client) {
    if (client) {
      static_cast<CWebServer*>(self)->accept(client);
    }
  }, this);
}

bool CWebServer::canStart() const {
  uint8_t running = 0;
  for (auto &a : active) {
    if (!a.expired()) running++;
  }
  return !running || (running < WEB_MAX_ACTIVE && ESP.getFreeHeap() >= WEB_NEXT_FREE
    && ESP.getMaxFreeBlockSize() >= WEB_NEXT_FREE_BLOCK);
}

void CWebServer::accept(AsyncClient *client) {
  client->setRxTimeout(3);   // As AsyncWebServer does
  if (waitingCount >= WEB_MAX_WAITING) {
    client->abort();
    delete client;
    return;
  }
  waiting[waitingCount++] = { client, nullptr };
  client->onPacket([this](void*, AsyncClient *c, pbuf *pb) {
    for (uint8_t i = 0; i < waitingCount; i++) {
      if (waiting[i].client != c) continue;
      if (waiting[i].data) {
        pbuf_cat(waiting[i].data, pb);
      } else {
        waiting[i].data = pb;
      }
      return;
    }
    pbuf_free(pb);
  });
  client->onDisconnect([this](void*, AsyncClient *c) {   // Gave up waiting
    for (uint8_t i = 0; i < waitingCount; i++) {
      if (waiting[i].client != c) continue;
      if (waiting[i].data) {
        pbuf_free(waiting[i].data);
      }
      remove(i);
      break;
    }
    delete c;
  });
}

void CWebServer::remove(uint8_t index) {
  waitingCount--;
  for (uint8_t i = index; i < waitingCount; i++) {
    waiting[i] = waiting[i + 1];
  }
}

void CWebServer::start(AsyncClient *client, pbuf *data) {
  client->onPacket(nullptr);
  client->onDisconnect(nullptr);
  std::shared_ptr<AsyncWebServerRequest> request = AsyncWebServerRequest::create(this, client);   // Owns the client
  if (!request) {
    pbuf_free(data);
    client->abort();
    delete client;
    return;
  }
  for (auto &a : active) {
    if (a.expired()) {
      a = request;
      break;
    }
  }
  // As if it arrived now: parses the request, acknowledges and frees the data
  std::shared_ptr<ACErrorTracker> tracker = client_access_t::tracker(client);
  client->_recv(tracker, client_access_t::pcb(client), data, ERR_OK);
}

// The TCP stack has 5 connections, MQTT's included. With all in use it closes one of a lower priority
// for a new one, and the clients set theirs to the lowest: a page's requests would reset each other, or
// MQTT. At the normal priority the new one is ignored instead, and the browser tries again by itself.
void CWebServer::protectConnections() {
  for (tcp_pcb *pcb = tcp_active_pcbs; pcb; pcb = pcb->next) {
    if (pcb->prio < TCP_PRIO_NORMAL) {
      tcp_setprio(pcb, TCP_PRIO_NORMAL);
    }
  }
}

void CWebServer::loop() {
  protectConnections();
  for (auto &a : active) {
    std::shared_ptr<AsyncWebServerRequest> request = a.lock();
    if (request && request->client() && client_access_t::isClosing(request->client())) {
      request->client()->close(true);
    }
    request.reset();
    if (a.expired()) {
      a.reset();   // Frees what's left of it
    }
  }
  for (uint8_t i = 0; i < waitingCount && canStart();) {
    const waiting_t next = waiting[i];
    if (!next.data) {
      i++;   // Nothing asked yet
      continue;
    }
    remove(i);
    start(next.client, next.data);
  }
}

#endif
