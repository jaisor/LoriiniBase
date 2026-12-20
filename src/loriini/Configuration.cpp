#include <Arduino.h>
#include <time.h>
#ifdef ESP8266
  #include <user_interface.h>
#else
  #include <esp_system.h>
#endif
#include "loriini/Configuration.h"
#include "loriini/Settings.h"
#include "loriini/Heap.h"

configuration_t configuration;

#define FACTORY_RESET_KEY "_boots"   // In the settings namespace; keys starting with '_' aren't settings

#ifdef LORIINI_WEB_LOGGING
  StringPrint logStream;

  // Room for all of it at once, in the ESP8266's second heap if there is one (it stays in the heap it
  // starts in), so it doesn't move around the main heap as it grows
  static void startLogStream(const String &text) {
    heap_iram_t iram;
    String s;
    #ifdef ESP8266
    s.reserve(WEB_LOG_MAX_SIZE + 256);
    #endif
    s += text;
    logStream.str(std::move(s));
  }

  void clearLogStream() {
    startLogStream("");
  }

  void trimLogStream() {
    if (logStream.str().length() > WEB_LOG_MAX_SIZE) {
      // Keep only the most recent half of the buffer
      heap_iram_t iram;
      startLogStream(logStream.str().substring(logStream.str().length() - WEB_LOG_MAX_SIZE / 2));
    }
  }
#endif

// --- The base's settings

#ifdef LORIINI_WIFI
static bool timezoneChoice(uint8_t i, long &value, String &label) {
  if (i >= TIMEZONE_COUNT) return false;
  value = TIMEZONES[i].offset;
  label = TIMEZONES[i].label;
  return true;
}

// Transmit power steps (WiFi.setTxPower() values, a quarter dBm each)
static const setting_choice_t WIFI_POWERS[] = {
  {78, "19.5 dBm (max)"}, {76, "19 dBm"}, {74, "18.5 dBm"}, {68, "17 dBm"}, {60, "15 dBm"}, {52, "13 dBm"},
  {44, "11 dBm"}, {34, "8.5 dBm"}, {28, "7 dBm"}, {20, "5 dBm"}, {8, "2 dBm"}, {-4, "-1 dBm (min)"}
};
#endif

#ifdef LORIINI_MQTT
// Base topic: no wildcards, spaces or empty levels at either end
static bool validTopic(const char *v, String &error) {
  const size_t len = strlen(v);
  if (strpbrk(v, "#+ ") || (len && (v[0] == '/' || v[len - 1] == '/'))) {
    error = "can't have # + or spaces, or start or end with /";
    return false;
  }
  return true;
}
#endif

#ifdef LORIINI_DEEP_SLEEP
static bool sleepChoice(uint8_t i, long &value, String &label) {
  if (i >= SLEEP_PRESET_COUNT) return false;
  value = SLEEP_PRESETS[i];
  char buf[16];
  CONFIG_formatDuration(value, buf, sizeof(buf));
  label = buf;
  return true;
}
#endif

#ifdef LORIINI_SCREEN
static bool screenSaverChoice(uint8_t i, long &value, String &label) {
  if (i >= SCREEN_SAVER_PRESET_COUNT) return false;
  value = SCREEN_SAVER_PRESETS[i];
  char buf[16];
  CONFIG_formatDuration(value, buf, sizeof(buf));
  label = buf;
  return true;
}
#endif

