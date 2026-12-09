#include "loriini/display/screens/HomeScreen.h"

#include "loriini/Configuration.h"
#ifdef LORIINI_SCREEN

#include <algorithm>
#include <ArduinoLog.h>
#include "loriini/Device.h"
#include "loriini/display/UI.h"
#include "loriini/display/pages/ClockPage.h"
#include "loriini/display/pages/SettingsPage.h"
#include "loriini/display/pages/HelpPage.h"

#define SLIDE_MS 240

// Card box in the carousel, with the page dots under it
#define CARD_X  SCREEN_SAFE_INSET
#define CARD_Y  UI_CONTENT_TOP
#define CARD_W  (LCD_WIDTH - 2 * SCREEN_SAFE_INSET)
#define CARD_H  208
#define DOTS_Y  (CARD_Y + CARD_H + 13)

CHomeScreen::CHomeScreen(CDevice &device, const std::vector<home_item_t> &gadgetItems,
    const std::vector<const help_section_t*> &help)
: CScreen(device) {
  for (const home_item_t &item : gadgetItems) {
    entries.push_back({ item.page, item.group, {}, 0 });
  }
  #ifndef LORIINI_NO_CLOCK_PAGE
  entries.push_back({ new CClockPage(device), nullptr, {}, 0 });
  #endif
  entries.push_back({ new CSettingsPage(device), nullptr, {}, 0 });
  entries.push_back({ new CHelpPage(device, help), nullptr, {}, 0 });
  syncGroups(true);
}

CHomeScreen::~CHomeScreen() {
  for (CPage *p : pages) {
    delete p;
  }
}

void CHomeScreen::syncGroups(bool force) {
  bool changed = force;
  for (const entry_t &e : entries) {
    changed |= e.group && e.group->getRevision() != e.revision;
  }
  if (!changed) return;

  CPage *shown = pages.empty() ? nullptr : pages[index];
  std::vector<CPage*> dropped;
  pages.clear();
  for (entry_t &e : entries) {
    if (!e.group) {
      pages.push_back(e.page);
      continue;
    }
    if (force || e.group->getRevision() != e.revision) {
      e.revision = e.group->getRevision();
      std::vector<CPage*> next;
      e.group->getPages(e.pages, next);
      for (CPage *p : e.pages) {
        if (std::find(next.begin(), next.end(), p) == next.end()) dropped.push_back(p);
      }
      e.pages = next;
    }
    pages.insert(pages.end(), e.pages.begin(), e.pages.end());
  }

  // Stay on the page that was showing; if it went away, show the first one
  index = 0;
  for (uint8_t i = 0; i < pages.size(); i++) {
    if (pages[i] == shown) {
      index = i;
      break;
    }
  }
  if (opened && pages[index] != shown) {
    shown->onClose();   // Its page is gone
    opened = false;
  }
  sliding = false;
  for (CPage *p : dropped) {
    Log.verboseln("Home: page %s dropped", p->getTitle());
    delete p;
  }
  invalidate();
}

bool CHomeScreen::update() {
  syncGroups(false);
  bool redraw = CScreen::update();
  if (sliding) {
    if (millis() - tsSlide >= SLIDE_MS) {
      sliding = false;
    }
    redraw = true;  // Every frame of the slide, and once more at rest
  }
  return pages[index]->update() || redraw;
}

void CHomeScreen::open() {
  sliding = false;
  opened = true;
  pages[index]->onOpen();
}

void CHomeScreen::close() {
  pages[index]->onClose();
  opened = false;
}

void CHomeScreen::slide(int8_t dir) {
  slideFrom = index;
  const uint8_t count = pages.size();
  index = (index + count + dir) % count;
  slideDir = dir;
  sliding = true;
  tsSlide = millis();
  Log.verboseln("Home: page %s", pages[index]->getTitle());
}

void CHomeScreen::goHome() {
  if (opened) {
    close();   // Drops an unsaved edit
  }
  sliding = false;
  index = 0;
  Log.verboseln("Home: page %s", pages[index]->getTitle());
}

PageAction CHomeScreen::handle(PageAction action) {
  if (action == PageAction::EXIT) {
    close();
  }
  return action;
}

bool CHomeScreen::onButton(ButtonId id, ButtonEvent event) {
  if (PAGE_isHome(id, event)) {
    goHome();
    return true;
  }

  if (opened) {
    return handle(pages[index]->onButton(id, event)) != PageAction::NONE;
  }

  if (int8_t dir = PAGE_step(id, event)) {
    slide(dir);
    return true;
  }
  if (PAGE_isOk(id, event)) {
    open();
    return true;
  }
  return false;
}

#ifdef LORIINI_TOUCH
bool CHomeScreen::onTouch(TouchEvent event, int16_t x, int16_t y) {
  if (opened) {
    // Long press leaves the page from wherever it is (submenus included)
    if (event == TouchEvent::LONG_PRESS) {
      close();
      return true;
    }
    return handle(pages[index]->onTouch(event, x, y)) != PageAction::NONE;
  }
  if (event == TouchEvent::DOUBLE_TAP) {
    open();
    return true;
  }
  // Content follows the finger: swiping left pulls in the next card from the right
  if (event == TouchEvent::SWIPE_LEFT) {
    slide(1);
    return true;
  }
  if (event == TouchEvent::SWIPE_RIGHT) {
    slide(-1);
    return true;
  }
  return false;
}
#endif

void CHomeScreen::drawCard(Arduino_GFX &gfx, uint8_t page, int16_t dx) {
  const int16_t x = CARD_X + dx;
  gfx.fillRoundRect(x, CARD_Y, CARD_W, CARD_H, 18, UI_COLOR_PANEL);
  pages[page]->drawCard(gfx, x, CARD_Y, CARD_W, CARD_H);
}

void CHomeScreen::draw(Arduino_GFX &gfx) {
  if (opened) {
    if (!pages[index]->isFullScreen()) {
      UI_drawStatusBar(gfx, device);
    }
    pages[index]->drawContent(gfx);
    return;
  }

  UI_drawStatusBar(gfx, device);

  if (sliding) {
    // Ease out: fast start, settles into place
    float t = min(1.0f, (millis() - tsSlide) / (float)SLIDE_MS);
    float e = 1 - (1 - t) * (1 - t) * (1 - t);
    int16_t travel = LCD_WIDTH;
    drawCard(gfx, slideFrom, -slideDir * travel * e);
    drawCard(gfx, index, slideDir * travel * (1 - e));
  } else {
    drawCard(gfx, index, 0);
  }

  UI_drawPageDots(gfx, DOTS_Y, pages.size(), index);
}

#endif
