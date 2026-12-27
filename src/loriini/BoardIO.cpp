#include "loriini/BoardIO.h"

#include <Wire.h>
#include <ArduinoLog.h>

// TCA9554 registers
#define EXP_REG_INPUT   0x00
#define EXP_REG_OUTPUT  0x01
#define EXP_REG_CONFIG  0x03   // 1 = input (all on reset)

// AXP2101 registers (as XPowersLib uses them)
#define PMU_REG_STATUS1      0x00   // Bit 3: battery present
#define PMU_REG_COMMON_CFG   0x10   // Bit 0: power off
#define PMU_REG_ADC_ENABLE   0x30   // Bit 0: battery voltage, bit 1: TS pin, bit 3: system voltage
#define PMU_REG_ADC_VBAT     0x34   // 14 bits, mV: high 5 bits in 0x34, low 8 in 0x35
#define PMU_REG_ADC_VSYS     0x3A   // mV: high 6 bits in 0x3A, low 8 in 0x3B
#define PMU_REG_PRECHARGE    0x61   // Bits 0-3: precharge current, 25mA steps
#define PMU_REG_CHARGE       0x62   // Bits 0-4: charge current, 25mA steps up to 8 (200mA)
#define PMU_REG_TERMINATION  0x63   // Bits 0-3: current at which charging ends, 25mA steps
#define PMU_REG_CHARGE_V     0x64   // Bits 0-2: charge voltage, 3 = 4.2V
#define PMU_REG_BAT_DETECT   0x68   // Bit 0: battery detection

#define FT_REG_CHIP_ID 0xA0         // FT3x68 touch chips
#define FT3168_CHIP_ID 0x03

#define POWER_BUTTON_POLL_MS 10
#define TOUCH_BOOT_MS 300           // Longest wait for a touch chip to answer after its reset

static uint8_t revision = 0;

#if defined(EXPANDER_I2C_ADDR) || defined(PMU_I2C_ADDR)
static bool i2cWrite(uint8_t address, uint8_t reg, uint8_t value) {
  Wire.beginTransmission(address);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

static bool i2cRead(uint8_t address, uint8_t reg, uint8_t *buf, uint8_t len) {
  Wire.beginTransmission(address);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(address, len) != len) return false;
  for (uint8_t i = 0; i < len; i++) {
    buf[i] = Wire.read();
  }
  return true;
}

#endif

#ifdef PMU_I2C_ADDR
// Changes the masked bits of a register
static bool pmuUpdate(uint8_t reg, uint8_t mask, uint8_t bits) {
  uint8_t value;
  return i2cRead(PMU_I2C_ADDR, reg, &value, 1) && i2cWrite(PMU_I2C_ADDR, reg, (value & ~mask) | bits);
}
#endif