static void registerBaseSettings(CSettings &s) {
  s.group("\xF0\x9F\x93\x9F Device");   // pager emoji
  s.addText("name", "Device name", configuration.name, sizeof(configuration.name), LORIINI_DEVICE_NAME, nullptr, 1);

  #ifdef LORIINI_WIFI
  s.group("\xF0\x9F\x95\x92 Time");     // clock emoji
  s.addChoice("gmtOffset_sec", "Timezone", &configuration.gmtOffset_sec, timezoneChoice, NTP_GMT_OFFSET_SEC, nullptr,
    [](long v) { return v >= -12 * 3600 && v <= 14 * 3600; });
  s.addText("ntpServer", "Time server", configuration.ntpServer, sizeof(configuration.ntpServer), NTP_SERVER,
    "NTP server the clock is set from", 1);
  #endif

  #ifdef LORIINI_SCREEN
  s.group("\xF0\x9F\x96\xA5\xEF\xB8\x8F Screen");  // desktop computer emoji
  s.addInt("screenBrightness", "Screen brightness", &configuration.screenBrightness, SCREEN_MIN_BRIGHTNESS, 100,
    SCREEN_BRIGHTNESS).slider("%");
  s.addChoice("screenSaverSec", "Screen saver", &configuration.screenSaverSec, screenSaverChoice, SCREEN_SAVER_SEC,
    "Without a button press or touch for this long the screen goes dark, dimming to half brightness halfway "
    "there. The press or touch that wakes it does nothing else.", CONFIG_isValidScreenSaver);
  #endif

  #ifdef LORIINI_BUZZER
  s.group("\xF0\x9F\x94\x8A Sound");    // speaker emoji
  s.addInt("buzzerVolume", "Button sounds volume", &configuration.buzzerVolume, 0, 100, BUZZER_VOLUME,
    "0 turns button sounds off").slider("%");
  #endif

  #ifdef LORIINI_DEEP_SLEEP
  s.group("\xF0\x9F\x92\xA4 Deep sleep");   // zzz emoji
  s.addChoice("deepSleepDurationSec", "Deep sleep", &configuration.deepSleepDurationSec, sleepChoice, 0,
    "Saves battery: once everything has been published over MQTT the device sleeps this long, then wakes, "
    "measures and publishes again. Needs an MQTT server (MQTT page): without one the device stays awake. "
    "Asleep, this page can't be reached: the device stays awake for a minute after power on or reset, and "
    "for two minutes after any page is opened. To turn sleep off without catching it awake, publish "
    "{\"deepSleepDurationSec\":0} (retained) to the config topic (MQTT page), or factory reset it."
    #ifdef ESP8266
    " Waking needs GPIO16 (D0) wired to RST."
    #endif
    , CONFIG_isValidSleep);
  #ifdef ESP8266
  s.addBool("keepFlashAwake", "Keep the flash chip on in deep sleep", &configuration.keepFlashAwake, true,
    "Many boards never wake up if it's powered down. Turning this off saves some microamps on those that do.");
  #endif
  #endif

  #ifdef LORIINI_MQTT
  // On the MQTT page, which saves them without a reboot; the password is never exported
  s.group("\xF0\x9F\x93\xA1 MQTT");   // satellite antenna emoji
  s.addText("mqttServer", "MQTT server", configuration.mqttServer, sizeof(configuration.mqttServer), "",
    "e.g. homeassistant.local - blank turns MQTT off").hidden();
  s.addInt("mqttPort", "Port", &configuration.mqttPort, 1, 65535, MQTT_PORT).hidden();
  s.addText("mqttUser", "Username", configuration.mqttUser, sizeof(configuration.mqttUser), "",
    "Blank connects anonymously").hidden();
  s.addText("mqttPassword", "Password", configuration.mqttPassword, sizeof(configuration.mqttPassword), "")
    .secret().hidden();
  s.addText("mqttTopic", "Base topic", configuration.mqttTopic, sizeof(configuration.mqttTopic), LORIINI_MQTT_TOPIC,
    "The device id is appended to keep devices apart", 1, validTopic).hidden();
  s.addBool("mqttDiscovery", "Home Assistant discovery", &configuration.mqttDiscovery, true,
    "Adds the device to Home Assistant, with an entity per value it publishes").hidden();
  s.addInt("mqttIntervalSec", "Publish interval", &configuration.mqttIntervalSec, 1, MQTT_MAX_INTERVAL_SEC,
    LORIINI_MQTT_INTERVAL_SEC, "Seconds; each value sent is the average of the readings since the last one")
    .unitLabel("seconds").hidden();
  #endif

  #ifdef LORIINI_WIFI
  // Set on the WiFi page, so not on the Device page; the password is never exported
  s.group(nullptr);
  s.addText("wifiSsid", "Network", configuration.wifiSsid, sizeof(configuration.wifiSsid), "").hidden();
  s.addText("wifiPassword", "Password", configuration.wifiPassword, sizeof(configuration.wifiPassword), "", nullptr, 0,
    [](const char *v, String &error) {
      if (!*v || strlen(v) >= 8) return true;
      error = "must be empty (open network) or 8 to 63 characters";
      return false;
    }).secret().hidden();
  s.addChoice("wifiPower", "WiFi power", &configuration.wifiPower, WIFI_POWERS, WIFI_DEFAULT_POWER,
    "Transmit power; lower it if the device is close to the access point").hidden();
  #endif
}

CSettings& CONFIG_settings() {
  static CSettings *settings = nullptr;
  if (!settings) {
    settings = new CSettings();
    registerBaseSettings(*settings);   // First, so they lead the Device page and the JSON
  }
  return *settings;
}

