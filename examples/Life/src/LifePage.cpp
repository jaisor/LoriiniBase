#include "LifePage.h"

#ifdef LORIINI_SCREEN

#include <esp_random.h>

#define SETTLE_EVERY 64          // Generations between population samples (8 samples: ~500 generations)
#define SETTLE_SPREAD_PERCENT 2  // Population staying within this of its peak counts as settled
#define HUE_PER_AGE 2            // Degrees a cell's color moves per generation it survives ...
#define AGE_SPAN 120             // ... for this many generations, then it keeps its color
#define HUE_DRIFT 1              // Degrees the whole gradient moves per generation

// Card: the middle of the board in a window, the title and the generation under it
#define CARD_INSET 10
#define CARD_BOARD_H 136

// h in degrees, s and v 0-255
static uint16_t hsv565(uint16_t h, uint8_t s, uint8_t v) {
  h %= 360;
  const uint8_t region = h / 60;
  const uint16_t f = (h % 60) * 255 / 60;
  const uint8_t p = v * (255 - s) / 255;
  const uint8_t q = v * (255 - s * f / 255) / 255;
  const uint8_t t = v * (255 - s * (255 - f) / 255) / 255;
  switch (region) {
    case 0:  return RGB565(v, t, p);
    case 1:  return RGB565(q, v, p);
    case 2:  return RGB565(p, v, t);
    case 3:  return RGB565(p, q, v);
    case 4:  return RGB565(t, p, v);
    default: return RGB565(v, p, q);
  }
}

CLifePage::~CLifePage() {
  free(cells[0]);
  free(cells[1]);
}

void CLifePage::addSettings(CSettings &settings) {
  settings.group("\xF0\x9F\xA7\xAC Life");   // DNA emoji: the fieldset on the Device page
  settings.addInt("lifeSpeed", "Speed", &speed, 1, 30, 15, "Generations per second (the screen shows up to ~30)")
    .unitLabel("per second");
  settings.addInt("lifeDensity", "Density", &density, 5, 80, 30, "Cells alive in a new game").slider("%");
  settings.addBool("lifeRestart", "Restart when settled", &autoRestart, true,
    "Start a new game when the board dies out or stops changing");
}

bool CLifePage::allocate() {
  const size_t size = (size_t)W * H;
  for (uint8_t i = 0; i < 2; i++) {
    cells[i] = (uint8_t *)ps_malloc(size);     // 67KB each: PSRAM, the internal RAM is for WiFi and friends
    if (!cells[i]) cells[i] = (uint8_t *)malloc(size);
  }
  if (!cells[0] || !cells[1]) {
    Log.errorln("Life: no memory for a %ix%i board", W, H);
    free(cells[0]);
    free(cells[1]);
    cells[0] = cells[1] = nullptr;
    failed = true;
    return false;
  }
  return true;
}

void CLifePage::newGame() {
  uint8_t *board = cells[current];
  const uint32_t threshold = (uint32_t)density * 256 / 100;   // A random byte below it = alive
  uint32_t bits = 0;
  population = 0;
  for (int32_t i = 0; i < (int32_t)W * H; i++) {
    if ((i & 3) == 0) bits = esp_random();
    const bool alive = (bits & 0xFF) < threshold;
    bits >>= 8;
    board[i] = alive ? 1 : 0;
    population += alive;
  }
  generation = 0;
  sampleCount = 0;
  tsStep = millis();
  buildPalette();
  Log.infoln("Life: new game, %i cells", population);
}

void CLifePage::buildPalette() {
  palette[0] = 0;   // Dead: black
  const uint16_t base = (generation * HUE_DRIFT) % 360;
  for (uint16_t age = 1; age < 256; age++) {
    const uint16_t a = min<uint16_t>(age, AGE_SPAN);
    // Newborns bright, the old a little darker, and the hue moving along with the age
    palette[age] = hsv565(base + a * HUE_PER_AGE, 255, 255 - a * 80 / AGE_SPAN);
  }
}

void CLifePage::step() {
  const uint8_t *board = cells[current];
  uint8_t *next = cells[current ^ 1];
  uint32_t alive = 0;

  for (int16_t y = 0; y < H; y++) {
    const uint8_t *up = board + (size_t)((y + H - 1) % H) * W;
    const uint8_t *row = board + (size_t)y * W;
    const uint8_t *down = board + (size_t)((y + 1) % H) * W;
    uint8_t *out = next + (size_t)y * W;

    // Live cells in each column of the three rows; a cell's neighbors are then the three columns
    // around it, less itself
    for (int16_t x = 0; x < W; x++) {
      columns[x] = (up[x] != 0) + (row[x] != 0) + (down[x] != 0);
    }
    for (int16_t x = 0; x < W; x++) {
      const uint8_t left = columns[x == 0 ? W - 1 : x - 1];
      const uint8_t right = columns[x == W - 1 ? 0 : x + 1];
      const uint8_t age = row[x];
      const uint8_t n = left + columns[x] + right - (age != 0);
      uint8_t born;
      if (age) {
        born = (n == 2 || n == 3) ? (age < 255 ? age + 1 : 255) : 0;   // Survives, older
      } else {
        born = n == 3 ? 1 : 0;
      }
      out[x] = born;
      alive += born != 0;
    }
  }

  current ^= 1;
  generation++;
  population = alive;
  buildPalette();
}

