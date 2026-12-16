#pragma once

#include "loriini/Configuration.h"

#ifdef LORIINI_WIFI

#include <memory>
#include <Print.h>

class AsyncWebServerRequest;

// A web response put together piece by piece: print to it, then send(). Use it rather than
// AsyncResponseStream, which needs one contiguous buffer for all of it (twice, while growing) and cuts
// the response short when there isn't one - the ESP8266 seldom has. This keeps the text in small blocks,
// each freed as soon as it's sent, and refers to fixed text in flash instead of copying it. When memory
// runs out all the same, send() answers 503 ("try again") rather than half a page.
//
//   CWebPage page;
//   page.printTemplate(htmlSomething, value);   // PROGMEM printf template
//   page.printStatic(htmlScript);               // PROGMEM text as is: takes no RAM
//   page.send(request, "text/html; charset=UTF-8");
class CWebPage : public Print {

public:
  CWebPage();

  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t *data, size_t len) override;
  using Print::write;

  void printStatic(PGM_P text);                  // Text that stays put: PROGMEM or a string literal
  void printTemplate(PGM_P format, ...);         // printf with the format in flash, straight into a block

  void send(AsyncWebServerRequest *request, const char *contentType, int code = 200, bool cache = true);

private:
  struct block_t {
    block_t *next;
    PGM_P flash;      // The text, or nullptr when it's in data[]
    size_t length;
    size_t capacity;  // Of data[]
    char data[];
  };
  // Outlives the page: the server reads it as the connection takes more
  struct content_t {
    block_t *first = nullptr, *last = nullptr;
    block_t **lastLink = &first;   // What points to last
    size_t length = 0;
    size_t offset = 0;             // Read from first
    bool failed = false;           // Out of memory
    ~content_t() { clear(); }
    void clear();
    block_t* add(size_t capacity);
    size_t read(uint8_t *buffer, size_t size);
  };
  std::shared_ptr<content_t> content;
};

#endif