uint8_t CONFIG_initAndCheckFactoryReset() {
  uint8_t resetCounter = CONFIG_settings().getByte(FACTORY_RESET_KEY, 0);
  Log.noticeln("Factory reset counter: %i", resetCounter);
  if (CONFIG_wokeFromDeepSleep()) {
    // A sleeping device boots every few minutes: a flash write each time would wear it out
    Log.noticeln("Woke from deep sleep");
    return 0;
  }
  CONFIG_settings().putByte(FACTORY_RESET_KEY, resetCounter + 1);
  return resetCounter;
}

void CONFIG_clearFactoryReset() {
  if (CONFIG_settings().getByte(FACTORY_RESET_KEY, 0) == 0) return;   // No flash write on every boot
  CONFIG_settings().putByte(FACTORY_RESET_KEY, 0);
}

void CONFIG_load() {
  CONFIG_settings().load();
  Log.noticeln("Device name: %s", configuration.name);
  Log.noticeln("Version: %s (Loriini Base %s)", CONFIG_getVersion(), CONFIG_getBaseVersion());
}

void CONFIG_save() {
  CONFIG_settings().save();
}

void CONFIG_wipe() {
  CONFIG_settings().wipe();
}

// The last three bytes of the MAC address
uint32_t CONFIG_getDeviceId() {
#ifdef ESP8266
  return ESP.getChipId();
#else
  uint32_t chipId = 0;
  for (int i = 0; i < 17; i = i + 8) {
    chipId |= ((ESP.getEfuseMac() >> (40 - i)) & 0xff) << i;
  }
  return chipId;
#endif
}

String CONFIG_getChipModel() {
#ifdef ESP8266
  return "ESP8266";
#else
  return ESP.getChipModel();
#endif
}

uint8_t CONFIG_getChipRevision() {
#ifdef ESP8266
  return 0;
#else
  return ESP.getChipRevision();
#endif
}

uint32_t CONFIG_getFlashChipSize() {
#ifdef ESP8266
  return ESP.getFlashChipRealSize();
#else
  return ESP.getFlashChipSize();
#endif
}

uint32_t CONFIG_getHeapSize() {
#ifdef ESP8266
  return 80 * 1024;   // DRAM; the SDK keeps part of it
#else
  return ESP.getHeapSize();
#endif
}

uint32_t CONFIG_getPsramSize() {
#ifdef ESP8266
  return 0;
#else
  return ESP.getPsramSize();
#endif
}

uint32_t CONFIG_getFreePsram() {
#ifdef ESP8266
  return 0;
#else
  return ESP.getFreePsram();
#endif
}

bool CONFIG_wokeFromDeepSleep() {
#ifdef ESP8266
  return ESP.getResetInfoPtr()->reason == REASON_DEEP_SLEEP_AWAKE;
#else
  return esp_reset_reason() == ESP_RST_DEEPSLEEP;
#endif
}

const uint16_t SLEEP_PRESETS[] = { 0, 30, 60, 120, 300, 600, 900, 1800, 3600 };
const uint8_t SLEEP_PRESET_COUNT = sizeof(SLEEP_PRESETS) / sizeof(SLEEP_PRESETS[0]);

bool CONFIG_isValidSleep(long sec) {
  return sec == 0 || (sec >= SLEEP_MIN_SEC && sec <= SLEEP_MAX_SEC);
}

static unsigned long tMillisUp = millis();
unsigned long CONFIG_getUpTime() {
  return millis() - tMillisUp;
}

const uint16_t SCREEN_SAVER_PRESETS[] = { 0, 15, 30, 60, 120, 300, 600, 900, 1800, 3600 };
const uint8_t SCREEN_SAVER_PRESET_COUNT = sizeof(SCREEN_SAVER_PRESETS) / sizeof(SCREEN_SAVER_PRESETS[0]);

bool CONFIG_isValidScreenSaver(long sec) {
  return sec == 0 || (sec >= SCREEN_SAVER_MIN_SEC && sec <= SCREEN_SAVER_MAX_SEC);
}

void CONFIG_formatDuration(uint16_t sec, char *out, size_t size) {
  if (sec == 0) {
    strlcpy(out, "Off", size);
  } else if (sec % 3600 == 0) {
    snprintf(out, size, "%u h", sec / 3600);
  } else if (sec % 60 == 0) {
    snprintf(out, size, "%u min", sec / 60);
  } else {
    snprintf(out, size, "%u s", sec);
  }
}

bool CONFIG_isTimeSynced() {
  // The clock starts at the epoch; anything after late 2023 came from an NTP answer
  return time(nullptr) > 1700000000;
}

bool CONFIG_getLocalTime(struct tm *info) {
  if (!CONFIG_isTimeSynced()) return false;
  time_t now = time(nullptr);
  localtime_r(&now, info);
  return true;
}

