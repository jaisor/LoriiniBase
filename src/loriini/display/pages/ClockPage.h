#pragma once

#include "loriini/Configuration.h"

#ifdef LORIINI_SCREEN

#include "loriini/display/pages/Page.h"

// The first page of the carousel and "home" (PWR long press): the logo, the time and the date (once NTP
// has answered), the device name. Opened, the time with seconds. A gadget built on this base puts its
// own pages in front of it, or replaces it (see CHomeScreen).
class CClockPage : public CPage {

public:
  explicit CClockPage(CDevice &device) : CPage(device) {}

  const char* getTitle() const override { return "Clock"; }
  void drawCard(Arduino_GFX &gfx, int16_t x, int16_t y, int16_t w, int16_t h) override;
  void drawContent(Arduino_GFX &gfx) override;
  PageAction onButton(ButtonId id, ButtonEvent event) override;
  void onOpen() override { opened = true; }
  void onClose() override { opened = false; }
  bool update() override;   // Every second while opened (the screen redraws each minute anyway)

private:
  bool opened = false;
  time_t shown = 0;
};

#endif
