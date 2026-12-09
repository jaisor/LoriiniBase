#pragma once

#include "loriini/Configuration.h"

#ifdef LORIINI_SCREEN

#include <vector>
#include "loriini/display/Screen.h"
#include "loriini/display/pages/Page.h"

struct help_section_t;

// Status bar over a carousel of pages: a gadget's own (Loriini.addPage() and addPageGroup(), in the order
// added; the first is home), then Clock (unless LORIINI_NO_CLOCK_PAGE), Settings, Help. The pages of a
// group follow it as they come and go, while the page being shown stays in place.
//   Browsing: PWR click or swipe left = next page (slides in from the right), BOOT click or swipe
//             right = previous, BOOT long press or double tap = open.
//   Opened:   buttons and touches go to the page; it returns PageAction::EXIT (PWR double click at its
//             top level, by convention) to browse again. A long press on the screen leaves the page from
//             anywhere in it.
//   Anywhere: PWR long press = home, the first page.
class CHomeScreen : public CScreen {

public:
  // Takes over the pages; help sections go to the Help page
  CHomeScreen(CDevice &device, const std::vector<home_item_t> &gadgetItems, const std::vector<const help_section_t*> &help);
  ~CHomeScreen();

  const char* getName() const override { return "Home"; }
  bool update() override;
  void draw(Arduino_GFX &gfx) override;
  bool onButton(ButtonId id, ButtonEvent event) override;
  #ifdef LORIINI_TOUCH
  bool onTouch(TouchEvent event, int16_t x, int16_t y) override;
  // Double tap opens; opened pages get quick taps unless they ask for double taps
  bool wantsDoubleTap() const override { return !opened || pages[index]->wantsDoubleTap(); }
  #endif

private:
  struct entry_t {
    CPage *page;                  // A page, or
    CPageGroup *group;            // a group and its pages now
    std::vector<CPage*> pages;
    uint32_t revision;
  };
  std::vector<entry_t> entries;
  std::vector<CPage*> pages;      // The carousel, in order; owned
  uint8_t index = 0;
  bool opened = false;

  // Slide between cards
  bool sliding = false;
  int8_t slideDir = 0;          // 1 = new card enters from the right
  uint8_t slideFrom = 0;
  unsigned long tsSlide = 0;

  void syncGroups(bool force);  // Pages of the groups whose revision moved
  void open();
  void close();
  void goHome();                // PWR long press: closes the page, shows the first one
  PageAction handle(PageAction action);
  void slide(int8_t dir);
  void drawCard(Arduino_GFX &gfx, uint8_t page, int16_t dx);
};

#endif
