#include "loriini/display/pages/HelpPage.h"

#include "loriini/Configuration.h"
#ifdef LORIINI_SCREEN

#include "loriini/Device.h"
#include "loriini/display/UI.h"

// 7-bit ASCII only; each line fits ~180px in its font (key: UI_FONT_LABEL, what: UI_FONT_SMALL)
static const help_section_t BASE_SECTIONS[] = {
  { "Pages", {
    { "PWR / BOOT", "next / previous page" },
    { "Swipe",      "next / previous page" },
    { "Hold BOOT, 2x tap", "open the page" },
    { "Hold PWR",   "home, from anywhere" },
  }},
  { "Inside a page", {
    { "PWR / BOOT", "next / previous, + / -" },
    { "Hold BOOT",  "select, save" },
    { "2x PWR, 2x BOOT", "back without saving" },
    { "Hold screen", "back to the pages" },
  }},
  { "Settings", {
    { "WiFi",       "hold BOOT to forget it" },
    { "Values",     "PWR/BOOT or tap < >" },
    { "Hold BOOT",  "save the value" },
    { "Web page",   "name, time zone" },
  }},
  { "Screen saver", {
    { "Idle half the time", "the screen dims" },
    { "Idle all of it",  "the screen goes dark" },
    { "Button or touch", "only wakes it up" },
    { "Set the time",    "Settings, web page" },
  }},
  { "Power", {
    { "Hold PWR 3s", "switch off (on battery)" },
    { "RST",         "restart" },
    { "BOOT + RST",  "USB flashing mode" },
    { "3 quick boots", "factory reset" },
  }},
  #ifdef LORIINI_WIFI
  { "Web setup", {
    { "Setup mode",  "join " WIFI_FALLBACK_SSID "_..." },   // Keep LORIINI_DEVICE_NAME short
    { "Password",    WIFI_FALLBACK_PASS },
    { "Then open",   "http://192.168.4.1" },
    { "Connected",   "IP in Settings > WiFi" },
  }},
  #endif
};
static const uint8_t BASE_SECTION_COUNT = sizeof(BASE_SECTIONS) / sizeof(BASE_SECTIONS[0]);
#define GADGET_SECTIONS_AT 2   // After "Pages" and "Inside a page"

CHelpPage::CHelpPage(CDevice &device, const std::vector<const help_section_t*> &gadgetSections) : CPage(device) {
  for (uint8_t i = 0; i < BASE_SECTION_COUNT; i++) {
    if (i == GADGET_SECTIONS_AT) {
      sections.insert(sections.end(), gadgetSections.begin(), gadgetSections.end());
    }
    sections.push_back(&BASE_SECTIONS[i]);
  }
}

void CHelpPage::drawCard(Arduino_GFX &gfx, int16_t x, int16_t y, int16_t w, int16_t h) {
  const int16_t cx = x + w / 2, cy = y + 66;
  gfx.fillCircle(cx, cy, 32, UI_COLOR_YELLOW);
  UI_drawCentered(gfx, "?", cy + 13, UI_FONT_LARGE, UI_COLOR_PANEL, x, w);
  UI_drawCentered(gfx, getTitle(), y + 134, UI_FONT_TITLE, UI_COLOR_TEXT, x, w);
  UI_drawCentered(gfx, "Buttons and gestures", y + 168, UI_FONT_SMALL, UI_COLOR_MUTED, x, w);
}

void CHelpPage::drawContent(Arduino_GFX &gfx) {
  const help_section_t &s = *sections[section];
  UI_drawCentered(gfx, s.title, UI_BODY_TOP + 30, UI_FONT_TITLE, UI_COLOR_YELLOW);

  const int16_t left = 30;
  for (uint8_t i = 0; i < HELP_MAX_ROWS && s.rows[i].key; i++) {
    int16_t y = UI_BODY_TOP + 58 + i * 40;
    gfx.setFont(UI_FONT_LABEL);
    gfx.setTextColor(UI_COLOR_TEXT);
    gfx.setCursor(left, y);
    gfx.print(s.rows[i].key);
    gfx.setFont(UI_FONT_SMALL);
    gfx.setTextColor(UI_COLOR_MUTED);
    gfx.setCursor(left, y + 18);
    gfx.print(s.rows[i].what);
  }

  UI_drawPageDots(gfx, UI_BODY_BOTTOM - 8, sections.size(), section);
}

PageAction CHelpPage::onButton(ButtonId id, ButtonEvent event) {
  if (int8_t dir = PAGE_step(id, event)) {
    const uint8_t count = sections.size();
    section = (section + count + dir) % count;
    return PageAction::REDRAW;
  }
  if (PAGE_isUp(id, event) || PAGE_isCancel(id, event)) {
    return PageAction::EXIT;
  }
  return PageAction::NONE;
}

#endif
