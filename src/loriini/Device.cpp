#include <Arduino.h>
#include <ArduinoLog.h>
#include <Wire.h>

#include "loriini/Device.h"
#include "loriini/BoardIO.h"
#ifdef LORIINI_SCREEN
  #include "loriini/display/Display.h"
#endif
#if defined(LORIINI_DEEP_SLEEP) && !defined(ESP8266)
  #include <esp_sleep.h>
#endif
#if defined(LORIINI_DEEP_SLEEP) && defined(ESP8266)
  void SLEEP8266_keepFlashAwake(bool keep);   // DeepSleep8266.cpp
#endif

#define BATTERY_READ_INTERVAL_MS 10000
#define POWER_OFF_HOLD_MS 3000        // Hold PWR this long to switch off (only cuts power when on battery)
#define POWER_OFF_DELAY_MS 1500       // Time to read the message before power is cut
#define RESTART_DELAY_MS 1500         // Time to read the message before restarting
#define WAKE_DROP_MS 500              // After the input that woke the screen ends, its gestures are still
                                      // dropped this long (clicks and taps report up to 350ms after release)

const char* deviceStateToString(DeviceState state) {
  switch (state) {
    case DeviceState::INITIALIZING:    return "INITIALIZING";
    case DeviceState::WIFI_CONNECTING: return "WIFI_CONNECTING";
    case DeviceState::WIFI_AP_CREATED: return "WIFI_AP_CREATED";
    case DeviceState::WIFI_CONNECTED:  return "WIFI_CONNECTED";
    case DeviceState::WIFI_OFFLINE:    return "WIFI_OFFLINE";
    default:                           return "UNKNOWN";
  }
}

void CDevice::initHardware() {
  #ifdef PWR_SYS_EN
  // On battery the board is only powered while PWR is held, until SYS_EN latches it on
  pinMode(PWR_SYS_EN, OUTPUT);
  digitalWrite(PWR_SYS_EN, HIGH);
  pinMode(PWR_SYS_OUT, INPUT);
  #endif
  #ifdef BUZZER_PIN
  // Passive buzzer: driving it high continuously heats it up
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  #endif
  #ifdef PA_CTRL
  // Speaker amplifier off until a sound plays: an idle amplifier can hiss
  pinMode(PA_CTRL, OUTPUT);
  digitalWrite(PA_CTRL, LOW);
  #endif
}

CDevice::CDevice()
: _state(DeviceState::INITIALIZING), bootProgress(0), network{}, batteryVoltage(0), revision(0),
  tsBattery(0), powerOffRequested(false), powerHoldHandled(false), tsPowerOff(0), restartRequested(false), tsRestart(0)
  #ifdef LORIINI_BUTTONS
  // BOOT has an external pull-up and reads low when pressed; it is a strapping pin, which only matters
  // at reset. PWR reads low when pressed on the LCD board, and through the I/O expander on the AMOLED.
  #ifdef PWR_SYS_OUT
  , buttons{ CButton(BOOT_BUTTON_PIN, INPUT_PULLUP), CButton(PWR_SYS_OUT, INPUT) }
  #else
  , buttons{ CButton(BOOT_BUTTON_PIN, INPUT_PULLUP), CButton(BOARD_powerButtonPressed) }
  #endif
  #endif
  {
  #ifdef LORIINI_SCREEN
  display = new CDisplay(*this);
  #endif
}

CDevice::~CDevice() {
  #ifdef LORIINI_SCREEN
  delete display;
  #endif
  Log.noticeln(F("Device destroyed"));
}

void CDevice::begin() {
  // Shared I2C bus: the board's own chips (on the AMOLED board the display's reset and power too) and
  // touch now, external chips later
  Wire.begin(I2C_SDA, I2C_SCL);
  Wire.setClock(I2C_HZ);
  BOARD_begin();
  #ifdef LORIINI_BATTERY
  #ifdef BAT_ADC_PIN
  analogReadResolution(12);
  #endif
  readBattery();
  #endif
  #ifdef LORIINI_SCREEN
  display->begin();
  #endif
  #ifdef LORIINI_BUZZER
  buzzer.begin();  // After the backlight PWM and BOARD_begin(), see CBuzzer
  #endif
  #ifdef LORIINI_TOUCH
  touch.begin();
  #endif
  #ifdef LORIINI_BUTTONS
  // PWR is usually still held from switching the board on; CButton ignores that press
  for (CButton &b : buttons) {
    b.begin();
  }
  #endif
  Log.infoln("Device initialized, I2C on SDA %i, SCL %i", (int)I2C_SDA, (int)I2C_SCL);
}

void CDevice::loop() {
  #ifdef LORIINI_BATTERY
  if (millis() - tsBattery > BATTERY_READ_INTERVAL_MS) {
    readBattery();
  }
  #endif
  #ifdef LORIINI_BUTTONS
  handleButtons();
  #endif
  handleTouch();
  handlePowerOff();
  handleRestart();
  #ifdef LORIINI_SCREEN
  display->loop();
  #endif
}

