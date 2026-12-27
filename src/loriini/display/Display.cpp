#include "loriini/display/Display.h"

#ifdef LORIINI_SCREEN

#include <ArduinoLog.h>
#include "loriini/BoardIO.h"
#include "loriini/display/UI.h"
#include "loriini/display/screens/BootScreen.h"
#include "loriini/display/screens/WifiScreen.h"
#include "loriini/display/screens/HomeScreen.h"
#include "loriini/display/pages/Page.h"

#define DISPLAY_MIN_FRAME_MS 33      // At most ~30 redraws per second
#define BACKLIGHT_PWM_HZ 5000
#define BACKLIGHT_PWM_BITS 10

#if PANEL_WIDTH != LCD_WIDTH
// The UI is drawn at LCD_WIDTH x LCD_HEIGHT and scaled up to the panel (bilinear), a band of rows at a
// time through internal RAM. RGB565 pixels are spread as 0b00000gggggg00000rrrrr000000bbbbb, which
// leaves room above each channel for a 5-bit weight.
#define SCALE_BAND_ROWS 16           // PANEL_HEIGHT is a multiple, and even (the AMOLED controllers
                                     // want even window edges)
#define SCALE_MASK 0x07E0F81FUL

static uint16_t scaleBand[PANEL_WIDTH * SCALE_BAND_ROWS];
static uint32_t scaleRows[2][PANEL_WIDTH];   // Two source rows, scaled across and spread
static uint16_t scaleX[PANEL_WIDTH];         // Left source column of each panel column
static uint8_t scaleXWeight[PANEL_WIDTH];    // 0-31: how much of the column right of it

static inline uint32_t spread565(uint16_t c) { return (c | ((uint32_t)c << 16)) & SCALE_MASK; }
static inline uint32_t blend565(uint32_t a, uint32_t b, uint32_t w) { return ((a * (32 - w) + b * w) >> 5) & SCALE_MASK; }

// Position of panel pixel i in the source (pixel centers aligned), in 1/32ths of a source pixel
static inline uint32_t scaleSource(uint16_t i, uint16_t sourceSize, uint16_t panelSize) {
  int32_t pos = ((int32_t)(2 * i + 1) * sourceSize * 32 / panelSize - 32) / 2;
  return pos < 0 ? 0 : pos;
}

static void scaleRow(const uint16_t *src, uint32_t *dst) {
  for (uint16_t x = 0; x < PANEL_WIDTH; x++) {
    const uint16_t sx = scaleX[x];
    const uint16_t sx1 = sx + 1 < LCD_WIDTH ? sx + 1 : sx;
    dst[x] = blend565(spread565(src[sx]), spread565(src[sx1]), scaleXWeight[x]);
  }
}

static void scaleBegin() {
  for (uint16_t x = 0; x < PANEL_WIDTH; x++) {
    const uint32_t pos = scaleSource(x, LCD_WIDTH, PANEL_WIDTH);
    scaleX[x] = min<uint32_t>(pos >> 5, LCD_WIDTH - 1);
    scaleXWeight[x] = pos & 31;
  }
}

static void scaleFlush(Arduino_Canvas *canvas, Arduino_GFX *panel) {
  const uint16_t *fb = canvas->getFramebuffer();
  int16_t rowsFor[2] = { -1, -1 };   // Source row in each of scaleRows
  for (uint16_t y0 = 0; y0 < PANEL_HEIGHT; y0 += SCALE_BAND_ROWS) {
    for (uint16_t r = 0; r < SCALE_BAND_ROWS; r++) {
      const uint32_t pos = scaleSource(y0 + r, LCD_HEIGHT, PANEL_HEIGHT);
      const int16_t sy = min<uint32_t>(pos >> 5, LCD_HEIGHT - 1);
      const int16_t sy1 = sy + 1 < LCD_HEIGHT ? sy + 1 : sy;
      const uint32_t w = pos & 31;
      // Rows move down a source row at a time: reuse the one already scaled
      if (rowsFor[0] != sy) {
        if (rowsFor[1] == sy) {
          memcpy(scaleRows[0], scaleRows[1], sizeof(scaleRows[0]));
        } else {
          scaleRow(fb + sy * LCD_WIDTH, scaleRows[0]);
        }
        rowsFor[0] = sy;
      }
      if (rowsFor[1] != sy1) {
        scaleRow(fb + sy1 * LCD_WIDTH, scaleRows[1]);
        rowsFor[1] = sy1;
      }
      uint16_t *out = scaleBand + r * PANEL_WIDTH;
      for (uint16_t x = 0; x < PANEL_WIDTH; x++) {
        const uint32_t c = blend565(scaleRows[0][x], scaleRows[1][x], w);
        out[x] = (uint16_t)(c | (c >> 16));
      }
    }
    panel->draw16bitRGBBitmap(0, y0, scaleBand, PANEL_WIDTH, SCALE_BAND_ROWS);
  }
}
#endif

