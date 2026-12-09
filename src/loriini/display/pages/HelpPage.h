#pragma once

#include "loriini/Configuration.h"

#ifdef LORIINI_SCREEN

#include <vector>
#include "loriini/display/pages/Page.h"

#define HELP_MAX_ROWS 4

struct help_row_t {
  const char *key;    // Button or gesture, in UI_FONT_LABEL
  const char *what;   // What it does, in UI_FONT_SMALL
};

// One screen of the Help page: a title and up to HELP_MAX_ROWS rows. 7-bit ASCII only, and each line
// must fit ~180px in its font (rows start at x=30 and the corners are rounded). A gadget adds its own
// with Loriini.addHelpSection(&section) - static data, it isn't copied:
//   static const help_section_t SENSOR_HELP = { "Sensors", {
//     { "PWR / BOOT", "next / previous sensor" },
//     { "Hold BOOT",  "reset min / max" },
//   }};
struct help_section_t {
  const char *title;
  help_row_t rows[HELP_MAX_ROWS];
};

// How to use the buttons, touch and the pages, in sections: PWR / BOOT click step through
// them, PWR double click leaves. Keep it in step with what the pages actually do. A gadget's
// sections come after "Pages" and "Inside a page".
class CHelpPage : public CPage {

public:
  CHelpPage(CDevice &device, const std::vector<const help_section_t*> &gadgetSections);

  const char* getTitle() const override { return "Help"; }
  void drawCard(Arduino_GFX &gfx, int16_t x, int16_t y, int16_t w, int16_t h) override;

  void onOpen() override { section = 0; }
  void drawContent(Arduino_GFX &gfx) override;
  PageAction onButton(ButtonId id, ButtonEvent event) override;

private:
  std::vector<const help_section_t*> sections;
  uint8_t section = 0;
};

#endif
