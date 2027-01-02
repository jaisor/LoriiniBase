# Library build script (library.json "build.extraScript"), run in the library's build environment on
# every build of a gadget:
# - writes loriini_version.h into the build directory: the gadget's firmware version (the SEMVER
#   environment variable, else custom_version in its platformio.ini, else dev.<timestamp>) and this library's
#   version (from library.json)
# - writes loriini_assets.h there: assets/pico.css and assets/logo.svg gzipped, as PROGMEM arrays (the CSS
#   is a seventh of its size, to store and to send)
# - puts the gadget's include/ directory on the library's include path, so the library sees the
#   gadget's loriini_config.h (PlatformIO doesn't share a project's include/ with its libraries)
Import("env")

import datetime
import gzip
import json
import os
import time

semver = os.environ.get("SEMVER", "").strip() or env.GetProjectOption("custom_version", "").strip()
version = semver if semver else "dev.%d" % int(time.time())

base_version = "unknown"
library_dir = None
try:
    # The script runs with the library's directory as the working directory
    for candidate in (os.getcwd(), os.path.dirname(os.getcwd())):
        library_json = os.path.join(candidate, "library.json")
        if os.path.isfile(library_json):
            library_dir = candidate
            with open(library_json, encoding="utf-8") as f:
                base_version = json.load(f).get("version", base_version)
            break
except (OSError, ValueError):
    pass

gen_dir = os.path.join(env.subst("$BUILD_DIR"), "loriini_generated")
os.makedirs(gen_dir, exist_ok=True)
with open(os.path.join(gen_dir, "loriini_version.h"), "w", encoding="utf-8") as f:
    f.write('#pragma once\n')
    f.write('#define LORIINI_VERSION "%s - %s"\n' % (version, datetime.datetime.now().strftime("%Y-%m-%d %H:%M:%S")))
    f.write('#define LORIINI_VERSION_SHORT "%s"\n' % version)
    f.write('#define LORIINI_BASE_VERSION "%s"\n' % base_version)

if library_dir is None:
    raise RuntimeError("Loriini Base: library.json not found from " + os.getcwd())
assets = "#pragma once\n#include <Arduino.h>\n"
for name, file in (("cssPicoGz", "pico.css"), ("svgLogoGz", "logo.svg")):
    with open(os.path.join(library_dir, "assets", file), "rb") as f:
        data = gzip.compress(f.read().replace(b"\r\n", b"\n"), 9, mtime=0)
    assets += "static const uint8_t %s[] PROGMEM = {\n" % name
    for i in range(0, len(data), 24):
        assets += "  " + "".join("%d," % b for b in data[i:i + 24]) + "\n"
    assets += "};\n"
with open(os.path.join(gen_dir, "loriini_assets.h"), "w", encoding="utf-8") as f:
    f.write(assets)

env.Append(CPPPATH=[gen_dir, env.subst("$PROJECT_INCLUDE_DIR")])