#ifdef TOUCH_I2C_ADDR_ALT
static bool i2cPresent(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

// The revision by its touch chip. An AHT sensor on the bus also answers at the V1 chip's 0x38, so the V2
// chip counts first, and 0x38 alone only once it says it's an FT3168 or the V2 chip had time to boot.
static uint8_t detectRevision() {
  const unsigned long start = millis();
  do {
    if (i2cPresent(TOUCH_I2C_ADDR)) return 2;
    uint8_t id;
    if (i2cRead(TOUCH_I2C_ADDR_ALT, FT_REG_CHIP_ID, &id, 1) && id == FT3168_CHIP_ID) return 1;
    delay(10);
  } while (millis() - start < TOUCH_BOOT_MS);
  if (i2cPresent(TOUCH_I2C_ADDR_ALT)) return 1;
  Log.warningln("No touch chip answers, taking the board for a V2");
  return 2;
}
#endif

void BOARD_begin() {
  #ifdef EXPANDER_I2C_ADDR
  // Pulses the panel and touch resets (as Waveshare's demos do), with the board's other outputs at their
  // levels (Board.h). The levels go first, so no line glitches when it becomes an output.
  if (!i2cWrite(EXPANDER_I2C_ADDR, EXP_REG_OUTPUT, EXIO_OUTPUTS_RESET)
      || !i2cWrite(EXPANDER_I2C_ADDR, EXP_REG_CONFIG, (uint8_t)~(EXIO_OUTPUTS))) {
    Log.errorln("I/O expander not found at 0x%x: no display, touch or PWR button", EXPANDER_I2C_ADDR);
  }
  delay(20);
  if (!i2cWrite(EXPANDER_I2C_ADDR, EXP_REG_OUTPUT, EXIO_OUTPUTS_ON)) {
    Log.errorln("I/O expander: couldn't end the display and touch reset");
  }
  delay(60);   // Touch controller boot after reset
  #endif

  #ifdef TOUCH_I2C_ADDR_ALT
  revision = detectRevision();
  Log.infoln("%s, V%u (%s)", BOARD_NAME, revision, revision == 1 ? "SH8601, FT3168" : "CO5300, CST820");
  #endif

  #ifdef PMU_I2C_ADDR
  // The AXP2101's power rails are set up by its factory defaults. Its battery readings are turned on, and
  // the battery thermistor (TS) pin's off, as in Waveshare's demos: measuring it can keep it from charging.
  if (!pmuUpdate(PMU_REG_BAT_DETECT, bit(0), bit(0))
      || !pmuUpdate(PMU_REG_ADC_ENABLE, bit(0) | bit(1) | bit(3), bit(0) | bit(3))) {
    Log.errorln("Power management IC not found at 0x%x: no battery level", PMU_I2C_ADDR);
  }
  #ifdef TOUCH_I2C_ADDR_ALT
  // Waveshare sets the charger up on V1 boards only, V2 keeps its own settings: 50mA precharge, 200mA (safe
  // for the small batteries that fit the case), done at 25mA, 4.2V
  if (revision == 1 && !(pmuUpdate(PMU_REG_PRECHARGE, 0x0F, 2) && pmuUpdate(PMU_REG_CHARGE, 0x1F, 8)
      && pmuUpdate(PMU_REG_TERMINATION, 0x0F, 1) && pmuUpdate(PMU_REG_CHARGE_V, 0x07, 3))) {
    Log.warningln("Power management IC: couldn't set the charger up");
  }
  #endif
  #endif
}

uint8_t BOARD_revision() {
  return revision;
}

bool BOARD_isOnboardI2C(uint8_t address) {
  #ifdef TOUCH_I2C_ADDR_ALT
  if (address == TOUCH_I2C_ADDR_ALT) return revision == 1;
  #endif
  static const uint8_t ONBOARD[] = {
    #ifdef TOUCH_I2C_ADDR
    TOUCH_I2C_ADDR,
    #endif
    #ifdef IMU_I2C_ADDR
    IMU_I2C_ADDR,
    #endif
    #ifdef RTC_I2C_ADDR
    RTC_I2C_ADDR,
    #endif
    #ifdef CODEC_I2C_ADDR
    CODEC_I2C_ADDR,
    #endif
    #ifdef EXPANDER_I2C_ADDR
    EXPANDER_I2C_ADDR,
    #endif
    #ifdef PMU_I2C_ADDR
    PMU_I2C_ADDR,
    #endif
    0   // Ends the list (and keeps it from being empty on boards without any)
  };
  for (const uint8_t *a = ONBOARD; *a; a++) {
    if (*a == address) return true;
  }
  return false;
}

#ifdef EXPANDER_I2C_ADDR
bool BOARD_powerButtonPressed() {
  static unsigned long tsRead = 0;
  static bool pressed = false;
  if (millis() - tsRead >= POWER_BUTTON_POLL_MS) {
    tsRead = millis();
    // Not pressed when it can't be read, or a button stuck down would switch the board off; a single
    // failed read is shorter than CButton's debounce
    uint8_t input;
    pressed = i2cRead(EXPANDER_I2C_ADDR, EXP_REG_INPUT, &input, 1) && (input & bit(EXIO_PWR_BUTTON));
  }
  return pressed;
}
#endif

#ifdef CODEC_I2C_ADDR
bool BOARD_beginCodec() {
  // What Waveshare's C5 audio demo (Espressif's codec driver) ends up writing for 24kHz without MCLK,
  // less the microphone's setup
  static const uint8_t RESET[][2] = {
    {0x44, 0x08},   // I2C noise filter. Twice, as in the driver: the chip can miss its first write
    {0x44, 0x08},
    {0x00, 0x1F}    // Reset
  };
  static const uint8_t SETUP[][2] = {
    {0x0D, 0xFA},   // Analog off while it's being set up
    {0x44, 0x08},   // The reset cleared it
    {0x44, 0x08},
    {0x01, 0x30},
    {0x02, 0x18},   // Internal clock = BCLK (32 x the sample rate) x 8
    {0x03, 0x10},   // ADC and DAC oversampling, dividers
    {0x04, 0x10},
    {0x05, 0x00},
    {0x06, 0x03},
    {0x07, 0x00},
    {0x08, 0xFF},
    {0x0B, 0x00},
    {0x0C, 0x00},
    {0x10, 0x1F},
    {0x11, 0x7F},
    {0x09, 0x0C},   // I2S format, 16 bit, in and out
    {0x0A, 0x0C},
    {0x00, 0x80},   // Run, as I2S slave
    {0x01, 0xBF},   // Clocks on, taken from BCLK
    {0x13, 0x10},   // Line output drive
    {0x0E, 0x02},   // Analog on, DAC on
    {0x12, 0x00},
    {0x14, 0x1A},
    {0x0D, 0x01},
    {0x37, 0x08},   // No equalizer
    {0x45, 0x00},
    {0x31, 0x00},   // Not muted
    {0x32, 0xBF}    // 0dB: the volume is in the samples
  };
  for (const auto &r : RESET) {
    i2cWrite(CODEC_I2C_ADDR, r[0], r[1]);   // A chip that isn't there shows below
  }
  delay(5);
  for (const auto &r : SETUP) {
    if (!i2cWrite(CODEC_I2C_ADDR, r[0], r[1]) && !i2cWrite(CODEC_I2C_ADDR, r[0], r[1])) {
      Log.errorln("Audio codec at 0x%x: register 0x%x couldn't be written", CODEC_I2C_ADDR, r[0]);
      return false;
    }
  }
  return true;
}

bool BOARD_amplifier(bool on) {
  #ifdef EXIO_PA_CTRL
  // Nothing else changes the expander's outputs after BOARD_begin(), so they needn't be read back
  return i2cWrite(EXPANDER_I2C_ADDR, EXP_REG_OUTPUT, EXIO_OUTPUTS_ON | (on ? bit(EXIO_PA_CTRL) : 0));
  #else
  digitalWrite(PA_CTRL, on ? HIGH : LOW);
  return true;
  #endif
}
#endif

#ifdef PMU_I2C_ADDR
float BOARD_batteryVoltage() {
  uint8_t status, adc[2];
  if (!i2cRead(PMU_I2C_ADDR, PMU_REG_STATUS1, &status, 1)) return NAN;
  uint16_t mv;
  if (status & bit(3)) {
    if (!i2cRead(PMU_I2C_ADDR, PMU_REG_ADC_VBAT, adc, 2)) return NAN;
    mv = ((adc[0] & 0x1F) << 8) | adc[1];
  } else {
    if (!i2cRead(PMU_I2C_ADDR, PMU_REG_ADC_VSYS, adc, 2)) return NAN;
    mv = ((adc[0] & 0x3F) << 8) | adc[1];
  }
  return mv / 1000.0f;
}

void BOARD_powerOff() {
  Log.noticeln("Power management IC: power off");
  Serial.flush();
  if (!pmuUpdate(PMU_REG_COMMON_CFG, bit(0), bit(0))) {
    Log.errorln("Power management IC: power off failed");
  }
}
#endif
