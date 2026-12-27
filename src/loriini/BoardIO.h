#pragma once

#include "loriini/Configuration.h"

// The board's chips other than the screen and touch, on the shared I2C bus: the I/O expander and the
// power management IC and audio codec of the AMOLED boards (Board.h). Everything here runs in the main loop,
// like the rest of the I2C traffic, except BOARD_amplifier().

// After Wire.begin(), before the display and touch: on the AMOLED boards resets the panel and touch,
// powers the panel, tells the board revision and sets up the AXP2101. Nothing to do on other boards.
void BOARD_begin();

// Board revision as far as it matters to the firmware: on the S3 AMOLED board 1 (SH8601 panel, FT3168
// touch) or 2 (CO5300 panel, CST820 touch), told apart by which touch chip answers; 0 on other boards
uint8_t BOARD_revision();

// True for an address a chip on the board itself answers at, for gadgets that scan the bus for their
// own chips (an AHT sensor shares 0x38 with the V1 AMOLED board's touch chip, for one)
bool BOARD_isOnboardI2C(uint8_t address);

#ifdef EXPANDER_I2C_ADDR
// PWR button through the I/O expander, read at most every few ms (CButton polls it every loop)
bool BOARD_powerButtonPressed();
#endif

#ifdef CODEC_I2C_ADDR
// Sets the ES8311 up to play 16 bit stereo I2S at 24kHz, clocked by BCLK, which has to be running
bool BOARD_beginCodec();
// Speaker amplifier on / off; false if it couldn't be switched. Called from the sound task: it may only
// write to the I2C bus, never read. Wire locks each transfer, but what a read returned stays in a buffer
// all tasks share.
bool BOARD_amplifier(bool on);
#endif

#ifdef PMU_I2C_ADDR
// Battery voltage in volts from the AXP2101; without a battery its system voltage (the charger's), as
// the ADC divider of the LCD board reads then. NAN if it can't be read.
float BOARD_batteryVoltage();
// Switches every output off: the board stays off until PWR is pressed (or USB is plugged in)
void BOARD_powerOff();
#endif
