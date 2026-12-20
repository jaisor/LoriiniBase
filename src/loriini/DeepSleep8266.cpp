// The ESP8266 SDK sends the flash chip a deep power-down command (0xB9) as the last thing before deep
// sleep. Some flash chips, common on cheap modules, don't come out of it when the boot ROM wakes them:
// the board resets at the end of the sleep, prints "ets Jan  8 2013,rst cause:2, boot mode:(3,6)" at 74880
// baud and hangs there, until it is reset again. https://github.com/esp8266/Arduino/issues/6007
//
// The SDK's last step, system_deep_sleep_local_2(), is: interrupts off, Wait_SPI_Idle(),
// Cache_Read_Disable(), power the flash down, take its CS pin away from the SPI controller, note the sleep
// in RTC memory, start sleeping. Cache_Read_Disable() is a ROM function the linker script only PROVIDEs, so
// the one below replaces it (as the Arduino core's does Cache_Read_Enable()) and, called from there, does
// the rest itself without the two steps about the flash. The same in all the SDK versions the core has.
#include "loriini/Configuration.h"

#if defined(ESP8266) && defined(LORIINI_DEEP_SLEEP)

#include <Arduino.h>
extern "C" {
  #include <user_interface.h>
  void system_deep_sleep_local_2();
}

#define ROM_CACHE_READ_DISABLE 0x400047f0   // eagle.rom.addr.v6.ld
#define SDK_SLEEP_CODE_SIZE 0x100           // system_deep_sleep_local_2() is 0xAD bytes
#define RTC_REG(offset) (*(volatile uint32_t *)(0x60000700 + (offset)))

static bool keepFlashAwake = false;
static struct rst_info sleepInfo;   // What the next boot finds as its reset reason

void SLEEP8266_keepFlashAwake(bool keep) {
  memset(&sleepInfo, 0, sizeof(sleepInfo));
  sleepInfo.reason = REASON_DEEP_SLEEP_AWAKE;
  keepFlashAwake = keep;
}

// In IRAM and calling nothing in flash: it can't be read once the cache is off
extern "C" void IRAM_ATTR Cache_Read_Disable() {
  const uint32_t caller = (uint32_t)__builtin_return_address(0);
  ((void (*)())ROM_CACHE_READ_DISABLE)();
  // Others call this too (restarting, reading the flash id)
  if (caller - (uint32_t)&system_deep_sleep_local_2 >= SDK_SLEEP_CODE_SIZE || !keepFlashAwake) return;

  RTC_REG(0x30) = REASON_DEEP_SLEEP_AWAKE;
  system_rtc_mem_write(0, &sleepInfo, sizeof(sleepInfo));
  RTC_REG(0x08) = 1 << 20;   // Sleep; the SDK has set the timer already
  for (;;) {}                // Until it does. The hardware watchdog resets if it doesn't.
}

#endif