#ifdef LORIINI_DEEP_SLEEP
void CDevice::deepSleep(uint32_t sec) {
  Log.noticeln("Deep sleep for %u s", sec);
  Serial.flush();
  #ifdef ESP8266
  // Waking needs GPIO16 (D0) wired to RST
  SLEEP8266_keepFlashAwake(configuration.keepFlashAwake);
  ESP.deepSleep((uint64_t)sec * 1000000ULL);
  #else
  esp_sleep_enable_timer_wakeup((uint64_t)sec * 1000000ULL);
  esp_deep_sleep_start();
  #endif
  for (;;) {
    delay(1000);
  }
}
#endif

void CDevice::setState(DeviceState state) {
  if (_state != state) {
    Log.infoln("Device state: %s -> %s", deviceStateToString(_state), deviceStateToString(state));
    _state = state;
    changed();
    #ifdef LORIINI_SCREEN
    display->onStateChanged(state);
    #endif
  }
}

void CDevice::setBootProgress(uint8_t percent) {
  percent = min<uint8_t>(percent, 100);
  if (percent != bootProgress) {
    bootProgress = percent;
    changed();
    #ifdef LORIINI_SCREEN
    // setup() blocks the loop, so draw right away to show progress
    display->loop();
    #endif
  }
}

void CDevice::setNetworkInfo(const char *ssid, const char *ip, const char *apPassword) {
  strlcpy(network.ssid, ssid ? ssid : "", sizeof(network.ssid));
  strlcpy(network.ip, ip ? ip : "", sizeof(network.ip));
  strlcpy(network.password, apPassword ? apPassword : "", sizeof(network.password));
  changed();
}

// Signal strength in the four steps the screen shows, so small fluctuations don't cause redraws
uint8_t CDevice::signalBars(int8_t rssi) {
  if (rssi == 0) return 0;
  if (rssi >= -55) return 4;
  if (rssi >= -67) return 3;
  if (rssi >= -78) return 2;
  return 1;
}

void CDevice::setRssi(int8_t rssi) {
  bool barsChanged = signalBars(rssi) != signalBars(network.rssi);
  network.rssi = rssi;
  if (barsChanged) {
    changed();
  }
}

void CDevice::showMessage(const char *message, unsigned long durationMs) {
  Log.infoln("Message: %s", message);
  #ifdef LORIINI_SCREEN
  display->showMessage(message, durationMs);
  #endif
}

#ifdef LORIINI_BATTERY
uint8_t CDevice::getBatteryPercent() const {
  // Single cell LiPo at light load; on USB power without a battery it reads the charger, ~100%
  static const struct { float v; uint8_t percent; } curve[] = {
    {4.20f, 100}, {4.10f, 90}, {4.00f, 80}, {3.90f, 68}, {3.80f, 55},
    {3.75f, 45}, {3.70f, 35}, {3.60f, 18}, {3.50f, 8}, {3.30f, 0}
  };
  const uint8_t n = sizeof(curve) / sizeof(curve[0]);
  float v = batteryVoltage;
  if (v >= curve[0].v) return 100;
  for (uint8_t i = 1; i < n; i++) {
    if (v >= curve[i].v) {
      float f = (v - curve[i].v) / (curve[i - 1].v - curve[i].v);
      return curve[i].percent + f * (curve[i - 1].percent - curve[i].percent) + 0.5f;
    }
  }
  return 0;
}

void CDevice::readBattery() {
  tsBattery = millis();
  #ifdef BAT_ADC_PIN
  uint32_t mv = 0;
  for (uint8_t i = 0; i < 8; i++) {
    mv += analogReadMilliVolts(BAT_ADC_PIN);
  }
  float v = (mv / 8.0f) * BAT_ADC_MULTIPLIER / 1000.0f;
  #else
  float v = BOARD_batteryVoltage();
  if (isnan(v)) {
    Log.warningln("Battery voltage couldn't be read");
    return;   // Keep the last one: 0 V would show and publish as an empty battery
  }
  #endif
  if (fabsf(v - batteryVoltage) >= 0.05f) {
    changed();
  }
  batteryVoltage = v;
}
#endif

// Screen saver: any button down or touch keeps the screen on. The input that wakes a dark screen does
// only that: its gestures (and sounds) are dropped until WAKE_DROP_MS after it ends.
bool CDevice::inputActivity(bool active) {
  #ifdef LORIINI_SCREEN
  if (active) {
    tsInput = millis();
    if (display->wake()) {
      Log.verboseln("Screen woken, dropping that input");
      dropInput = true;
    }
  } else if (dropInput && millis() - tsInput > WAKE_DROP_MS) {
    dropInput = false;
  }
  return dropInput;
  #else
  (void)active;
  return false;
  #endif
}

