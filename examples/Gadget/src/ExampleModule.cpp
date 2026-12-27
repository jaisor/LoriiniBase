#include "ExampleModule.h"

#ifdef LORIINI_WIFI
  #include <ESPAsyncWebServer.h>
#endif

void CExampleModule::addSettings(CSettings &settings) {
  settings.group("\xF0\x9F\xA7\xAA Example");   // test tube emoji: the fieldset on the Device page
  settings.addBool("exGraphOnCard", "Graph on the card", &graphOnCard, true, "Show the graph in the page carousel");

  settings.page("memory");   // From here on: on the module's own page (webPages()) instead
  settings.group("Sampling");
  settings.addInt("exSampleSec", "Sample interval", &sampleSec, 1, 600, 5, "Seconds between free heap samples")
    .unitLabel("seconds");
}

void CExampleModule::begin(CDevice &device) {
  this->device = &device;
  tsSample = millis() - (unsigned long)sampleSec * 1000;   // First sample right away
  Log.infoln("Example module started, sampling every %i s", sampleSec);
}

void CExampleModule::loop() {
  // sampleSec may change any time (web page), so it's read here rather than cached
  if (millis() - tsSample < (unsigned long)sampleSec * 1000) return;
  tsSample = millis();

  samples[head] = ESP.getFreeHeap();
  head = (head + 1) % EXAMPLE_HISTORY;
  if (n < EXAMPLE_HISTORY) n++;
  device->dataChanged();   // Screens showing it redraw
}

uint32_t CExampleModule::lowestKb() const {
  uint32_t low = UINT32_MAX;
  for (uint8_t i = 0; i < n; i++) {
    low = min(low, samples[i]);
  }
  return n ? low / 1024 : 0;
}

void CExampleModule::clear() {
  n = 0;
  head = 0;
  tsSample = millis() - (unsigned long)sampleSec * 1000;
  device->dataChanged();
}

#ifdef LORIINI_WIFI
// The web handlers run on the web server's task; reading a few numbers is fine, but anything that
// drives hardware belongs in loop()

void CExampleModule::webSetup(AsyncWebServer &server) {
  server.on("/example", HTTP_GET, [this](AsyncWebServerRequest *request) {
    JsonDocument json;
    JsonArray history = json["heap_kb"].to<JsonArray>();
    for (uint8_t i = 0; i < count(); i++) {
      history.add(serialized(String(sample(i), 1)));
    }
    json["sample_sec"] = sampleSec;
    AsyncResponseStream *response = request->beginResponseStream("application/json; charset=UTF-8", 1024);
    serializeJson(json, *response);
    request->send(response);
  });
}

// Shown at /memory and in the menu; the base adds the header, the title and the settings form
std::vector<web_page_t> CExampleModule::webPages() {
  return {
    { "memory", "Memory \xF0\x9F\xA7\xAA", [this](CWebPage &page) {
      page.printf("<p>Free heap <kbd>%u KB</kbd>, lowest <kbd>%u KB</kbd> of the last %u samples</p>\n",
        (unsigned)latestKb(), (unsigned)lowestKb(), (unsigned)count());
    } },
  };
}

void CExampleModule::printStatusHtml(Print &out) {
  out.printf(R"=====(
      <fieldset>
        <legend><strong>&#x1F9EA; Example</strong></legend>
        <label>Free heap <kbd>%u KB</kbd> lowest <kbd>%u KB</kbd></label>
        <br/>
        <label>Samples <kbd>%u</kbd> every <kbd>%u s</kbd> (<a href="example">/example</a>)</label>
      </fieldset>
)=====", (unsigned)latestKb(), (unsigned)lowestKb(), (unsigned)count(), (unsigned)sampleSec);
}

void CExampleModule::statusJson(JsonObject json) {
  JsonObject example = json["example"].to<JsonObject>();
  example["heap_kb"] = latestKb();
  example["heap_lowest_kb"] = lowestKb();
}
#endif