#ifndef LCD_BL
// The library's AMOLED drivers switch the panel on at a high brightness, which flashes whatever is in its
// memory. These start it with brightness 0 instead (otherwise the drivers' own init sequences).
static const uint8_t CO5300_DARK_INIT[] = {
  BEGIN_WRITE,
  WRITE_COMMAND_8, CO5300_C_SLPOUT,
  END_WRITE,
  DELAY, CO5300_SLPOUT_DELAY,
  BEGIN_WRITE,
  WRITE_C8_D8, 0xFE, 0x00,
  WRITE_C8_D8, CO5300_W_SPIMODECTL, 0x80,
  WRITE_C8_D8, CO5300_W_PIXFMT, 0x55,              // 16 bits per pixel
  WRITE_C8_D8, CO5300_W_WCTRLD1, 0x20,             // Brightness control on
  WRITE_C8_D8, CO5300_W_WDBRIGHTNESSVALHBM, 0xFF,
  WRITE_C8_D8, CO5300_W_WDBRIGHTNESSVALNOR, 0x00,
  WRITE_C8_D8, CO5300_W_WCE, 0x00,                 // Sunlight mode off
  WRITE_COMMAND_8, CO5300_C_DISPON,
  END_WRITE,
  DELAY, 10
};

class CPanelCO5300 : public Arduino_CO5300 {
public:
  using Arduino_CO5300::Arduino_CO5300;
protected:
  void tftInit() override {
    _bus->sendCommand(CO5300_C_SWRESET);
    delay(CO5300_RST_DELAY);
    _bus->batchOperation(CO5300_DARK_INIT, sizeof(CO5300_DARK_INIT));
    invertDisplay(false);
  }
};

#ifdef TOUCH_I2C_ADDR_ALT   // The board that has a revision with this panel
static const uint8_t SH8601_DARK_INIT[] = {
  BEGIN_WRITE,
  WRITE_COMMAND_8, SH8601_C_SLPOUT,
  END_WRITE,
  DELAY, SH8601_SLPOUT_DELAY,
  BEGIN_WRITE,
  WRITE_COMMAND_8, SH8601_C_NORON,
  WRITE_COMMAND_8, SH8601_C_INVOFF,
  WRITE_C8_D8, SH8601_W_PIXFMT, 0x05,              // 16 bits per pixel
  WRITE_C8_D8, SH8601_W_WCTRLD1, 0x28,             // Brightness control and dimming on
  WRITE_C8_D8, SH8601_W_WDBRIGHTNESSVALNOR, 0x00,
  WRITE_C8_D8, SH8601_W_WCE, 0x00,                 // Sunlight mode off
  WRITE_COMMAND_8, SH8601_C_DISPON,
  END_WRITE,
  DELAY, 10
};

class CPanelSH8601 : public Arduino_SH8601 {
public:
  using Arduino_SH8601::Arduino_SH8601;
protected:
  void tftInit() override {
    _bus->sendCommand(SH8601_C_SWRESET);
    delay(SH8601_RST_DELAY);
    _bus->batchOperation(SH8601_DARK_INIT, sizeof(SH8601_DARK_INIT));
    invertDisplay(false);
  }
};
#endif
#endif

CDisplay::CDisplay(CDevice &device)
: device(device), bus(nullptr), panel(nullptr), canvas(nullptr), ready(false), screens((uint8_t)ScreenId::COUNT, nullptr), current(nullptr),
  appliedBrightness(0), tsLastFlush(0), saver(SaverState::AWAKE), tsActivity(0), appliedSaverSec(0),
  message{}, tsMessageEnd(0), messageShowing(false) {
}

CDisplay::~CDisplay() {
  for (CScreen *s : screens) {
    delete s;
  }
  for (home_item_t &item : extraItems) {
    delete item.page;   // Only those the home screen didn't take over (begin() failed)
  }
  delete canvas;
  delete panel;
  delete bus;
}

void CDisplay::addPage(CPage *page) {
  if (screens[(uint8_t)ScreenId::HOME]) {
    Log.errorln("Page %s added after the display started, ignored", page->getTitle());
    delete page;
    return;
  }
  extraItems.push_back({ page, nullptr });
}

void CDisplay::addPageGroup(CPageGroup *group) {
  if (screens[(uint8_t)ScreenId::HOME]) {
    Log.errorln("Page group added after the display started, ignored");
    return;
  }
  extraItems.push_back({ nullptr, group });
}

void CDisplay::addHelpSection(const help_section_t *section) {
  extraHelp.push_back(section);
}

ScreenId CDisplay::addScreen(CScreen *screen) {
  screens.push_back(screen);
  return (ScreenId)(screens.size() - 1);
}

