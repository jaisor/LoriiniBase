#include <Arduino.h>
#include <ArduinoLog.h>

#if !defined(ESP32) && !defined(ESP8266)
  #error This code is intended to run on the ESP32 or ESP8266 platform! Please check your Tools->Board setting.
#endif

#include "loriini/App.h"
#ifdef LORIINI_SCREEN
  #include "loriini/display/Display.h"
#endif
#ifdef LORIINI_WIFI
  #include "loriini/wifi/WifiManager.h"
#endif

CLoriini Loriini;

CDevice& CLoriini::device() {
  if (!dev) {
    // Before anything slow: on battery the board only stays powered once this latches
    CDevice::initHardware();
    dev = new CDevice();
  }
  return *dev;
}

void CLoriini::addModule(CModule *module) {
  if (started) {
    Log.errorln("Module %s added after Loriini.begin(), ignored", module->getName());
    return;
  }
  modules.push_back(module);
  if (settings().getPage()) {
    settings().page(nullptr);   // The module before left it on a page of its own
  }
  module->addSettings(settings());
}

#ifdef LORIINI_SCREEN
void CLoriini::addPage(CPage *page) {
  device().getDisplay()->addPage(page);
}

void CLoriini::addPageGroup(CPageGroup *group) {
  device().getDisplay()->addPageGroup(group);
}

void CLoriini::addHelpSection(const help_section_t *section) {
  device().getDisplay()->addHelpSection(section);
}
#endif

void CLoriini::begin() {
  if (started) return;
  started = true;
  CDevice::initHardware();

  #ifndef DISABLE_LOGGING
  Serial.begin(SERIAL_MONITOR_BAUD);
  // Bounded wait. With USB CDC, Serial only becomes true once a terminal attaches, so an unbounded
  // `while (!Serial)` would stop setup() from reaching loop() - where the factory reset counter is
  // cleared, so three headless boots in that state would wipe the stored configuration.
  unsigned long tsSerial = millis();
  while (!Serial && millis() - tsSerial < 2000) { delay(10); }
  Log.begin(LORIINI_LOG_LEVEL, &Serial);
  Log.infoln(F("\n\nInitializing..."));
    #ifdef LORIINI_WEB_LOGGING
    clearLogStream();
    Log.addHandler(&logStream);
    Log.infoln(F("Initializing web log..."));
    #endif
  #elif defined(LORIINI_WEB_LOGGING)
    clearLogStream();
    Log.begin(LORIINI_WEB_LOG_LEVEL, &logStream);
    Log.infoln(F("Initializing web log..."));
  #endif

  if (CONFIG_initAndCheckFactoryReset() >= FACTORY_RESET_BOOTS) {
    Log.warningln("Factory reset conditions met!");
    CONFIG_wipe();
  }

  tsSmoothBoot = millis();
  smoothBoot = false;

  CONFIG_load();

  CDevice &d = device();
  d.begin();
  d.setBootProgress(30);

  for (size_t i = 0; i < modules.size(); i++) {
    Log.infoln("Module %s", modules[i]->getName());
    modules[i]->begin(d);
    d.setBootProgress(30 + 30 * (i + 1) / modules.size());
  }

  #ifdef LORIINI_WIFI
  wifi = new CWifiManager(&d, modules);
  #endif
  d.setBootProgress(100);

  Log.noticeln("Setup completed!");
}

void CLoriini::loop() {
  if (!started) return;

  if (!smoothBoot && millis() - tsSmoothBoot > FACTORY_RESET_CLEAR_TIMER_MS) {
    smoothBoot = true;
    CONFIG_clearFactoryReset();
    Log.noticeln("Device booted smoothly!");
  }

  dev->loop();
  #ifdef LORIINI_WIFI
  wifi->loop();
  #endif
  for (CModule *m : modules) {
    m->loop();
  }

  #ifdef LORIINI_WEB_LOGGING
  trimLogStream();
  #endif

  #ifdef LORIINI_WIFI
  if (wifi->isRebootNeeded()) {
    return;
  }
  #endif

  #ifdef LORIINI_DEEP_SLEEP
  // Not before a smooth boot: sleeping sooner would count towards a factory reset
  if (smoothBoot && wifi->isSleepDue()) {
    wifi->prepareSleep();
    for (CModule *m : modules) {
      m->powerDown();
    }
    dev->deepSleep(configuration.deepSleepDurationSec);
  }
  #endif

  delay(5);
  yield();
}
