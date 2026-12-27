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

// Features: all on unless the gadget turns them off with LORIINI_NO_<feature> (in loriini_config.h, or
// as a build flag). A headless board (-D LORIINI_HEADLESS, Board.h) has no screen, touch or buzzer, and
// the buttons and battery follow the board's pins.
#ifndef LORIINI_NO_WIFI
  #define LORIINI_WIFI        // 2.4GHz WiFi, web server and OTA
#endif
#if !defined(LORIINI_NO_SCREEN) && !defined(LORIINI_HEADLESS)
  #define LORIINI_SCREEN      // On-board LCD
#endif
#if !defined(LORIINI_NO_BUZZER) && (defined(BUZZER_PIN) || defined(CODEC_I2C_ADDR))
  #define LORIINI_BUZZER      // Button sounds, on the board's passive buzzer or its speaker
  #ifndef BUZZER_PIN
    #define LORIINI_SPEAKER   // They play on the speaker, through the ES8311 codec
  #endif
#endif
#if !defined(LORIINI_NO_TOUCH) && !defined(LORIINI_HEADLESS)
  #define LORIINI_TOUCH       // Touch panel (CST816T, CST820 or FT3168)
#endif
#if defined(BOOT_BUTTON_PIN) && (defined(PWR_SYS_OUT) || defined(EXIO_PWR_BUTTON))
  #define LORIINI_BUTTONS     // BOOT and PWR buttons
#endif
#if defined(BAT_ADC_PIN) || defined(PMU_I2C_ADDR)
  #define LORIINI_BATTERY     // Battery voltage
#endif
#if defined(PWR_SYS_EN) || defined(PMU_I2C_ADDR)
  #define LORIINI_POWER_OFF   // Holding PWR switches the board off (power latch or power management IC)
#endif
#if defined(LORIINI_WIFI) && !defined(LORIINI_NO_WEB_LOGGING)
  #define LORIINI_WEB_LOGGING // Recent log lines at http://<device_ip>/log
#endif
#if defined(LORIINI_WIFI) && !defined(LORIINI_NO_MQTT)
  #define LORIINI_MQTT        // MQTT with Home Assistant discovery, off until a server is set (MQTT page)
#endif
#if defined(LORIINI_MQTT) && defined(LORIINI_HEADLESS) && !defined(LORIINI_NO_DEEP_SLEEP)
  #define LORIINI_DEEP_SLEEP  // Report over MQTT, then deep sleep (Device page); needs MQTT to report
#endif

// Name shown on screen and the web pages until it's changed there, and the setup access point's
// name (with the chip id appended)
#ifndef LORIINI_DEVICE_NAME
  #define LORIINI_DEVICE_NAME "Loriini"
#endif

// The gadget's product name, in the web pages' title and header
#ifndef LORIINI_PRODUCT_NAME
  #define LORIINI_PRODUCT_NAME "Loriini"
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
  #ifdef ESP8266
    #define WEB_LOG_MAX_SIZE 2048  // ~40KB of heap all told
  #else
    #define WEB_LOG_MAX_SIZE 8192  // Cap log buffer to 8KB to prevent heap exhaustion
  #endif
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

// Links in the Home Assistant device and the MQTT discovery's origin
#ifndef LORIINI_PROJECT_URL
  #define LORIINI_PROJECT_URL "https://github.com/jaisor/LoriiniBase"
#endif

#ifdef LORIINI_MQTT
  // Off until a server is set on the MQTT web page. Topics live under <mqttTopic>/<device id>.
  #ifndef LORIINI_MQTT_TOPIC
    #define LORIINI_MQTT_TOPIC "loriini"   // Base topic on factory reset
  #endif
  #ifndef LORIINI_MQTT_INTERVAL_SEC
    #define LORIINI_MQTT_INTERVAL_SEC 10   // Between a module's readings on factory reset
  #endif
  #define MQTT_PORT 1883
  #define MQTT_DISCOVERY_PREFIX "homeassistant"   // Home Assistant's default discovery prefix
  #define MQTT_MAX_INTERVAL_SEC 3600
  #define MQTT_BUFFER_SIZE 2048       // Largest incoming message: configuration JSON, our own discovery
