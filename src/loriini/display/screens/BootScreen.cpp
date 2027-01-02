#include "loriini/display/screens/BootScreen.h"

#include "loriini/Configuration.h"
#ifdef LORIINI_SCREEN

#include "loriini/Device.h"
#include "loriini/display/LoriiniMark.h"
#include "loriini/display/UI.h"

#define BOOT_TAGLINE "Loriini family of gadgets"

void CBootScreen::draw(Arduino_GFX &gfx) {
  const int16_t cx = LCD_WIDTH / 2;

  LoriiniMark::draw(gfx, cx, 22);

  UI_drawCentered(gfx, configuration.name, 128, UI_FONT_TITLE, UI_COLOR_TEXT);
  UI_drawCentered(gfx, BOOT_TAGLINE, 154, UI_FONT_SMALL, UI_COLOR_TEXT);
  UI_drawCentered(gfx, CONFIG_getVersionShort(), 176, UI_FONT_SMALL, UI_COLOR_MUTED);

  // Progress bar
  const int16_t bw = 160, bh = 10;
  const int16_t bx = cx - bw / 2, by = 198;
  gfx.drawRoundRect(bx, by, bw, bh, bh / 2, UI_COLOR_DIVIDER);
  int16_t fill = (bw - 4) * device.getBootProgress() / 100;
  if (fill > 0) {
    gfx.fillRoundRect(bx + 2, by + 2, fill, bh - 4, (bh - 4) / 2, UI_COLOR_ACCENT);
  }

  UI_drawCentered(gfx, "Starting up", 234, UI_FONT_SMALL, UI_COLOR_MUTED);
}

#endif
