#pragma once

// This gadget's compile-time options. The Loriini Base library reads this file too, so the library
// and the gadget agree on them. Everything here is optional; the defaults are in the library's
// src/loriini/Configuration.h.

// Name on screen and the web pages (until it's changed on the Device page), and the setup access
// point's name with the chip id appended. Keep it short: the Help page shows "join <name>_...".
#define LORIINI_DEVICE_NAME "LoriiniGadget"

// Where the settings are stored (NVS namespace, at most 15 characters). One per gadget, so a board
// flashed with another gadget starts from that gadget's defaults instead of these settings.
#define LORIINI_SETTINGS_NAMESPACE "lgadget"

// Web pages' title and header, and Home Assistant's support link
// #define LORIINI_PRODUCT_NAME "Loriini Gadget"
// #define LORIINI_PROJECT_URL "https://github.com/<you>/<gadget>"

// MQTT defaults (until set on the MQTT page): base topic (the device id is appended), publish interval
// #define LORIINI_MQTT_TOPIC "loriini_gadget"
// #define LORIINI_MQTT_INTERVAL_SEC 10

// Setup access point password, at least 8 characters
// #define LORIINI_AP_PASSWORD "password123"

// Base features to leave out
// #define LORIINI_NO_WIFI          // WiFi, web UI, OTA
// #define LORIINI_NO_SCREEN        // LCD and its UI
// #define LORIINI_NO_TOUCH         // Touch panel
// #define LORIINI_NO_BUZZER        // Button sounds
// #define LORIINI_NO_WEB_LOGGING   // /log
// #define LORIINI_NO_MQTT          // MQTT and Home Assistant discovery
// #define LORIINI_NO_DEEP_SLEEP    // Deep sleep between MQTT reports (headless boards)
// #define LORIINI_NO_CLOCK_PAGE    // The base's Clock page in the carousel

// Serial log level (LOG_LEVEL_SILENT ... LOG_LEVEL_VERBOSE). To turn logging off altogether, use the
// build flag -D DISABLE_LOGGING in platformio.ini instead: every file has to see it.
// #define LORIINI_LOG_LEVEL LOG_LEVEL_NOTICE
