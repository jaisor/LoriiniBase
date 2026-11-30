#include "ExamplePage.h"

#ifdef LORIINI_SCREEN

// The module's samples, for UI_drawGraph()
#define GRAPH_VALUES [this](uint8_t i) { return module.sample(i); }
#define GRAPH_MIN_SPAN 8.0f   // KB: keeps small wobbles flat

void CExamplePage::drawCard(Arduino_GFX &gfx, int16_t x, int16_t y, int16_t w, int16_t h) {
  // Draw relative to the card's box: it slides partly off-screen in the carousel
  UI_drawCentered(gfx, "Free heap", y + 34, UI_FONT_LABEL, UI_COLOR_MUTED, x, w);
  char value[12];
  snprintf(value, sizeof(value), "%u", (unsigned)module.latestKb());
  UI_drawValue(gfx, x + w / 2, y + 80, value, "KB", UI_FONT_LARGE, UI_FONT_LABEL, UI_COLOR_TEXT);
  if (module.graphOnCard) {
    UI_drawGraph(gfx, x + 16, y + 100, w - 32, 84, module.count(), EXAMPLE_HISTORY, GRAPH_VALUES,
      GRAPH_MIN_SPAN, UI_COLOR_ACCENT);
  }
}

void CExamplePage::drawContent(Arduino_GFX &gfx) {
  char value[12];
  snprintf(value, sizeof(value), "%u", (unsigned)module.latestKb());
  UI_drawValue(gfx, LCD_WIDTH / 2, UI_BODY_TOP + 44, value, "KB", UI_FONT_LARGE, UI_FONT_LABEL, UI_COLOR_TEXT);

  UI_drawGraph(gfx, SCREEN_SAFE_INSET + 4, UI_BODY_TOP + 60, LCD_WIDTH - 2 * (SCREEN_SAFE_INSET + 4), 110,
    module.count(), EXAMPLE_HISTORY, GRAPH_VALUES, GRAPH_MIN_SPAN, UI_COLOR_ACCENT);

  char line[40];
  snprintf(line, sizeof(line), "Lowest %u KB", (unsigned)module.lowestKb());
  UI_drawCentered(gfx, line, UI_BODY_TOP + 196, UI_FONT_SMALL, UI_COLOR_MUTED);
  snprintf(line, sizeof(line), "Every %u s", (unsigned)module.sampleSec);
  UI_drawCentered(gfx, line, UI_BODY_TOP + 216, UI_FONT_SMALL, UI_COLOR_MUTED);
}

PageAction CExamplePage::onButton(ButtonId id, ButtonEvent event) {
  if (PAGE_isOk(id, event)) {
    module.clear();
    device.showMessage("Cleared", 1000);
    return PageAction::REDRAW;
  }
  if (PAGE_isUp(id, event) || PAGE_isCancel(id, event)) {
    return PageAction::EXIT;
  }
  return PageAction::NONE;
}

#endif
