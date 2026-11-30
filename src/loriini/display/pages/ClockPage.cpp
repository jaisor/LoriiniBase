#include "loriini/display/pages/ClockPage.h"

#include "loriini/Configuration.h"
#ifdef LORIINI_SCREEN

#include <time.h>
#include "loriini/display/UI.h"

// Local time, false until NTP has answered
static bool localNow(struct tm &t) {
  return CONFIG_isTimeSynced() && getLocalTime(&t, 0);
}

void CClockPage::drawCard(Arduino_GFX &gfx, int16_t x, int16_t y, int16_t w, int16_t h) {
  UI_drawLogo(gfx, x + w / 2, y + 40);

  struct tm t;
  char buf[24];
  if (localNow(t)) {
    strftime(buf, sizeof(buf), "%H:%M", &t);
    UI_drawCentered(gfx, buf, y + 112, UI_FONT_LARGE, UI_COLOR_TEXT, x, w);
    strftime(buf, sizeof(buf), "%a, %b %d", &t);
    UI_drawCentered(gfx, buf, y + 142, UI_FONT_SMALL, UI_COLOR_MUTED, x, w);
  } else {
    UI_drawCentered(gfx, "--:--", y + 112, UI_FONT_LARGE, UI_COLOR_MUTED, x, w);
    UI_drawCentered(gfx, "Set once WiFi connects", y + 142, UI_FONT_SMALL, UI_COLOR_MUTED, x, w);
  }
  UI_drawCentered(gfx, configuration.name, y + 184, UI_FONT_LABEL, UI_COLOR_ACCENT, x, w);
}

void CClockPage::drawContent(Arduino_GFX &gfx) {
  struct tm t;
  char buf[24];
  if (localNow(t)) {
    strftime(buf, sizeof(buf), "%H:%M:%S", &t);
    UI_drawCentered(gfx, buf, UI_BODY_TOP + 100, UI_FONT_LARGE, UI_COLOR_TEXT);
    strftime(buf, sizeof(buf), "%A", &t);
    UI_drawCentered(gfx, buf, UI_BODY_TOP + 136, UI_FONT_LABEL, UI_COLOR_MUTED);
    strftime(buf, sizeof(buf), "%B %d, %Y", &t);
    UI_drawCentered(gfx, buf, UI_BODY_TOP + 160, UI_FONT_SMALL, UI_COLOR_MUTED);
  } else {
    UI_drawCentered(gfx, "--:--:--", UI_BODY_TOP + 100, UI_FONT_LARGE, UI_COLOR_MUTED);
    UI_drawCentered(gfx, "The clock is set from the", UI_BODY_TOP + 136, UI_FONT_SMALL, UI_COLOR_MUTED);
    UI_drawCentered(gfx, "internet over WiFi", UI_BODY_TOP + 156, UI_FONT_SMALL, UI_COLOR_MUTED);
  }
}

bool CClockPage::update() {
  if (!opened) return false;
  time_t now = time(nullptr);
  if (now != shown) {
    shown = now;
    return true;
  }
  return false;
}

PageAction CClockPage::onButton(ButtonId id, ButtonEvent event) {
  if (PAGE_isUp(id, event) || PAGE_isCancel(id, event)) {
    return PageAction::EXIT;
  }
  return PageAction::NONE;
}

#endif
