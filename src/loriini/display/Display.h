#pragma once

#include "loriini/Configuration.h"

#ifdef LORIINI_SCREEN

#include <Arduino_GFX_Library.h>
#include <functional>
#include <vector>
#include "loriini/Device.h"
#include "loriini/display/Screen.h"

#include "loriini/display/pages/Page.h"
struct help_section_t;

// The base's screens; a gadget's get the ids addScreen() returns, from COUNT up
enum class ScreenId : uint8_t {
  BOOT = 0,
  WIFI_STATUS,   // Setup mode instructions
  HOME,          // Status bar + page carousel
  COUNT
};

class CDisplay {

public:
  explicit CDisplay(CDevice &device);
  ~CDisplay();

  // Before begin() (Loriini.addPage() / addPageGroup() / addHelpSection() come here): what the home
  // screen shows besides the base's pages and help. Owned / kept / static data.
  void addPage(CPage *page);
  void addPageGroup(CPageGroup *group);
  void addHelpSection(const help_section_t *section);

  // A gadget's own full-screen view (owned); show it with show(), or map a state to it below.
  // Returns its id.
  ScreenId addScreen(CScreen *screen);
  // Overrides which screen a device state shows: gets the state and the base's choice, returns the
  // screen to show
  void setScreenForState(std::function<ScreenId(DeviceState state, ScreenId base)> mapping) { stateMapping = mapping; }

  void begin();
  void loop();

  // Device state changed: show the screen mapped to it
  void onStateChanged(DeviceState state);

  void show(ScreenId id);
  CScreen* getScreen() const { return current; }

  // Button gesture, passed to the screen that is showing
  void onButton(ButtonId id, ButtonEvent event);
  #ifdef LORIINI_TOUCH
  // Touch gesture, passed to the screen that is showing; true if it acted on it
  bool onTouch(TouchEvent event, int16_t x, int16_t y);
  bool wantsDoubleTap() const { return !current || current->wantsDoubleTap(); }
  #endif

  // Overlay drawn on top of whatever screen is showing
  void showMessage(const char *message, unsigned long durationMs);

  // Screen saver: a button is down or the screen touched. Restarts the idle time and restores the
  // brightness; true if the screen was dark, in which case the input only wakes it (the caller drops it).
  bool wake();
  bool isDark() const { return saver == SaverState::DARK; }

  bool isReady() const { return ready; }

private:
  CDevice &device;
  Arduino_DataBus *bus;
  Arduino_GFX *panel;
  #ifndef LCD_BL
  Arduino_OLED *oled = nullptr;   // The panel, which sets its own brightness (no backlight)
  #endif
  Arduino_Canvas *canvas;   // Full-screen framebuffer (in PSRAM), flushed to the panel after each draw
  bool ready;

  std::vector<CScreen*> screens;     // By ScreenId
  CScreen *current;
  std::vector<home_item_t> extraItems;
  std::vector<const help_section_t*> extraHelp;
  std::function<ScreenId(DeviceState, ScreenId)> stateMapping;

  uint8_t appliedBrightness;
  unsigned long tsLastFlush;

  // Screen saver (configuration.screenSaverSec): DIM at half the idle time, DARK at all of it
  enum class SaverState : uint8_t { AWAKE, DIM, DARK };
  SaverState saver;
  unsigned long tsActivity;      // Last button press or touch
  uint16_t appliedSaverSec;      // Changing the duration restarts the idle time

  char message[64];
  unsigned long tsMessageEnd;
  bool messageShowing;

  ScreenId screenForState(DeviceState state);
  void applyBrightness();
  SaverState saverStateFor(unsigned long idleMs) const;
  void setSaver(SaverState state);
  void render();
  void drawMessage();
};

#endif