#ifdef LORIINI_WIFI
void CONFIG_applyTimezone() {
  const char *tz = CONFIG_getTzString(configuration.gmtOffset_sec);
#ifdef ESP8266
  configTime(tz, configuration.ntpServer);
#else
  configTzTime(tz, configuration.ntpServer);
#endif
}
#endif

// { gmtOffset_sec, POSIX TZ string, human-readable label }
const timezone_entry_t TIMEZONES[] = {
  { -43200, "UTC12",                              "(UTC-12:00) Baker Island" },
  { -39600, "SST11",                              "(UTC-11:00) American Samoa" },
  { -36000, "HST10",                              "(UTC-10:00) Hawaii" },
  { -32400, "AKST9AKDT,M3.2.0,M11.1.0",           "(UTC-09:00) Alaska" },
  { -28800, "PST8PDT,M3.2.0,M11.1.0",             "(UTC-08:00) Pacific Time (US & Canada)" },
  { -25200, "MST7MDT,M3.2.0,M11.1.0",             "(UTC-07:00) Mountain Time (US & Canada)" },
  { -21600, "CST6CDT,M3.2.0,M11.1.0",             "(UTC-06:00) Central Time (US & Canada)" },
  { -18000, "EST5EDT,M3.2.0,M11.1.0",             "(UTC-05:00) Eastern Time (US & Canada)" },
  { -14400, "AST4ADT,M3.2.0,M11.1.0",             "(UTC-04:00) Atlantic Time (Canada)" },
  { -12600, "NST3:30NDT,M3.2.0,M11.1.0",          "(UTC-03:30) Newfoundland" },
  { -10800, "BRT3",                               "(UTC-03:00) Buenos Aires, Brasilia" },
  {  -7200, "FNT2",                               "(UTC-02:00) Mid-Atlantic" },
  {  -3600, "AZOT1AZOST,M3.5.0/0,M10.5.0/1",      "(UTC-01:00) Azores" },
  {      0, "GMT0",                               "(UTC+00:00) GMT / London, Dublin" },
  {   3600, "CET-1CEST,M3.5.0,M10.5.0/3",         "(UTC+01:00) Central European Time" },
  {   7200, "EET-2EEST,M3.5.0/3,M10.5.0/4",       "(UTC+02:00) Eastern European Time" },
  {  10800, "MSK-3",                              "(UTC+03:00) Moscow, Istanbul" },
  {  12600, "IRST-3:30IRDT,J79/24,J263/24",       "(UTC+03:30) Tehran" },
  {  14400, "GST-4",                              "(UTC+04:00) Dubai, Baku" },
  {  16200, "AFT-4:30",                           "(UTC+04:30) Kabul" },
  {  18000, "PKT-5",                              "(UTC+05:00) Karachi, Tashkent" },
  {  19800, "IST-5:30",                           "(UTC+05:30) Mumbai, New Delhi" },
  {  20700, "NPT-5:45",                           "(UTC+05:45) Kathmandu" },
  {  21600, "BST-6",                              "(UTC+06:00) Dhaka, Almaty" },
  {  23400, "MMT-6:30",                           "(UTC+06:30) Yangon" },
  {  25200, "ICT-7",                              "(UTC+07:00) Bangkok, Jakarta" },
  {  28800, "CST-8",                              "(UTC+08:00) Beijing, Singapore, Perth" },
  {  32400, "JST-9",                              "(UTC+09:00) Tokyo, Seoul" },
  {  34200, "ACST-9:30ACDT,M10.1.0,M4.1.0/3",     "(UTC+09:30) Adelaide, Darwin" },
  {  36000, "AEST-10AEDT,M10.1.0,M4.1.0/3",       "(UTC+10:00) Sydney, Melbourne" },
  {  39600, "SBT-11",                             "(UTC+11:00) Solomon Islands" },
  {  43200, "NZST-12NZDT,M9.5.0,M4.1.0/3",        "(UTC+12:00) Auckland, Fiji" },
  {  46800, "TOT-13",                             "(UTC+13:00) Tonga, Samoa" },
};
const int TIMEZONE_COUNT = sizeof(TIMEZONES) / sizeof(TIMEZONES[0]);

const char* CONFIG_getTzString(long gmtOffset_sec) {
  for (int i = 0; i < TIMEZONE_COUNT; i++) {
    if (TIMEZONES[i].offset == gmtOffset_sec) {
      return TIMEZONES[i].posix;
    }
  }
  // Offsets not in the table: POSIX signs are inverted
  static char tzStr[16];
  snprintf(tzStr, sizeof(tzStr), "UTC%+ld", -gmtOffset_sec / 3600);
  return tzStr;
}
