#include "loriini/wifi/WebPage.h"

#ifdef LORIINI_WIFI

#include <stdarg.h>
#include <ArduinoLog.h>
#include "loriini/Heap.h"
#include "loriini/wifi/WifiManager.h"

#ifdef ESP8266
  #define WEB_PAGE_BLOCK 512
#else
  #define WEB_PAGE_BLOCK 2048
#endif

namespace {
struct json_allocator_t : ArduinoJson::Allocator {
  void* allocate(size_t size) override { return HEAP_alloc(size); }
  void deallocate(void *p) override { free(p); }
  void* reallocate(void *p, size_t size) override { return p ? realloc(p, size) : HEAP_alloc(size); }
};
}

ArduinoJson::Allocator* HEAP_jsonAllocator() {
  static json_allocator_t allocator;
  return &allocator;
}

CWebPage::CWebPage() : content(std::make_shared<content_t>()) {
}

void CWebPage::content_t::clear() {
  while (first) {
    block_t *next = first->next;
    free(first);
    first = next;
  }
  last = nullptr;
  lastLink = &first;
  length = offset = 0;
}

// A new block at the end, or nullptr (and failed) when out of memory
CWebPage::block_t* CWebPage::content_t::add(size_t capacity) {
  if (failed) return nullptr;
  if (last && !last->flash && last->capacity - last->length > 32) {
    // No more goes in the last one: give back the rest
    if (block_t *b = (block_t*)realloc(last, sizeof(block_t) + last->length)) {
      b->capacity = b->length;
      *lastLink = last = b;
    }
  }
  block_t *b = (block_t*)HEAP_alloc(sizeof(block_t) + capacity);
  if (!b) {
    clear();   // Nothing of it is sent: let the error have the memory
    failed = true;
    return nullptr;
  }
  b->next = nullptr;
  b->flash = nullptr;
  b->length = 0;
  b->capacity = capacity;
  if (last) {
    lastLink = &last->next;
  }
  *lastLink = last = b;
  return b;
}

// Takes up to size bytes off the front, freeing the blocks as they're used up
size_t CWebPage::content_t::read(uint8_t *buffer, size_t size) {
  size_t done = 0;
  while (first && done < size) {
    const size_t n = min(size - done, first->length - offset);
    if (first->flash) {
      memcpy_P(buffer + done, first->flash + offset, n);
    } else {
      memcpy(buffer + done, first->data + offset, n);
    }
    done += n;
    offset += n;
    if (offset >= first->length) {
      block_t *next = first->next;
      free(first);
      first = next;
      offset = 0;
    }
  }
  return done;
}

size_t CWebPage::write(const uint8_t *data, size_t len) {
  size_t done = 0;
  while (done < len) {
    block_t *b = content->last;
    if (!b || b->flash || b->length >= b->capacity) {
      if (!(b = content->add(WEB_PAGE_BLOCK - sizeof(block_t)))) return done;
    }
    const size_t n = min(len - done, b->capacity - b->length);
    memcpy(b->data + b->length, data + done, n);
    b->length += n;
    content->length += n;
    done += n;
  }
  return done;
}

void CWebPage::printStatic(PGM_P text) {
  if (block_t *b = content->add(0)) {
    b->flash = text;
    b->length = strlen_P(text);
    content->length += b->length;
  }
}

void CWebPage::printTemplate(PGM_P format, ...) {
  va_list args;
  va_start(args, format);
  const int len = vsnprintf_P(nullptr, 0, format, args);
  va_end(args);
  if (len <= 0) return;

  block_t *b = content->last;
  if (!b || b->flash || b->capacity - b->length <= (size_t)len) {
    if (!(b = content->add(max((size_t)len + 1, WEB_PAGE_BLOCK - sizeof(block_t))))) return;
  }
  va_start(args, format);
  vsnprintf_P(b->data + b->length, len + 1, format, args);
  va_end(args);
  b->length += len;
  content->length += len;
}

void CWebPage::send(AsyncWebServerRequest *request, const char *contentType, int code, bool cache) {
  if (content->failed) {
    Log.warningln("No memory for %s (%u bytes free)", request->url().c_str(), (unsigned)ESP.getFreeHeap());
    WEB_sendBusy(request);
    return;
  }
  std::shared_ptr<content_t> c = content;
  AsyncWebServerResponse *response = request->beginResponse(contentType, c->length,
    [c](uint8_t *buffer, size_t size, size_t) { return c->read(buffer, size); });
  response->setCode(code);
  if (!cache) {
    response->addHeader("Cache-Control", "no-store");
  }
  request->send(response);
}

#endif