// Died out, or the population has stayed within a narrow band for the last ~500 generations (still
// lifes, blinkers and the odd glider)
bool CLifePage::settled() {
  if (population == 0) return true;
  if (generation % SETTLE_EVERY) return false;
  if (sampleCount < SETTLE_SAMPLES) {
    samples[sampleCount++] = population;
  } else {
    memmove(samples, samples + 1, (SETTLE_SAMPLES - 1) * sizeof(samples[0]));
    samples[SETTLE_SAMPLES - 1] = population;
  }
  if (sampleCount < SETTLE_SAMPLES) return false;
  uint32_t lo = samples[0], hi = samples[0];
  for (uint8_t i = 1; i < SETTLE_SAMPLES; i++) {
    lo = min(lo, samples[i]);
    hi = max(hi, samples[i]);
  }
  return hi - lo <= max<uint32_t>(4, hi * SETTLE_SPREAD_PERCENT / 100);
}

bool CLifePage::update() {
  if (failed) return false;
  if (!cells[0]) {
    // First shown: set up the board here rather than at boot, so nothing slow runs before begin()
    if (!allocate()) return true;
    newGame();
    return true;
  }
  if (millis() - tsStep < 1000UL / max<uint8_t>(speed, 1)) return false;
  tsStep = millis();
  const uint32_t t0 = micros();
  step();
  if (generation % 512 == 0) {
    // How long a generation takes on the board (the loop also runs the buttons, touch and display)
    Log.verboseln("Life: generation %i, %i cells, step %i us", generation, population, micros() - t0);
  }
  if (autoRestart && settled()) {
    Log.infoln("Life: settled after %i generations", generation);
    newGame();
  }
  return true;
}

void CLifePage::drawBoard(Arduino_GFX &gfx, int16_t x, int16_t y, int16_t sx, int16_t sy, int16_t w, int16_t h) {
  const uint8_t *board = cells[current];
  for (int16_t r = 0; r < h; r++) {
    const uint8_t *row = board + (size_t)(sy + r) * W + sx;
    for (int16_t c = 0; c < w; c++) {
      line[c] = palette[row[c]];
    }
    gfx.draw16bitRGBBitmap(x, y + r, line, w, 1);   // Clipped to the screen by the canvas
  }
}

void CLifePage::drawCard(Arduino_GFX &gfx, int16_t x, int16_t y, int16_t w, int16_t h) {
  const int16_t bw = w - 2 * CARD_INSET;
  if (cells[0]) {
    drawBoard(gfx, x + CARD_INSET, y + CARD_INSET, (W - bw) / 2, (H - CARD_BOARD_H) / 2, bw, CARD_BOARD_H);
  } else if (failed) {
    UI_drawCentered(gfx, "Not enough memory", y + 80, UI_FONT_SMALL, UI_COLOR_RED, x, w);
  }
  UI_drawCentered(gfx, getTitle(), y + 172, UI_FONT_TITLE, UI_COLOR_TEXT, x, w);
  char text[32];
  snprintf(text, sizeof(text), "Generation %lu", (unsigned long)generation);
  UI_drawCentered(gfx, text, y + 196, UI_FONT_SMALL, UI_COLOR_MUTED, x, w);
}

void CLifePage::drawContent(Arduino_GFX &gfx) {
  if (!cells[0]) {
    UI_drawCentered(gfx, failed ? "Not enough memory" : "", LCD_HEIGHT / 2, UI_FONT_SMALL, UI_COLOR_RED);
    return;
  }
  drawBoard(gfx, 0, 0, 0, 0, W, H);
}

PageAction CLifePage::onButton(ButtonId id, ButtonEvent event) {
  // BOOT double click is cancel / up by the page convention; here it starts a new game
  if (id == ButtonId::BOOT && event == ButtonEvent::DOUBLE_CLICK) {
    if (cells[0]) {
      newGame();
      device.showMessage("New game", 800);
    }
    return PageAction::REDRAW;
  }
  if (PAGE_isUp(id, event)) {
    return PageAction::EXIT;
  }
  return PageAction::NONE;
}

#ifdef LORIINI_TOUCH
PageAction CLifePage::onTouch(TouchEvent event, int16_t x, int16_t y) {
  if (event == TouchEvent::DOUBLE_TAP && cells[0]) {
    newGame();
    device.showMessage("New game", 800);
    return PageAction::REDRAW;
  }
  return PageAction::NONE;
}
#endif

#endif
