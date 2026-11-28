// A gadget on Loriini Base: the base runs the board, WiFi, web UI, settings and the screen; the
// gadget registers what it adds, then starts it. Replace the example module and page with the
// gadget's own (see README.md).

#include <Arduino.h>
#include <Loriini.h>

#include "ExampleModule.h"
#include "ExamplePage.h"

#ifdef LORIINI_SCREEN
// The example page's section on the Help page (7-bit ASCII, each line under ~180px)
static const help_section_t EXAMPLE_HELP = { "Memory", {
  { "Memory page", "free heap over time" },
  { "Hold BOOT",   "clear the history" },
  { "Web page",    "sample interval" },
}};
#endif

void setup() {
  // Nothing slow before Loriini.begin(): on battery the board stays on only once it latches power
  CExampleModule *example = new CExampleModule();
  Loriini.addModule(example);     // Also registers its settings

  #ifdef LORIINI_SCREEN
  Loriini.addPage(new CExamplePage(Loriini.device(), *example));   // First page = home
  Loriini.addHelpSection(&EXAMPLE_HELP);
  #endif

  Loriini.begin();
}

void loop() {
  Loriini.loop();
}
