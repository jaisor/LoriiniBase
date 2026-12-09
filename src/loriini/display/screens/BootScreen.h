#pragma once

#include "loriini/Configuration.h"

#ifdef LORIINI_SCREEN

#include "loriini/display/Screen.h"

// Shown while setup() runs: logo, name, "Loriini family of gadgets", version and boot progress
class CBootScreen : public CScreen {

public:
  explicit CBootScreen(CDevice &device) : CScreen(device) {}

  const char* getName() const override { return "Boot"; }
  void draw(Arduino_GFX &gfx) override;
};

#endif