void CDisplay::begin() {
  #ifdef LCD_BL
  // Backlight off until the first frame is drawn, so the panel's power-on noise isn't visible
  ledcAttach(LCD_BL, BACKLIGHT_PWM_HZ, BACKLIGHT_PWM_BITS);
  ledcWrite(LCD_BL, 0);

  bus = new Arduino_ESP32SPI(LCD_DC, LCD_CS, LCD_SCK, LCD_MOSI, GFX_NOT_DEFINED);
  panel = new Arduino_ST7789(bus, LCD_RST, 0 /* rotation */, true /* IPS */, LCD_WIDTH, LCD_HEIGHT,
    LCD_COL_OFFSET, LCD_ROW_OFFSET, LCD_COL_OFFSET, LCD_ROW_OFFSET);
  #else
  // AMOLED on QSPI, reset and powered by BOARD_begin() through the I/O expander. The panel controller
  // depends on the board and its revision. Dark until the first frame is drawn, like the backlight above.
  bus = new Arduino_ESP32QSPI(LCD_CS, LCD_SCK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3);
  #ifdef TOUCH_I2C_ADDR_ALT
  if (BOARD_revision() == 1) {
    oled = new CPanelSH8601(bus, GFX_NOT_DEFINED, 0 /* rotation */, PANEL_WIDTH, PANEL_HEIGHT);
  }
  #endif
  if (!oled) {
    oled = new CPanelCO5300(bus, GFX_NOT_DEFINED, 0 /* rotation */, PANEL_WIDTH, PANEL_HEIGHT,
      LCD_CO5300_COL_OFFSET, 0, 0, 0);
  }
  panel = oled;
  #endif
  // The canvas is the UI's size; it starts the panel, and on a scaled panel scaleFlush() sends it
  canvas = new Arduino_Canvas(LCD_WIDTH, LCD_HEIGHT, panel);

  if (!canvas->begin(LCD_SPI_HZ)) {
    Log.errorln("Display initialization failed (framebuffer of %i bytes, %i free PSRAM)",
      LCD_WIDTH * LCD_HEIGHT * 2, ESP.getFreePsram());
    return;
  }
  #if PANEL_WIDTH != LCD_WIDTH
  scaleBegin();
  #endif
  ready = true;
  Log.infoln("Display %ix%i initialized (UI %ix%i)", PANEL_WIDTH, PANEL_HEIGHT, LCD_WIDTH, LCD_HEIGHT);

  screens[(uint8_t)ScreenId::BOOT] = new CBootScreen(device);
  screens[(uint8_t)ScreenId::WIFI_STATUS] = new CWifiScreen(device);
  screens[(uint8_t)ScreenId::HOME] = new CHomeScreen(device, extraItems, extraHelp);
  extraItems.clear();   // The home screen owns the pages now

  show(screenForState(device.getState()));
  render();
  applyBrightness();
  tsActivity = millis();
  appliedSaverSec = configuration.screenSaverSec;
}

// Which screen each device state shows: the base's mapping, which a gadget can override
// (setScreenForState)
ScreenId CDisplay::screenForState(DeviceState state) {
  ScreenId id;
  switch (state) {
    case DeviceState::INITIALIZING:
      id = ScreenId::BOOT;
      break;
    case DeviceState::WIFI_AP_CREATED:
      id = ScreenId::WIFI_STATUS;     // How to join and configure; a long press continues to HOME
      break;
    case DeviceState::WIFI_CONNECTING:
    case DeviceState::WIFI_CONNECTED:
    case DeviceState::WIFI_OFFLINE:
    default:
      id = ScreenId::HOME;            // WiFi shows in the status bar
      break;
  }
  return stateMapping ? stateMapping(state, id) : id;
}

void CDisplay::onStateChanged(DeviceState state) {
  if (!ready) return;
  show(screenForState(state));
  // The home screen only shows WiFi as an icon, so announce the changes
  if (state == DeviceState::WIFI_CONNECTED) {
    showMessage(device.getNetworkInfo().ip, 3000);
  } else if (state == DeviceState::WIFI_OFFLINE) {
    showMessage("WiFi lost", 3000);
  }
  if (current) {
    current->invalidate();  // Same screen can look different per state
  }
}

void CDisplay::show(ScreenId id) {
  if (!ready || (size_t)id >= screens.size()) return;
  CScreen *next = screens[(uint8_t)id];
  if (!next || next == current) return;
  if (current) {
    current->onExit();
  }
  Log.verboseln("Screen: %s", next->getName());
  current = next;
  current->onEnter();
}

void CDisplay::onButton(ButtonId id, ButtonEvent event) {
  if (!ready || !current) return;
  if (current->onButton(id, event)) {
    current->invalidate();
  }
}

