// Conway's Game of Life on Loriini Base: one cell per pixel, colored by age on a drifting HSV
// gradient. It's the first page of the carousel (home); open it to run it full screen, double tap
// or double click BOOT for a new game. Speed, density and auto restart are on the Device web page.
#include <Arduino.h>
#include <Loriini.h>

#ifndef LORIINI_SCREEN
  #error "The Life example needs the screen (LORIINI_NO_SCREEN is set)"
#endif

#include "LifePage.h"

// Its section on the Help page (7-bit ASCII, each line under ~180px)
static const help_section_t LIFE_HELP = { "Life", {
  { "Hold BOOT, 2x tap",   "watch it full screen" },
  { "2x tap, 2x BOOT",     "start a new game" },
  { "2x PWR, hold screen", "back to the pages" },
  { "Web page",            "speed, density" },
}};

void setup() {
  CLifePage *life = new CLifePage(Loriini.device());
  life->addSettings(Loriini.settings());   // Before begin(), which loads them
  Loriini.addPage(life);                    // First page = home
  Loriini.addHelpSection(&LIFE_HELP);
  Loriini.begin();
}

void loop() {
  Loriini.loop();
}
