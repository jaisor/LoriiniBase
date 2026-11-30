#include "loriini/Configuration.h"

// Written by scripts/loriini_version.py on every build (the only file that includes it, so a new
// timestamp recompiles just this one)
#include <loriini_version.h>

const char* CONFIG_getVersion() { return LORIINI_VERSION; }
const char* CONFIG_getVersionShort() { return LORIINI_VERSION_SHORT; }
const char* CONFIG_getBaseVersion() { return LORIINI_BASE_VERSION; }