#ifdef LORIINI_TOUCH
bool CDisplay::onTouch(TouchEvent event, int16_t x, int16_t y) {
  if (!ready || !current) return false;
  if (current->onTouch(event, x, y)) {
    current->invalidate();
    return true;
  }
  return false;
}
#endif

void CDisplay::showMessage(const char *text, unsigned long durationMs) {
  strlcpy(message, text, sizeof(message));
  tsMessageEnd = millis() + durationMs;
  messageShowing = true;
  if (current) {
    current->invalidate();
  }
}

void CDisplay::applyBrightness() {
  appliedBrightness = configuration.screenBrightness;
  uint32_t level = appliedBrightness;
  if (saver == SaverState::DIM) {
    level = (level + 1) / 2;
  } else if (saver == SaverState::DARK) {
    level = 0;
  }
  // Perceived brightness is roughly quadratic in duty cycle (and in the AMOLED's brightness value)
  #ifdef LCD_BL
  uint32_t max = (1 << BACKLIGHT_PWM_BITS) - 1;
  uint32_t duty = level * level * max / 10000;
  ledcWrite(LCD_BL, duty);
  #else
  uint32_t value = level * level * 255 / 10000;
  oled->setBrightness(level > 0 ? max<uint32_t>(value, 1) : 0);
  #endif
}

CDisplay::SaverState CDisplay::saverStateFor(unsigned long idleMs) const {
  if (configuration.screenSaverSec == 0) return SaverState::AWAKE;
  unsigned long timeoutMs = (unsigned long)configuration.screenSaverSec * 1000;
  if (idleMs >= timeoutMs) return SaverState::DARK;
  if (idleMs >= timeoutMs / 2) return SaverState::DIM;
  return SaverState::AWAKE;
}

void CDisplay::setSaver(SaverState state) {
  const SaverState was = saver;
  saver = state;
  if (state == SaverState::DARK) {
    Log.verboseln("Screen saver: dark");
    applyBrightness();
    panel->displayOff();   // Panel sleep; its memory keeps the frame
  } else {
    if (was == SaverState::DARK) {
      Log.verboseln("Screen saver: awake");
      panel->displayOn();
      current->invalidate();
      render();            // Up to date before the backlight comes on
    } else if (state == SaverState::DIM) {
      Log.verboseln("Screen saver: dimmed");
    }
    applyBrightness();
  }
}

bool CDisplay::wake() {
  tsActivity = millis();
  if (!ready || !current || saver == SaverState::AWAKE) return false;
  const bool wasDark = saver == SaverState::DARK;
  setSaver(SaverState::AWAKE);
  return wasDark;
}

void CDisplay::loop() {
  if (!ready || !current) return;

  // Screen saver; a new duration (Settings or the web page) counts from now
  if (appliedSaverSec != configuration.screenSaverSec) {
    appliedSaverSec = configuration.screenSaverSec;
    tsActivity = millis();
  }
  const SaverState state = saverStateFor(millis() - tsActivity);
  if (state != saver) {
    setSaver(state);
  }

  // Changed from the web UI (another task); applied here so it takes effect live
  if (appliedBrightness != configuration.screenBrightness) {
    applyBrightness();
  }

  if (saver == SaverState::DARK) {
    return;   // Nothing to draw; wake() renders a fresh frame
  }

  if (messageShowing && (long)(millis() - tsMessageEnd) >= 0) {
    messageShowing = false;
    current->invalidate();
  }

  if (current->update()) {
    current->invalidate();
  }

  if (current->isDirty() && millis() - tsLastFlush >= DISPLAY_MIN_FRAME_MS) {
    render();
  }
}

void CDisplay::render() {
  if (!current) return;
  canvas->fillScreen(UI_COLOR_BG);
  canvas->setFont(nullptr);
  canvas->setTextSize(1);
  canvas->setTextWrap(false);
  current->draw(*canvas);
  if (messageShowing) {
    drawMessage();
  }
  #if PANEL_WIDTH != LCD_WIDTH
  scaleFlush(canvas, panel);
  #else
  canvas->flush();
  #endif
  current->drawn();
  tsLastFlush = millis();
}

void CDisplay::drawMessage() {
  const int16_t w = LCD_WIDTH - 2 * SCREEN_SAFE_INSET;
  const int16_t h = 56;
  const int16_t x = SCREEN_SAFE_INSET;
  const int16_t y = (LCD_HEIGHT - h) / 2;
  canvas->fillRoundRect(x, y, w, h, 10, UI_COLOR_PANEL);
  canvas->drawRoundRect(x, y, w, h, 10, UI_COLOR_ACCENT);
  UI_drawCentered(*canvas, message, y + h / 2 + 6, UI_FONT_LABEL, UI_COLOR_TEXT);
}

#endif
