#pragma once

#include <Loriini.h>

#ifdef LORIINI_SCREEN

// Conway's Game of Life, one cell per pixel over the whole 240x280 screen (the edges wrap around).
// A live cell's color comes from an HSV gradient over its age, and the whole gradient drifts in hue
// as the generations pass.
//
// In the carousel the card shows the middle of the board, running. Opened (BOOT long press or double
// tap, as any page) it runs full screen, without the status bar. Double tap or BOOT double click starts
// a new game; PWR double click, a long press on the screen or PWR hold go back to the pages. With
// "Restart when settled" on, a board that has died out or settled down starts over by itself.
class CLifePage : public CPage {

public:
  explicit CLifePage(CDevice &device) : CPage(device) {}
  ~CLifePage();

  // Speed, density and auto restart, on the Device web page and in /config
  void addSettings(CSettings &settings);

  const char* getTitle() const override { return "Life"; }
  void drawCard(Arduino_GFX &gfx, int16_t x, int16_t y, int16_t w, int16_t h) override;

  bool isFullScreen() const override { return true; }
  void drawContent(Arduino_GFX &gfx) override;
  PageAction onButton(ButtonId id, ButtonEvent event) override;
  #ifdef LORIINI_TOUCH
  PageAction onTouch(TouchEvent event, int16_t x, int16_t y) override;
  bool wantsDoubleTap() const override { return true; }
  #endif

  bool update() override;   // Steps the game; polled while the card shows or the page is open

  // Settings
  uint8_t speed = 15;        // Generations per second
  uint8_t density = 30;      // Percent of cells alive in a new game
  bool autoRestart = true;

private:
  static const int16_t W = LCD_WIDTH;
  static const int16_t H = LCD_HEIGHT;

  uint8_t *cells[2] = {};    // Age of each cell (0 = dead, saturates at 255), current and next; PSRAM
  uint8_t current = 0;
  bool failed = false;       // Couldn't allocate the board

  uint32_t generation = 0;
  uint32_t population = 0;
  unsigned long tsStep = 0;

  // Population every SETTLE_EVERY generations, to notice a board that stopped changing
  static const uint8_t SETTLE_SAMPLES = 8;
  uint32_t samples[SETTLE_SAMPLES] = {};
  uint8_t sampleCount = 0;

  uint8_t columns[W];        // Live cells in each column of three rows, for the neighbor counts
  uint16_t palette[256];     // RGB565 by age, rebuilt every generation
  uint16_t line[W];          // One row of pixels on its way to the canvas

  bool allocate();
  void newGame();
  void step();
  bool settled();
  void buildPalette();
  // Board rows [sy, sy + h) and columns [sx, sx + w) drawn at x, y
  void drawBoard(Arduino_GFX &gfx, int16_t x, int16_t y, int16_t sx, int16_t sy, int16_t w, int16_t h);
};

#endif
