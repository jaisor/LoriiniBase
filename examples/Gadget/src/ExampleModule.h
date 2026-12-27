#pragma once

#include <Loriini.h>

#define EXAMPLE_HISTORY 48   // Samples kept for the graph

// The example's "hardware": samples the free heap every few seconds, as a sensor module would read
// a sensor. Shows the module hooks: settings, begin / loop, a web page of its own with a setting on it,
// the status page, /api and a route. Replace it with the gadget's own.
class CExampleModule : public CModule {

public:
  const char* getName() const override { return "Example"; }

  void addSettings(CSettings &settings) override;
  void begin(CDevice &device) override;
  void loop() override;

  #ifdef LORIINI_WIFI
  void webSetup(AsyncWebServer &server) override;
  std::vector<web_page_t> webPages() override;
  void printStatusHtml(Print &out) override;
  void statusJson(JsonObject json) override;
  #endif

  // For the page: samples in KB, oldest first
  uint8_t count() const { return n; }
  float sample(uint8_t i) const { return samples[(head + EXAMPLE_HISTORY - n + i) % EXAMPLE_HISTORY] / 1024.0f; }
  uint32_t latestKb() const { return n ? samples[(head + EXAMPLE_HISTORY - 1) % EXAMPLE_HISTORY] / 1024 : 0; }
  uint32_t lowestKb() const;
  void clear();

  // Settings (stored in NVS, on the Memory and Device web pages, in /config)
  uint16_t sampleSec = 5;
  bool graphOnCard = true;

private:
  CDevice *device = nullptr;
  uint32_t samples[EXAMPLE_HISTORY] = {};
  uint8_t head = 0;   // Next slot to write
  uint8_t n = 0;
  unsigned long tsSample = 0;
};