#endif

// Deep sleep (LORIINI_DEEP_SLEEP): awake until everything has been published over MQTT, then asleep
// for configuration.deepSleepDurationSec, waking into a fresh boot. See CWifiManager::isSleepDue().
#define SLEEP_MIN_SEC 10
#define SLEEP_MAX_SEC 3600                 // Below the ESP8266's limit (~3.5 h)
#define SLEEP_AWAKE_AFTER_RESET_MS 60000   // After power on or a reset (not a wake), to reach the web page
#define SLEEP_WEB_HOLD_MS 120000           // Any web request keeps the device awake this long
#define SLEEP_MAX_AWAKE_MS 60000           // Not reported in this long (network or broker down): sleep anyway

#ifdef LORIINI_SCREEN
  #define SCREEN_BRIGHTNESS 80      // Backlight percent on factory reset
  #define SCREEN_MIN_BRIGHTNESS 5   // Lowest value allowed (0 would look like a dead device)
  #define SCREEN_SAFE_INSET 14      // Side margin for panels; corners are rounded (~43px radius) so keep text centered
                                    // (UI pixels, which on a scaled panel are bigger, Board.h)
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

  #ifdef LORIINI_MQTT
    char mqttServer[128];      // Blank turns MQTT off
    uint16_t mqttPort;
    char mqttUser[64];         // Blank connects anonymously
    char mqttPassword[64];
    char mqttTopic[64];        // Base topic, the device id is appended
    bool mqttDiscovery;        // Home Assistant discovery
    uint16_t mqttIntervalSec;  // Modules publish their readings every, 1..MQTT_MAX_INTERVAL_SEC
  #endif

  #ifdef LORIINI_DEEP_SLEEP
    uint16_t deepSleepDurationSec;  // 0 (stay awake) or SLEEP_MIN_SEC..SLEEP_MAX_SEC
    #ifdef ESP8266
      bool keepFlashAwake;          // Don't power the flash chip down in deep sleep, see DeepSleep8266.cpp
    #endif
  #endif
};

extern configuration_t configuration;
#ifdef LORIINI_WEB_LOGGING
  extern StringPrint logStream;
  void clearLogStream();   // Also before the first use
  void trimLogStream();
#endif

// Boot counter for the factory reset: bumps it and returns the count before this boot. Waking from
// deep sleep doesn't count (nor write to flash).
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

// Platform differences (ESP32 family / ESP8266)
String CONFIG_getChipModel();
uint8_t CONFIG_getChipRevision();
uint32_t CONFIG_getFlashChipSize();
uint32_t CONFIG_getHeapSize();
uint32_t CONFIG_getPsramSize();    // 0 without PSRAM (and on the ESP8266)
uint32_t CONFIG_getFreePsram();
bool CONFIG_wokeFromDeepSleep();   // This boot is a timer wake from deep sleep, not power on or a reset

// Deep sleep durations offered by the web page, ascending, 0 = off
extern const uint16_t SLEEP_PRESETS[];
extern const uint8_t SLEEP_PRESET_COUNT;
bool CONFIG_isValidSleep(long sec);

// Screen saver durations offered by the Settings screen and the web page, ascending, 0 = off
extern const uint16_t SCREEN_SAVER_PRESETS[];
extern const uint8_t SCREEN_SAVER_PRESET_COUNT;
bool CONFIG_isValidScreenSaver(long sec);
void CONFIG_formatDuration(uint16_t sec, char *out, size_t size);   // "Off", "30 s", "5 min", "1 h"

bool CONFIG_isTimeSynced();  // The clock holds real time, i.e. NTP has answered since boot
bool CONFIG_getLocalTime(struct tm *info);   // False until the clock is synchronized
#ifdef LORIINI_WIFI
void CONFIG_applyTimezone();  // (Re)starts NTP with configuration.ntpServer and the timezone of gmtOffset_sec
#endif
const char* CONFIG_getTzString(long gmtOffset_sec);  // POSIX TZ for a UTC offset, see Configuration.cpp

struct timezone_entry_t {
  long offset;
  const char* posix;
  const char* label;
};
extern const timezone_entry_t TIMEZONES[];
extern const int TIMEZONE_COUNT;
