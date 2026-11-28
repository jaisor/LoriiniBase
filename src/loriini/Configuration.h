#pragma once

// A gadget's compile-time options go in include/loriini_config.h of the gadget project (the library's
// build script puts that directory on the library's include path too, so both see the same options).
// Everything it leaves out gets the defaults below. See examples/Gadget/include/loriini_config.h.
#if __has_include("loriini_config.h")
  #include "loriini_config.h"
#endif

#include <Arduino.h>
#include <functional>
#include <ArduinoLog.h>
#include <StreamUtils.h>

#include "loriini/Board.h"

// Features: all on unless the gadget turns them off with LORIINI_NO_<feature>
#ifndef LORIINI_NO_WIFI
  #define LORIINI_WIFI        // 2.4GHz WiFi, web server and OTA
#endif
#ifndef LORIINI_NO_SCREEN
  #define LORIINI_SCREEN      // On-board LCD
#endif
#ifndef LORIINI_NO_BUZZER
  #define LORIINI_BUZZER      // On-board passive buzzer, button sounds
#endif
#ifndef LORIINI_NO_TOUCH
  #define LORIINI_TOUCH       // CST816T touch panel
#endif
#if defined(LORIINI_WIFI) && !defined(LORIINI_NO_WEB_LOGGING)
  #define LORIINI_WEB_LOGGING // Recent log lines at http://<device_ip>/log
#endif

// Name shown on screen and the web pages until it's changed there, and the setup access point's
// name (with the chip id appended)
#ifndef LORIINI_DEVICE_NAME
  #define LORIINI_DEVICE_NAME "Loriini"
#endif

// NVS namespace the settings are stored in (at most 15 characters). Give each gadget its own, so
// flashing a different gadget onto a board doesn't pick up the previous one's settings.
#ifndef LORIINI_SETTINGS_NAMESPACE
  #define LORIINI_SETTINGS_NAMESPACE "loriini"
#endif

// Logging: DISABLE_LOGGING (ArduinoLog's own switch) must be seen by every file, so set it as a
// build flag (-D DISABLE_LOGGING) rather than in loriini_config.h
#ifndef DISABLE_LOGGING
  #ifndef LORIINI_LOG_LEVEL
    #define LORIINI_LOG_LEVEL LOG_LEVEL_VERBOSE
  #endif
#endif

#ifdef LORIINI_WEB_LOGGING
  #ifndef LORIINI_WEB_LOG_LEVEL
    #define LORIINI_WEB_LOG_LEVEL LOG_LEVEL_VERBOSE
  #endif
  #define WEB_LOG_MAX_SIZE 8192  // Cap log buffer to 8KB to prevent heap exhaustion
#endif

#define SERIAL_MONITOR_BAUD 115200  // Native USB CDC ignores it, kept for a UART bridge

#define FACTORY_RESET_BOOTS 3              // Boots in a row that fail to reach FACTORY_RESET_CLEAR_TIMER_MS
#define FACTORY_RESET_CLEAR_TIMER_MS 2000  // Clear factory reset counter when elapsed, considered smooth boot

#ifdef LORIINI_WIFI
  // If unable to connect, it will create a soft access point
  #define WIFI_FALLBACK_SSID LORIINI_DEVICE_NAME  // device chip id will be suffixed
  #ifndef LORIINI_AP_PASSWORD
    #define LORIINI_AP_PASSWORD "password123"     // At least 8 characters
  #endif
  #define WIFI_FALLBACK_PASS LORIINI_AP_PASSWORD
  #define WIFI_DEFAULT_POWER 78          // WIFI_POWER_19_5dBm, see CWifiManager::connect()

  #define NTP_SERVER "pool.ntp.org"
  #define NTP_GMT_OFFSET_SEC 0  // GMT (default on factory reset)

  #define WEB_SERVER_PORT 80
#endif

#ifdef LORIINI_SCREEN
  #define SCREEN_BRIGHTNESS 80      // Backlight percent on factory reset
  #define SCREEN_MIN_BRIGHTNESS 5   // Lowest value allowed (0 would look like a dead device)
  #define SCREEN_SAFE_INSET 14      // Side margin for panels; corners are rounded (~43px radius) so keep text centered
#endif

#define BUZZER_VOLUME 50            // Percent on factory reset, 0 mutes

// Screen saver: without a button press or touch for this long the screen goes dark, dimming to half
// brightness halfway there. 0 turns it off.
#define SCREEN_SAVER_SEC 300        // On factory reset
#define SCREEN_SAVER_MIN_SEC 10
#define SCREEN_SAVER_MAX_SEC 3600

// The base's settings, in RAM. Stored in NVS by the settings registry (Settings.h), which also
// defaults, validates, exports and imports them - the layout here can change freely.
struct configuration_t {

  #ifdef LORIINI_WIFI
    char wifiSsid[33];
    char wifiPassword[64];
    int8_t wifiPower;

    // ntp
    char ntpServer[128];
    long gmtOffset_sec;
  #endif

  char name[128];

  uint8_t screenBrightness;  // Backlight percent, SCREEN_MIN_BRIGHTNESS..100
  uint8_t buzzerVolume;      // Button sounds, 0 (off) - 100
  uint16_t screenSaverSec;   // 0 (never) or SCREEN_SAVER_MIN_SEC..SCREEN_SAVER_MAX_SEC
};

extern configuration_t configuration;
#ifdef LORIINI_WEB_LOGGING
  extern StringPrint logStream;
  void trimLogStream();
#endif

// Boot counter for the factory reset: bumps it and returns the count before this boot
uint8_t CONFIG_initAndCheckFactoryReset();
void CONFIG_clearFactoryReset();

void CONFIG_load();   // Every registered setting, base and gadget
void CONFIG_save();
void CONFIG_wipe();   // Factory reset: erases all settings

// Firmware version: SEMVER from the environment at build time, else dev.<timestamp>; and the version
// of this library (library.json)
const char* CONFIG_getVersion();       // With the build time
const char* CONFIG_getVersionShort();
const char* CONFIG_getBaseVersion();

uint32_t CONFIG_getDeviceId();
unsigned long CONFIG_getUpTime();

String CONFIG_getChipModel();
uint8_t CONFIG_getChipRevision();
uint32_t CONFIG_getFlashChipSize();

// Screen saver durations offered by the Settings screen and the web page, ascending, 0 = off
extern const uint16_t SCREEN_SAVER_PRESETS[];
extern const uint8_t SCREEN_SAVER_PRESET_COUNT;
bool CONFIG_isValidScreenSaver(long sec);
void CONFIG_formatDuration(uint16_t sec, char *out, size_t size);   // "Off", "30 s", "5 min", "1 h"

bool CONFIG_isTimeSynced();  // The clock holds real time, i.e. NTP has answered since boot
const char* CONFIG_getTzString(long gmtOffset_sec);  // POSIX TZ for a UTC offset, see Configuration.cpp

struct timezone_entry_t {
  long offset;
  const char* posix;
  const char* label;
};
extern const timezone_entry_t TIMEZONES[];
extern const int TIMEZONE_COUNT;
