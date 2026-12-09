#pragma once

#include <vector>
#include "loriini/Configuration.h"
#include "loriini/Settings.h"
#include "loriini/Device.h"
#include "loriini/Module.h"

class CPage;
class CPageGroup;
struct help_section_t;
class CWifiManager;

// The base, as one object: the global `Loriini`. A gadget's main.cpp registers what it adds, then
// starts it, and runs its loop:
//
//   void setup() {
//     Loriini.addModule(new CSensors());                     // hardware / logic, its settings (Module.h)
//     Loriini.addPage(new CSensorPage(Loriini.device()));    // carousel pages, in front of Clock
//     Loriini.addHelpSection(&SENSOR_HELP);                  // Help page sections
//     Loriini.settings().addInt(...);                        // persisted settings (Settings.h)
//     Loriini.begin();
//   }
//   void loop() { Loriini.loop(); }
//
// Registering is quick (nothing slow before begin()): on battery the board only stays powered once
// the power latch is set, which device() and begin() do first.
class CLoriini {

public:
  // Kept for the life of the firmware (never deleted). Its settings are registered right away;
  // begin() starts the modules in the order added.
  void addModule(CModule *module);

  #ifdef LORIINI_SCREEN
  // Carousel pages, in the order added, in front of the base's Clock, Settings and Help (so the
  // first one added is home). Owned.
  void addPage(CPage *page);
  // Pages that come and go (Page.h), in their place among the pages added. Kept for the life of the
  // firmware; the pages it makes are owned by the home screen.
  void addPageGroup(CPageGroup *group);
  // Help page sections, after the base's "Pages" and "Inside a page". Static data, not copied.
  void addHelpSection(const help_section_t *section);
  #endif

  // Persisted settings; the base's are already registered
  CSettings& settings() { return CONFIG_settings(); }

  // The board: state, buttons, display, buzzer, battery. Created on first use (and latches power).
  CDevice& device();

  const std::vector<CModule*>& getModules() const { return modules; }

  // Logging, factory reset check, settings, the board, the modules, then WiFi
  void begin();
  // From the sketch's loop(); includes a short delay
  void loop();

private:
  CDevice *dev = nullptr;
  CWifiManager *wifi = nullptr;
  std::vector<CModule*> modules;
  unsigned long tsSmoothBoot = 0;
  bool smoothBoot = false;
  bool started = false;
};

extern CLoriini Loriini;