#ifdef LORIINI_BUTTONS
void CDevice::handleButtons() {
  ButtonEvent events[(uint8_t)ButtonId::COUNT];
  bool pressed = false;
  for (uint8_t i = 0; i < (uint8_t)ButtonId::COUNT; i++) {
    events[i] = buttons[i].loop();
    pressed |= buttons[i].isPressed();
  }
  const bool drop = inputActivity(pressed);
  #ifdef LORIINI_BUZZER
  if (pressed && !drop) {
    buzzer.prepare();
  }
  #endif
  for (uint8_t i = 0; i < (uint8_t)ButtonId::COUNT; i++) {
    if (events[i] == ButtonEvent::NONE) continue;
    if (drop) {
      Log.verboseln("Button %s: %s (woke the screen)", buttonIdToString((ButtonId)i), buttonEventToString(events[i]));
    } else {
      onButton((ButtonId)i, events[i]);
    }
  }

  #ifdef LORIINI_POWER_OFF
  // Holding PWR switches off, on top of the long press event it reports first
  CButton &power = buttons[(uint8_t)ButtonId::POWER];
  if (!power.isPressed()) {
    powerHoldHandled = false;
  } else if (!powerHoldHandled && power.pressedFor() >= POWER_OFF_HOLD_MS) {
    powerHoldHandled = true;
    powerOff();
  }
  #endif
}

void CDevice::onButton(ButtonId id, ButtonEvent event) {
  Log.infoln("Button %s: %s", buttonIdToString(id), buttonEventToString(event));

  // Screen first, so a sound setting it changes applies to this button's sound
  #ifdef LORIINI_SCREEN
  display->onButton(id, event);
  #endif

  #ifdef LORIINI_BUZZER
  switch (event) {
    case ButtonEvent::CLICK:        buzzer.play(BuzzerSound::CLICK); break;
    case ButtonEvent::DOUBLE_CLICK: buzzer.play(BuzzerSound::DOUBLE_CLICK); break;
    case ButtonEvent::LONG_PRESS:   buzzer.play(BuzzerSound::LONG_PRESS); break;
    default: break;
  }
  #endif
}
#endif

void CDevice::handleTouch() {
  #ifdef LORIINI_TOUCH
  #ifdef LORIINI_SCREEN
  touch.setDoubleTap(display->wantsDoubleTap());
  #endif
  TouchEvent event = touch.loop();
  const bool drop = inputActivity(touch.isTouched());
  #ifdef LORIINI_BUZZER
  if (touch.isTouched() && !drop) {
    buzzer.prepare();
  }
  #endif
  if (event == TouchEvent::NONE) return;
  if (drop) {
    Log.verboseln("Touch %s (woke the screen)", touchEventToString(event));
    return;
  }
  Log.infoln("Touch %s at %i,%i", touchEventToString(event), touch.getX(), touch.getY());
  bool handled = false;
  #ifdef LORIINI_SCREEN
  handled = display->onTouch(event, touch.getX(), touch.getY());
  #endif
  #ifdef LORIINI_BUZZER
  if (handled) {
    // Only gestures that did something, so stray touches stay quiet
    switch (event) {
      case TouchEvent::DOUBLE_TAP: buzzer.play(BuzzerSound::DOUBLE_CLICK); break;
      case TouchEvent::LONG_PRESS: buzzer.play(BuzzerSound::LONG_PRESS); break;
      default:                     buzzer.play(BuzzerSound::CLICK); break;
    }
  }
  #endif
  (void)handled;
  #endif
}

void CDevice::handlePowerOff() {
  #ifdef LORIINI_POWER_OFF
  if (powerOffRequested && millis() - tsPowerOff > POWER_OFF_DELAY_MS) {
    // If the board keeps running (USB power on the LCD board), it can be switched off again later
    powerOffRequested = false;
    #ifdef PWR_SYS_EN
    Log.noticeln("Releasing power latch");
    digitalWrite(PWR_SYS_EN, LOW);
    delay(500);
    digitalWrite(PWR_SYS_EN, HIGH);
    #else
    BOARD_powerOff();
    #endif
  }
  #endif
}

void CDevice::handleRestart() {
  if (restartRequested && millis() - tsRestart > RESTART_DELAY_MS) {
    Log.noticeln("Restarting");
    ESP.restart();
  }
}

#ifdef LORIINI_WIFI
void CDevice::forgetWifi() {
  Log.noticeln("Forgetting WiFi network '%s'", configuration.wifiSsid);
  strcpy(configuration.wifiSsid, "");
  strcpy(configuration.wifiPassword, "");
  CONFIG_save();
  showMessage("Restarting...", RESTART_DELAY_MS + 2000);
  restartRequested = true;
  tsRestart = millis();
}
#endif

#ifdef LORIINI_POWER_OFF
void CDevice::powerOff() {
  Log.noticeln("Powering off");
  showMessage("Powering off", POWER_OFF_DELAY_MS + 1000);
  #ifdef LORIINI_BUZZER
  buzzer.play(BuzzerSound::POWER_OFF);
  #endif
  powerOffRequested = true;
  tsPowerOff = millis();
}
#endif
