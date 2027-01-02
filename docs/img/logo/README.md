# Loriini

The rainbow lorikeet carries the five colors of the [LoriiniBase display stripe](../../../src/loriini/display/UI.cpp). The beak cuts into the circular outline so you can spot the bird even when the color is gone. The three dots in the lettering echo its eye.

## Web

Use `Web/Loriini.svg` for the standalone bird. The two wordmark files pair the bird with original outlined lettering. Choose dark letters on light surfaces or white letters on dark surfaces. No font installation is needed. The monochrome SVGs use transparent gaps between shapes.

Allow about one eye diameter of space around the logo. For a small browser tab use the included favicon. The 16 and 24 px PNGs have an adjusted eye to sit cleanly on the pixel grid. For web pages use SVG files as images, or give each inline copy a unique clipPath ID.

| Feature | sRGB | Firmware color |
| --- | --- | --- |
| Crown | #3878E8 | UI_COLOR_BLUE |
| Wing | #40C860 | UI_COLOR_ACCENT |
| Collar | #F8C828 | UI_COLOR_YELLOW |
| Breast | #F87028 | UI_COLOR_ORANGE |
| Bill and lower breast | #E84040 | UI_COLOR_RED |
| Lettering and pupil | #0A0E1C | UI_COLOR_BG |
| Eye ring | #FFFFFF | White |

The gadgets' web pages use [`assets/logo.svg`](../../../assets/logo.svg), a minified copy of `Web/Loriini.svg` that the build gzips into the firmware. If the artwork changes, update that copy too.

## ESP32 display

[`LoriiniMark.h`](../../../src/loriini/display/LoriiniMark.h) in the library draws a 72 × 72 transparent mark in RGB565. Each row is encoded as horizontal runs. The palette and runs occupy 415 bytes before compiler alignment or drawing code. Clear the background before drawing. The top coordinate is the top of the square, and the horizontal coordinate is its center.

The boot screen draws it. A gadget can too, on a page or screen of its own.

```cpp
#include "loriini/display/LoriiniMark.h"

LoriiniMark::draw(gfx, cx, 22);
```

The small stripe stays on the clock card. `Display/Boot-preview.png` uses the project's font data and text positions with a sample version and progress value. The encoded rows were decoded and checked against the 72 px artwork in `Display/Loriini-72.png`.

## 3D printing

`Print/Loriini-40mm.stl` is one connected, watertight solid. Import in millimeters and print flat side down with the bird facing up. The nominal footprint is 40 × 40 mm. A 1.6 mm base connects the raised areas. The relief adds 0.8 mm. Its main grooves are 1.36 mm wide.

Use one filament, or switch colors after the 1.6 mm base to highlight the raised shapes. At a uniform 0.2 mm layer height, including the first layer, switch before layer 9. Check the layer preview if using another first-layer height. The STL passed digital mesh checks. A physical test print is still pending.
