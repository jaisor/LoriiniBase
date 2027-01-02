# Loriini Base

<p align="center">
  <a href="docs/img/logo">
    <picture>
      <source media="(prefers-color-scheme: dark)" srcset="docs/img/logo/Web/Loriini-wordmark-white.svg">
      <img src="docs/img/logo/Web/Loriini-wordmark-dark.svg" alt="Loriini" width="420">
    </picture>
  </a>
</p>

The shared firmware base of the **Loriini family of gadgets**: a PlatformIO library (Arduino-ESP32 core 3.x)
for the [Waveshare ESP32-S3-Touch-LCD-1.69](https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.69) and the
Waveshare 1.8" AMOLED boards, [ESP32-S3-Touch-AMOLED-1.8](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.8)
and [ESP32-C5-Touch-AMOLED-1.8](https://docs.waveshare.net/ESP32-C5-Touch-AMOLED-1.8) (see
[AMOLED boards](#amoled-boards)). It brings the board up and gives a gadget everything except what makes it that
gadget:

- power latch and power off, battery level, both buttons (click / double click / long press) and button sounds
- the 240x280 LCD with a state-driven UI: boot screen, WiFi setup screen, a status bar over a carousel of pages
  (Clock, Settings, Help), touch gestures, screen saver
- WiFi with a setup access point (a captive portal), NTP time with time zones, a configuration web UI and JSON
  API, OTA updates
- MQTT with Home Assistant discovery: the gadget's modules publish their own topics and entities
- settings stored in NVS, with their web form, config export / import and factory reset

The same library builds **headless**, for ESP32, ESP32-C3, ESP32-S3, Seeed XIAO and ESP8266 boards without the
screen: used through the web UI, MQTT and the JSON API, with optional deep sleep between MQTT reports (see
[Headless boards](#headless-boards)).

A gadget is its own PlatformIO project that lists this library in `lib_deps` and adds its pages, hardware and
settings through the library's API, without copying or editing the base. Fixes to the base reach every gadget
by bumping the version it pins. [LoriiniSensor](https://github.com/jaisor/LoriiniSensor) (I2C sensors on
screen, on the web and over MQTT) is one. The WiFi manager, web pages and configuration follow
[ESP_LED_Controller](https://github.com/jaisor/ESP_LED_Controller).

```
LoriiniBase/
  library.json              the library: name, version, dependencies, build script
  src/Loriini.h             the one include a gadget needs
  src/loriini/              the base's code
  scripts/loriini_version.py   build script: firmware version, finds the gadget's loriini_config.h
  examples/Gadget/          a complete gadget, and the starting point for new ones
  examples/Minimal/         the plain base: Loriini.begin() / Loriini.loop(), nothing added
  examples/Life/            Conway's Game of Life, a full-screen page (one cell per pixel)
  docs/img/logo/            the Loriini logo: SVG, PNG, favicon, 3D print
  platformio.ini            for working on the library: builds examples/Gadget from the repository root
```

## Starting a gadget

[examples/Gadget](examples/Gadget) is the template: a module that samples data, a page that shows it with a
graph, a setting, a Help section, a status page section, an `/api` field and a web route of its own.

1. Copy `examples/Gadget` into a new repository, e.g. with
   `npx degit jaisor/LoriiniBase/examples/Gadget my-gadget`, or by copying the folder.
2. In its `platformio.ini`, point `lib_deps` at a release of the base instead of the local checkout:

   ```ini
   lib_deps =
     https://github.com/jaisor/LoriiniBase.git#v1.6.0
   ```

   While working on the base and a gadget together, `symlink://../LoriiniBase` builds against a local copy.
3. In `include/loriini_config.h`, set `LORIINI_DEVICE_NAME` (also the setup access point's name) and
   `LORIINI_SETTINGS_NAMESPACE` (so a board flashed with another gadget doesn't read its settings).
4. Replace the example module and page with the gadget's own, and its Help section.
5. `pio run -t upload`, `pio device monitor`.

## Building on the base

Everything comes from one include, `#include <Loriini.h>`, and the global `Loriini`. A gadget registers what it
adds in `setup()`, then starts the base:

```cpp
#include <Loriini.h>

void setup() {
  CSensors *sensors = new CSensors();
  Loriini.addModule(sensors);                                   // hardware / logic, and its settings
  Loriini.addPage(new CSensorPage(Loriini.device(), *sensors));  // carousel page, first = home
  Loriini.addHelpSection(&SENSOR_HELP);                          // Help page section
  Loriini.begin();
}

void loop() {
  Loriini.loop();
}
```

Keep the registering quick: on battery the board only stays on once the power latch is set, which
`Loriini.device()` and `Loriini.begin()` do first.

| To add | Use |
|---|---|
| Hardware, sensors, logic | A `CModule` ([Module.h](src/loriini/Module.h)): `addSettings()`, `begin(device)` once the board is up (the I2C bus on `I2C_SDA` / `I2C_SCL` included: 11 / 10 on the Waveshare board), `loop()` every iteration; web hooks `webSetup(server)` (routes), `printDashboardHtml()` (top of the status page), `printStatusHtml()` (status page), `printDeviceHtml()` (Device page), `statusJson()` (`/api`) |
| Web pages | `webPages()` on the module returns its pages: path, title and what to print ([below](#web-pages-of-the-gadgets-own)) |
| MQTT topics, Home Assistant entities | The module's MQTT hooks, run in the MQTT task: `mqttSample()`, `mqttConnected()`, `mqttPublish()`, `mqttReported()`, `mqttCommand()`, `mqttEntities()`, `mqttTelemetry()`; publish under `mqtt.topic()` and announce entities, sensors or any other component, with `mqtt.publishDiscovery()` ([Mqtt.h](src/loriini/wifi/Mqtt.h)) |
| Deep sleep | `keepAwake()` (a reason not to sleep yet, or nullptr) and `powerDown()` (before sleeping) on the module |
| Settings | `settings.addInt / addBool / addText / addChoice` ([Settings.h](src/loriini/Settings.h)) in the module's `addSettings()`, or `Loriini.settings()` before `begin()`. Each points at the gadget's variable; the base loads and saves it (NVS), validates it, puts it on the Device web page (`group()` starts a fieldset), or on a page of the gadget's own (`page()`), and in `/config` export / import. `CONFIG_save()` saves after the gadget changes one itself. |
| Pages that come and go | A `CPageGroup` ([Page.h](src/loriini/display/pages/Page.h)) with `Loriini.addPageGroup()`, e.g. one page per sensor found: when its revision moves the home screen asks it for the new list, keeps the page being shown, and deletes the pages left out |
| Carousel pages | A `CPage` ([Page.h](src/loriini/display/pages/Page.h)) with `Loriini.addPage()`; they come before Clock, Settings and Help, and the first is home. Pages follow the button convention in Page.h (the Help page explains it); there are no titles or button hints on screen. Opened, a page draws under the status bar, or over the whole screen if `isFullScreen()`; `wantsDoubleTap()` gets it double taps (taps then wait out the double tap window). |
| Help | A static `help_section_t` ([HelpPage.h](src/loriini/display/pages/HelpPage.h)) with `Loriini.addHelpSection()`; shown after "Pages" and "Inside a page" |
| Full screens | A `CScreen` ([Screen.h](src/loriini/display/Screen.h)) with `Loriini.device().getDisplay()->addScreen()`, shown with `show(id)`, or tied to a device state with `setScreenForState()` |
| Redraws | `device.dataChanged()` when data on screen changes; screens redraw when the device revision moves |
| Sounds, messages | `device.playSound()`, `device.playNotes(notes, count)`, `device.showMessage("Saved")` |

Drawing helpers (palette, fonts, status bar, values with units, graphs, level bars, `<` `>` buttons) are in
[UI.h](src/loriini/display/UI.h). [CLAUDE.md](CLAUDE.md) has the details and the rules (what may run on the web
server's task, the fonts' character set, the rounded corners).

### Web pages of the gadget's own

A module can have web pages that look like the base's: the base prints the header with the menu, the title and the
footer, adds the page to the menu, and runs the form for the settings on it.

```cpp
void CEyes::addSettings(CSettings &settings) {
  settings.page("eyes");       // These go on /eyes instead of the Device page
  settings.group("Displays");
  settings.addInt("eyeBrightness", "Brightness", &brightness, 5, 100, 100).slider("%");
}

std::vector<web_page_t> CEyes::webPages() {
  return {
    { "eyes", "Eyes", [this](CWebPage &page) {   // Above the settings; nullptr if there is nothing else
      page.printf("<p>Looking at %d, %d</p>", x, y);
      page.printStatic(htmlEyesScript);          // Fixed text, PROGMEM on the ESP8266
    } },
  };
}
```

- The path is letters, digits, `-` and `_`, and none of the base's own. One that can't be used is logged and left out.
- Settings on a page are saved like the Device page's: checked, all or nothing, without a reboot, and they stay in
  `/config`. The module reads its variables in `loop()` to act on a change.
- For buttons and live data, add routes in `webSetup()` (`/eyes/look`) and call them from the page's script with
  relative addresses (`fetch('eyes/look')`). A form of the page's own must not have a `method`: that marks the settings
  form.
- `print` runs on the web server's task: read from the module, but leave hardware to `loop()`. Put anything typed in
  by a user or downloaded through `HTML_escape()`.

### Compile-time options

In the gadget's `include/loriini_config.h`; the library's build script puts that directory on the library's
include path, so the base is compiled with the same options. All optional.

| Option | Default | |
|---|---|---|
| `LORIINI_DEVICE_NAME` | `"Loriini"` | Name until changed on the Device page; setup AP `<name>_<chip id>`; Home Assistant node `<name>_<device id>` (changing it makes new Home Assistant devices) |
| `LORIINI_PRODUCT_NAME` | `"Loriini"` | Web pages' title and header |
| `LORIINI_PROJECT_URL` | this repository | Home Assistant's support link |
| `LORIINI_MQTT_TOPIC` | `"loriini"` | Default MQTT base topic; the device id is appended |
| `LORIINI_MQTT_INTERVAL_SEC` | `10` | Default publish interval |
| `LORIINI_SETTINGS_NAMESPACE` | `"loriini"` | NVS namespace of all settings, at most 15 characters |
| `LORIINI_AP_PASSWORD` | `"password123"` | Setup access point password |
| `LORIINI_NO_WIFI`, `LORIINI_NO_SCREEN`, `LORIINI_NO_TOUCH`, `LORIINI_NO_BUZZER` (button sounds, on the speaker too), `LORIINI_NO_WEB_LOGGING`, `LORIINI_NO_MQTT`, `LORIINI_NO_DEEP_SLEEP` | | Leave a base feature out |
| `LORIINI_HEADLESS` | | A board without the screen ([Headless boards](#headless-boards)); a build flag in the environment, not here |
| `LORIINI_NO_CLOCK_PAGE` | | Leave the Clock page out of the carousel |
| `LORIINI_LOG_LEVEL` | `LOG_LEVEL_VERBOSE` | Serial log level; `-D DISABLE_LOGGING` as a build flag turns logging off |

### Version

The firmware version is the `SEMVER` environment variable at build time (CI sets it for releases), else
`custom_version = 1.2.3` in the gadget's `platformio.ini` environment, else `dev.<timestamp>`. It shows on the
boot screen, Settings > About, the web pages and `/api`, next to the base's version from `library.json`.

## OTA updates (ElegantOTA)

The `/update` page uses whichever ElegantOTA the gadget lists in `lib_deps`, or is left out when it lists
neither: the base checks for the headers at compile time, so switching needs no code change.

```ini
lib_deps =
  https://github.com/jaisor/LoriiniBase.git#v1.6.0
  https://github.com/softt-io/ElegantOTA-Pro.git      ; ElegantOTA Pro: paid, private repository
  ; ayushsharma82/ElegantOTA@^3.1.7                   ; or the free ElegantOTA
build_flags =
  -D ELEGANTOTA_USE_ASYNC_WEBSERVER=1                  ; either version, with the async web server
```

[ElegantOTA Pro](https://elegantota.pro) comes from a private Git repository, so its build fails at dependency
install without access to it. The GitHub Actions builds ([.github/workflows/main.yml](.github/workflows/main.yml),
and the template's own) clone a private fork of it in the account that owns the repository
(`<owner>/ElegantOTA-Pro`), with that fork's read-only deploy key. A token doesn't work: the `softt-io`
organization blocks classic personal access tokens, and only its members can make a fine-grained one for it. To
set it up for a gadget:

1. Fork `softt-io/ElegantOTA-Pro` to your account. The fork is private and has to stay so (the license).
2. `ssh-keygen -t ed25519 -N "" -f key`, and add `key.pub` to the fork: Settings > Deploy keys, without write access.
3. Save the private key as the gadget's repository secret:
   `gh secret set ELEGANTOTA_PRO_DEPLOY_KEY -R <owner>/<gadget> < key`, then delete both files.

CI builds what the fork has: `gh repo sync <owner>/ElegantOTA-Pro` brings in new versions. Builds without the
secret, including pull requests from forks, fail at that step. Local builds clone the original with your own Git
sign-in. examples/Minimal and examples/Life use the free ElegantOTA and build without it.

## Headless boards

With `-D LORIINI_HEADLESS` in an environment's `build_flags` the base builds for boards without the Waveshare
screen, buttons and buzzer; add `lib_ignore = GFX Library for Arduino` (it isn't needed).
[examples/Minimal/platformio.ini](examples/Minimal/platformio.ini) has an ESP32-C3 and an ESP8266 environment to
copy. Everything is done on the web UI, and a gadget's data goes out over MQTT and `/api`. The I2C bus is on the
board's default `SDA` / `SCL` pins (7 / 6 on generic ESP32-C3 boards, whose 8 / 9 are usually the LED and BOOT
button), or `-D I2C_SDA=<gpio> -D I2C_SCL=<gpio>`. 4MB boards need `board_build.partitions = min_spiffs.csv` for
OTA. ESP32-C3 boards whose USB port is the chip's own (SuperMini) need `-D ARDUINO_USB_MODE=1
-D ARDUINO_USB_CDC_ON_BOOT=1` for the log to come out on USB.

**ESP8266.** The `espressif8266` platform, with ESPAsyncTCP and settings in LittleFS (vshymanskyy/Preferences),
both pulled in by library.json. The web pages are kept in flash, but RAM is tight (about 80KB all told): keep a
gadget's web assets `PROGMEM` too. MQTT runs from the main loop, as the ESP8266 has no tasks, so connection
attempts to a broker that can't be reached hold up the loop for a few seconds. Waking from deep sleep needs GPIO16
(D0) wired to RST.

Many cheap ESP8266 modules have a flash chip that doesn't come back from the power-down the SDK puts it in for deep
sleep: the board resets when the sleep ends, prints `ets Jan  8 2013,rst cause:2, boot mode:(3,6)` at 74880 baud and
hangs until it is reset again ([esp8266/Arduino#6007](https://github.com/esp8266/Arduino/issues/6007)). **Keep the
flash chip on in deep sleep** on the Device page (`keepFlashAwake`, on by default) skips that power-down, for some
tens of microamps more while asleep. If a board still hangs, a 10k resistor from GPIO7 (the flash chip's data pin:
SD0 on a NodeMCU, on the bottom edge of the ESP-12 module on a D1 mini) to 3.3V has fixed it for many.

### Deep sleep

**Deep sleep** on the Device page (headless builds; 0 or 10 to 3600 seconds) makes the device report and sleep in
a cycle: wake (a fresh boot), join the network, connect to MQTT and publish the diagnostics and what every module
has (`mqttReported()`), wait 2 seconds for a retained message on `<base>/config` (which can turn sleep off), call
the modules' `powerDown()`, and deep sleep. It needs an MQTT server, and doesn't sleep for a minute after power
on or a reset, for two minutes after any web request, in setup mode with someone connected or no network
configured, during an OTA update, or while a module's `keepAwake()` gives a reason (the status page shows it). If
the network or broker can't be reached within a minute it sleeps anyway. While asleep the device stays `online` on
MQTT; discovery gives every entity an `expire_after` of two sleep periods plus a minute instead.

## MQTT and Home Assistant

Set a broker on the **MQTT** web page (⚙️ → MQTT); MQTT stays off while the server is blank, and changes apply
without a reboot. Under `<base>` = `<base topic>/<device id>`:

| Topic | |
|---|---|
| `<base>/availability` | `online`, or `offline` (last will), retained |
| `<base>/json` | Diagnostics: IP, signal, battery, memory, uptime, and the modules' fields, every minute, retained |
| `<base>/config` | Settings JSON in (as in `/config`), applied live; WiFi changes reboot; cleared after |
| `<base>/command/<name>` | Commands for the modules (`mqttCommand()`); not retained |
| the modules' topics | e.g. `<base>/<sensor>/state` |

With **Home Assistant discovery** on (the default) the device appears with WiFi signal, IP address and battery as
diagnostics, and the entities its modules announce, under `homeassistant/<component>/<device name>_<device id>/`.
Discovery is sent again when Home Assistant restarts (`homeassistant/status`), and 20 seconds after connecting
whatever retained discovery no module announces any more is removed. MQTT runs in its own task on the ESP32, so a
broker that can't be reached never stalls the screen or buttons.

## The Life example

[examples/Life](examples/Life) runs Conway's Game of Life with one cell per pixel over the whole 240x280 screen
(the edges wrap around). A cell's color follows an HSV gradient over its age, and the gradient drifts in hue as
the generations pass. It's the home page: the card shows the middle of the board running; open it (BOOT hold or
double tap) to watch it full screen, then double tap or double click BOOT for a new game, and double click PWR
or hold the screen to go back. Speed, density and "restart when settled" are on the Device web page. It uses
the free ElegantOTA, so it builds without access to ElegantOTA Pro.

## Working on the base

- `pio run` at the repository root builds examples/Gadget against the library in this checkout
  (`symlink://.`), so the IDE's buttons work from the root. Each example also builds on its own:
  `pio run -d examples/Gadget`, `pio run -d examples/Life`. The CI builds them all, examples/Minimal headless
  (`-e esp32c3`, `-e esp8266`), and examples/Minimal with WiFi, the screen, touch and buzzer, or MQTT turned off
  (`PLATFORMIO_BUILD_FLAGS="-D LORIINI_NO_WIFI"`).
- A gadget can build against a local copy with `symlink://../LoriiniBase` in its `lib_deps`.
- Releasing: bump `version` in [library.json](library.json), tag it (`v1.0.1`), and bump the tag in the gadgets'
  `lib_deps`. Breaking changes to the API or the settings keys go in a new major version.

## First boot

With no network configured the device starts an access point and shows it on screen:

- SSID `<device name>_<chip id>` (`Loriini_...` by default), password `password123`
- open <http://192.168.4.1>, go to ⚙️ → **WiFi** and enter your network (leave the password empty for an open one)

The access point is also a captive portal: a phone or laptop joining it is offered the WiFi page by itself.
After it joins your network the screen shows the IP address of the web UI. If the network can't be found it falls
back to the access point, and from there retries the network every minute while nobody is connected.

If joining fails authentication (`AUTH_FAIL` in the log) at more than 8.5 dBm, the device retries at 8.5 dBm and,
if that works, keeps it as its transmit power: many ESP32-C3 boards can't complete the handshake at full power.
If it fails at 8.5 dBm too, check the password (the log gives its length) and that the network allows WPA2 on
2.4 GHz.

## Web UI

| Route | |
|---|---|
| `/` | The gadget's dashboard, then status: network, time, MQTT, deep sleep, battery, memory, and the gadget's modules |
| `/wifi` | Network and transmit power (saves and reboots); lists the networks nearby to pick from |
| `/wifi/scan` | Networks nearby as JSON (`?refresh` scans again) |
| `/mqtt` | MQTT broker, credentials, base topic, Home Assistant discovery and publish interval (applied live), connection state, topics |
| `/device` | Every setting, base and gadget, in fieldsets (applied live); config export / import, reboot, factory reset |
| `/update` | OTA firmware update (ElegantOTA, when the gadget includes it) |
| `/api` | Status JSON, with the modules' fields |
| `/config` | `GET` settings JSON (no WiFi password), `POST` JSON to import (all or nothing, saves and reboots) |
| `/log` | Recent log lines (reading clears them) |

The header of every page has the Loriini [logo](#logo), which is also the browser tab's icon: one file, `/logo.svg`,
under 500 bytes of flash and kept by the browser for a day. For a logo of its own, a gadget serves another `/logo.svg`
from a module's `webSetup()`: modules' routes go first.

The footer of every page has the gadget's name (`LORIINI_PRODUCT_NAME`) and version, the base's version
and a link to [jaisor.net](https://jaisor.net); `/update` is ElegantOTA's own page, without it.

## Factory reset

Power-cycle the board 3 times, each within 2 seconds of booting, or use **Factory reset** on the Device page. It
erases every setting in the gadget's NVS namespace.

## On-device UI

The boot screen shows the Loriini [logo](#logo), the device name, "Loriini family of gadgets", the version and the
boot progress. After that, a status bar (WiFi, time, battery) sits above a carousel of pages. There are no on-screen
titles or button labels; the controls are the same everywhere, and the **Help** page on the device describes them:

| | Browsing pages | Inside a page | Editing a value |
|---|---|---|---|
| **PWR** click | next page | next item | increase |
| **BOOT** click | previous page | previous item | decrease |
| **PWR** double click | | one level up (closes the page at the top) | back, without saving |
| **PWR** hold | home | home | home, without saving |
| **BOOT** hold | open the page | select | save |
| **BOOT** double click | | cancel, one level up | cancel: the old value comes back |
| Swipe left / right | next / previous page | | |
| Double tap | open the page | | |
| Tap **<** / **>** | | | decrease / increase |
| Long press on the screen | | back to the pages | back to the pages, without saving |

Home is the first page: the gadget's first, or Clock. Values (brightness, screen saver, sound) apply as they
change, so you see or hear them, but only a BOOT hold keeps them; going up, home or cancelling puts the old value
back.

- **Clock** - the time and date (once NTP has answered) and the device name; opened, the time with seconds.
- **Settings** - WiFi (details; a BOOT hold forgets the network and restarts in setup mode), screen brightness,
  screen saver, button sounds volume, About. The values have on-screen **<** and **>** buttons to tap besides the
  PWR / BOOT clicks.
- **Help** - buttons and gestures, the gadget's sections, Settings, screen saver, power, web setup

In setup mode the screen shows how to join the device's WiFi; hold **BOOT** or **PWR**, or double tap, to go to the
pages instead.

## Screen saver

Without a button press or touch for the screen saver time, the screen goes dark (backlight off, panel asleep);
halfway there it dims to half its brightness. Any button or touch brings the brightness back. While dimmed the
input works as usual; when the screen is dark, the press or touch only wakes it, and its click, swipe or tap
is ignored. Set the time under Settings › Screen saver or on the Device web page: off, 15 or 30 seconds, 1, 2, 5
(the default), 10, 15 or 30 minutes, or an hour (a configuration import takes any value from 10 to 3600 seconds).
Holding PWR to switch off works with the screen dark too.

## Buttons and power

**BOOT** and **PWR** both report click, double click and long press (0.7s), each with its own sound. Set the volume,
or 0 to mute, under Settings › Sound or on the Device web page. **RST** always restarts the board, and holding BOOT
while it resets enters download mode.

On battery, press **PWR** to switch on; the firmware latches power on at boot and ignores that first press. Hold
**PWR** for 3 seconds to switch off (on USB power the board keeps running); on the way it goes home at 0.7s.

## AMOLED boards

Two boards with the same screen and chips, each with an environment in
[examples/Minimal](examples/Minimal/platformio.ini):

| Board | Build flag | Environment | SDA | SCL |
|---|---|---|---|---|
| [ESP32-S3-Touch-AMOLED-1.8](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.8) | `WAVESHARE_ESP32S3_TOUCH_AMOLED_18` | `waveshare_s3_amoled18` | 15 | 14 |
| [ESP32-C5-Touch-AMOLED-1.8](https://docs.waveshare.net/ESP32-C5-Touch-AMOLED-1.8) | `WAVESHARE_ESP32C5_TOUCH_AMOLED_18` | `waveshare_c5_amoled18` | 8 | 9 |

They differ from the LCD board in:

- **Screen:** a 368x448 AMOLED on QSPI. The UI is laid out for 240 pixels across, so it is drawn at 240x292 (the
  panel's aspect ratio) and scaled up 23/15 on the way to the panel, smoothed; touch positions are scaled back.
  Gadgets keep drawing in `LCD_WIDTH` x `LCD_HEIGHT` (240x292 here). Brightness is a panel command.
- **Two revisions of the S3 board**, told apart at boot by the touch chip that answers: V1 (SH8601 panel, FT3168
  touch at 0x38) and V2 (CO5300 panel, CST820 touch at 0x15, shipped since May 2026). `BOARD_revision()` says
  which. The C5 board has the V2's panel and touch.
- **Chips behind the I2C bus** ([BoardIO.h](src/loriini/BoardIO.h)): a TCA9554 I/O expander resets and powers the
  panel and touch and reads PWR, and an AXP2101 keeps the board on, measures the battery and switches it off.
  Gadgets that scan the bus for their own chips skip `BOARD_isOnboardI2C()` addresses (the V1 touch chip is at
  the AHT sensors' 0x38).
- **Power:** press PWR to switch on; there is no latch to hold. Holding it 3 seconds switches off through the
  AXP2101, which also switches off by itself after a longer hold. It charges the battery too: on V1 boards the
  firmware sets 200mA and 4.2V, the others keep the chip's own settings.
- **Speaker instead of a buzzer:** button sounds and gadgets' `playNotes()` play as sine waves through the ES8311
  codec, with the same volume setting. The amplifier takes a moment to start, so it is switched on as a
  button or the screen is pressed, and off a second after the last press or sound. The microphone, microSD slot, RTC and IMU aren't used.

Sensors and other I2C chips go on the SDA and SCL pads, shared with the board's own chips: 0x15, 0x18, 0x20, 0x34,
0x51 and 0x6B are taken, and on a V1 board 0x38 too, so an AHT10 / AHT20 sensor can't be used there.

## Logo

<img src="docs/img/logo/Web/Loriini.svg" alt="The Loriini logo: a round rainbow lorikeet" width="96" align="right">

The Loriini logo is a rainbow lorikeet in the five colors of the UI's palette. On the LCD,
`LoriiniMark::draw(gfx, cx, top)` from [LoriiniMark.h](src/loriini/display/LoriiniMark.h) draws it at 72x72, as on
the boot screen. The artwork (SVG, PNG, favicon, a 40mm 3D print), the colors and how to use them are in
[docs/img/logo](docs/img/logo).

## Upgrading from the copy-the-repository base

Before 1.0.0 the base was a project to copy, and stored its settings as a raw struct in EEPROM. Settings now
live in NVS, one key each, so a board upgraded to a library-based build starts from the defaults once (WiFi setup
mode included). The `/config` JSON keeps its key names, so an export from the old firmware imports into the new
one (`daylightOffset_sec` is no longer used and is ignored).
