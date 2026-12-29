# Loriini Gadget

A gadget of the Loriini family, built on [Loriini Base](https://github.com/jaisor/LoriiniBase) for the
[Waveshare ESP32-S3-Touch-LCD-1.69](https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.69). The base runs the board
(power, buttons, touch, buzzer, battery), the screen with its page carousel, WiFi with a setup access point, the
web UI, settings and OTA updates; this project only holds what the gadget adds.

As it comes, it's the example gadget: it samples the free heap every few seconds and shows it on a page with a
graph. Replace that with the gadget's own.

## Starting from this template

1. In [platformio.ini](platformio.ini), `lib_deps`: replace `symlink://../..` (the Loriini Base checkout this
   folder came from) with a release, `https://github.com/jaisor/LoriiniBase.git#v1.3.0`.
2. In [include/loriini_config.h](include/loriini_config.h): the gadget's name (`LORIINI_DEVICE_NAME`) and its
   own settings namespace (`LORIINI_SETTINGS_NAMESPACE`).
3. Rename or replace the example: [ExampleModule](src/ExampleModule.h) (the hardware / logic, its settings and
   web hooks), [ExamplePage](src/ExamplePage.h) (its carousel page), the Help section in [main.cpp](src/main.cpp).
4. Rewrite this README.

## Build and flash

```bash
pio run                      # build
pio run -t upload            # flash over USB
pio device monitor           # serial log over the native USB port
```

If the board doesn't show up as a serial port, hold **BOOT**, press **RST**, release BOOT, and upload again.

OTA updates use ElegantOTA Pro (paid, a private repository) as set up here; to use the free ElegantOTA instead,
swap the two ElegantOTA lines in `lib_deps`, and remove the ElegantOTA Pro step from
[.github/workflows/build.yml](.github/workflows/build.yml). See the base's README, OTA updates.

## Layout

| | |
|---|---|
| [src/main.cpp](src/main.cpp) | Registers the gadget's modules, pages and Help sections with `Loriini`, then `Loriini.begin()` |
| [src/ExampleModule.*](src/ExampleModule.cpp) | A `CModule`: settings, `begin()` / `loop()`, its web page (`/memory`), status page, `/api` and `/example` |
| [src/ExamplePage.*](src/ExamplePage.cpp) | A `CPage`: its card in the carousel and its opened view |
| [include/loriini_config.h](include/loriini_config.h) | Compile-time options, read by the base too |

The base's README describes the API (modules, pages, settings, Help, screens) and the device's controls.
