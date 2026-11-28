#pragma once

#include "display/Screen.h"
#include "display/pages/Page.h"

#define HOME_MAX_PAGES 3   // Clock, Settings, Help - raise it when adding pages

// Status bar over a carousel of pages: Clock, Settings, Help. Add a gadget's own pages in the
// constructor, in front of the Clock page to make the first one home.
//   Browsing: PWR click or swipe left = next page (slides in from the right), BOOT click or swipe
//             right = previous, BOOT long press or double tap = open.
//   Opened:   buttons and touches go to the page; it returns PageAction::EXIT (PWR double click at its
//             top level, by convention) to browse again. A long press on the screen leaves the page from
//             anywhere in it.
//   Anywhere: PWR long press = home, the first page.
class CHomeScreen : public CScreen {

public:
  explicit CHomeScreen(CDevice &device);
  ~CHomeScreen();

  const char* getName() const override { return "Home"; }
  bool update() override;
  void draw(Arduino_GFX &gfx) override;
  bool onButton(ButtonId id, ButtonEvent event) override;
  #ifdef TOUCH
  bool onTouch(TouchEvent event, int16_t x, int16_t y) override;
  bool wantsDoubleTap() const override { return !opened; }   // Double tap opens; pages get quick taps
  #endif

private:
  CPage *pages[HOME_MAX_PAGES];   // The carousel, in order; owned
  uint8_t pageCount = 0;
  uint8_t index = 0;
  bool opened = false;

  // Slide between cards
  bool sliding = false;
  int8_t slideDir = 0;          // 1 = new card enters from the right
  uint8_t slideFrom = 0;
  unsigned long tsSlide = 0;

  void addPage(CPage *page);
  void open();
  void close();
  void goHome();                // PWR long press: closes the page, shows the first one
  PageAction handle(PageAction action);
  void slide(int8_t dir);
  void drawCard(Arduino_GFX &gfx, uint8_t page, int16_t dx);
};
