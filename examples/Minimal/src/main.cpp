// Loriini Base with nothing added: the boot screen, WiFi setup, web UI and the Clock, Settings and
// Help pages
#include <Arduino.h>
#include <Loriini.h>

void setup() {
  Loriini.begin();
}

void loop() {
  Loriini.loop();
}
