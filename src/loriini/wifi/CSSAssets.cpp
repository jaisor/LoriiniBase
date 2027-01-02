#include "loriini/wifi/HTMLAssets.h"

#ifdef LORIINI_WIFI

// cssPicoGz[], svgLogoGz[]: assets/pico.css and assets/logo.svg gzipped, written by scripts/loriini_version.py
#include "loriini_assets.h"

const uint8_t* const cssPico = cssPicoGz;
const size_t cssPicoSize = sizeof(cssPicoGz);

const uint8_t* const svgLogo = svgLogoGz;
const size_t svgLogoSize = sizeof(svgLogoGz);

#endif
