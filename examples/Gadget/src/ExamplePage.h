#pragma once

#include <Loriini.h>
#include "ExampleModule.h"

#ifdef LORIINI_SCREEN

// The example's carousel page, first in the carousel so it's home: free heap and its graph. Opened, a
// bigger graph and the lowest value; BOOT long press (OK) clears the history. Follows the button
// convention in Page.h; the Help page section for it is in main.cpp.
class CExamplePage : public CPage {

public:
  CExamplePage(CDevice &device, CExampleModule &module) : CPage(device), module(module) {}

  const char* getTitle() const override { return "Memory"; }
  void drawCard(Arduino_GFX &gfx, int16_t x, int16_t y, int16_t w, int16_t h) override;
  void drawContent(Arduino_GFX &gfx) override;
  PageAction onButton(ButtonId id, ButtonEvent event) override;

private:
  CExampleModule &module;
};

#endif
