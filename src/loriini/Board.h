#pragma once

// Pin map of the target hardware, picked by a build flag in the gadget's platformio.ini:
//   -D WAVESHARE_ESP32S3_TOUCH_LCD_169   the Waveshare board, with its screen, touch, buttons, buzzer
//   -D WAVESHARE_ESP32S3_TOUCH_AMOLED_18 the Waveshare 1.8" AMOLED board, with its screen, touch, buttons
//   -D WAVESHARE_ESP32C5_TOUCH_AMOLED_18 the same on an ESP32-C5 (dual band WiFi), with other pins
//   -D LORIINI_HEADLESS                  any ESP32 / ESP8266 board, used through the web UI and MQTT
//
// Waveshare values from https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.69 ("new" board revision - the
// one with the model name printed on it; the old one differs in the buzzer, RTC interrupt and power
// latch pins, noted below).
//
// Code using a pin checks for its macro: no PWR_SYS_EN = no power latch, no BOOT_BUTTON_PIN = no
// buttons, no BUZZER_PIN or CODEC_I2C_ADDR = no sounds, no BAT_ADC_PIN = no battery.

#if defined(WAVESHARE_ESP32S3_TOUCH_LCD_169)

  #define BOARD_NAME "Waveshare ESP32-S3-Touch-LCD-1.69"

  // ST7789V2 1.69" IPS LCD, 240x280, 4-wire SPI (write only). The controller RAM is 240x320 and the
  // panel sits 20 rows in, hence the row offset. Corners are rounded (5mm radius) - keep content
  // away from them, see SCREEN_SAFE_INSET.
  #define LCD_DC    4
  #define LCD_CS    5
  #define LCD_SCK   6
  #define LCD_MOSI  7
  #define LCD_RST   8
  #define LCD_BL    15    // Backlight, active high, PWM dimmable
  #define LCD_WIDTH  240
  #define LCD_HEIGHT 280
  #define LCD_COL_OFFSET 0
  #define LCD_ROW_OFFSET 20
  #define LCD_SPI_HZ 40000000

  // Shared I2C bus: CST816T touch (0x15), QMI8658 IMU (0x6B), PCF85063 RTC (0x51)
  #define I2C_SDA   11
  #define I2C_SCL   10
  #define TP_RST    13
  #define TP_INT    14
  #define TOUCH_I2C_ADDR 0x15
  #define TOUCH_MIRROR_X 0  // Set to 1 if swipes come out reversed left/right
  #define TOUCH_MIRROR_Y 0
  #define I2C_HZ 400000
  #define IMU_I2C_ADDR   0x6B
  #define IMU_INT   38
  #define RTC_I2C_ADDR   0x51
  #define RTC_INT   39    // old board: 41

  // Power: pressing PWR powers the board from the battery; firmware must hold SYS_EN high to stay on
  // after the button is released, and pull it low to switch off. SYS_OUT reads the PWR button (low = pressed).
  #define PWR_SYS_EN  41  // old board: 35
  #define PWR_SYS_OUT 40  // old board: 36
  #define BUZZER_PIN  42  // Passive buzzer; keep low when idle. old board: 33
  #define BOOT_BUTTON_PIN 0

  // Battery voltage through a 200K/100K divider: VBAT = VADC * 3
  #define BAT_ADC_PIN 1
  #define BAT_ADC_MULTIPLIER 3.0f

  // Free GPIOs on the extension header: 2, 3, 17, 18 (plus the I2C bus above)

#elif defined(WAVESHARE_ESP32S3_TOUCH_AMOLED_18)

  // Waveshare ESP32-S3-Touch-AMOLED-1.8, from https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.8, its
  // schematic and the Arduino demos' pin_config.h. Two revisions, told apart at boot by the touch chip
  // (BoardIO.h): V1 has an SH8601 panel and FT3168 touch, V2 (shipped since May 2026) a CO5300 panel and
  // CST820 touch.
  #define BOARD_NAME "Waveshare ESP32-S3-Touch-AMOLED-1.8"

  // 1.8" AMOLED, 368x448, QSPI (write only). Brightness is a panel command: there is no backlight pin.
  // The UI is laid out for 240 pixels across, so it is drawn at 240x292 (the panel's aspect ratio) and
  // scaled up 23/15 when sent to the panel; LCD_WIDTH / LCD_HEIGHT are the UI's size, PANEL_* the panel's.
  #define LCD_CS    12
  #define LCD_SCK   11
  #define LCD_SDIO0 4
  #define LCD_SDIO1 5
  #define LCD_SDIO2 6
  #define LCD_SDIO3 7
  #define LCD_TE    13
  #define PANEL_WIDTH  368
  #define PANEL_HEIGHT 448
  #define LCD_WIDTH  240
  #define LCD_HEIGHT 292
  #define LCD_SPI_HZ 40000000
  #define LCD_CO5300_COL_OFFSET 16   // V2 panel (Waveshare's demos)

  // Shared I2C bus: touch (CST820 0x15 or FT3168 0x38), TCA9554 I/O expander (0x20), AXP2101 power
  // management (0x34), ES8311 audio codec (0x18), PCF85063 RTC (0x51), QMI8658 IMU (0x6B)
  #define I2C_SDA   15
  #define I2C_SCL   14
  #define I2C_HZ 400000
  #define TP_INT    21
  #define TOUCH_I2C_ADDR     0x15    // CST820 (V2), CST816 registers
  #define TOUCH_I2C_ADDR_ALT 0x38    // FT3168 (V1), the same coordinate registers
  #define TOUCH_MIRROR_X 0
  #define TOUCH_MIRROR_Y 0
  #define IMU_I2C_ADDR   0x6B
  #define RTC_I2C_ADDR   0x51
  #define CODEC_I2C_ADDR 0x18

  // TCA9554 I/O expander: resets, display power and the PWR button
  #define EXPANDER_I2C_ADDR 0x20
  #define EXIO_LCD_RESET  0
  #define EXIO_LCD_POWER  1          // DSI_PWR_EN, high = on
  #define EXIO_TP_RESET   2
  #define EXIO_RTC_INT    3
  #define EXIO_PWR_BUTTON 4          // High while PWR is pressed
  #define EXIO_PMU_INT    5
  #define EXIO_IMU_INT    6
  #define EXIO_SD_CS      7
  // What BOARD_begin() drives: the lines that are outputs, their levels during the reset pulse and after
  #define EXIO_OUTPUTS       (bit(EXIO_LCD_RESET) | bit(EXIO_LCD_POWER) | bit(EXIO_TP_RESET))
  #define EXIO_OUTPUTS_RESET 0
  #define EXIO_OUTPUTS_ON    EXIO_OUTPUTS

  // Power: an AXP2101 keeps the board on once PWR (or USB) has switched it on, so there is no latch to
  // hold; it measures the battery and switches the board off on request. PWR also goes to its
  // power-on input, which switches the board off by itself after a long hold.
  #define PMU_I2C_ADDR 0x34
  #define BOOT_BUTTON_PIN 0

  // ES8311 codec (0x18) and speaker amplifier, for the button sounds (Speaker.cpp; the microphone and MCLK
  // aren't used), microSD on SDMMC 1-bit
  #define I2S_MCLK 16
  #define I2S_BCLK 9
  #define I2S_WS   45
  #define I2S_DOUT 8     // To the codec
  #define I2S_DIN  10    // From the codec
  #define PA_CTRL  46    // Amplifier enable
  #define SD_CLK   2
  #define SD_CMD   1
  #define SD_D0    3

  // Free GPIOs on the test pads: 17, 18, 38-42 (plus the I2C bus above, on the header)

#elif defined(WAVESHARE_ESP32C5_TOUCH_AMOLED_18)

  // Waveshare ESP32-C5-Touch-AMOLED-1.8 (ESP32-C5HR8: 8MB quad PSRAM, 16MB flash), from the pin tables of
  // https://docs.waveshare.net/ESP32-C5-Touch-AMOLED-1.8 (the English page isn't online yet) and the
  // demos at https://gitee.com/waveshare/esp32-c5-touch-amoled-1.8. The S3 board's V2 hardware (CO5300
  // panel, CST820 touch, the same I2C chips) on other pins; there is only one revision.
  #define BOARD_NAME "Waveshare ESP32-C5-Touch-AMOLED-1.8"

  // 1.8" AMOLED, 368x448, QSPI (write only), drawn at 240x292 and scaled up like on the S3 board above
  #define LCD_CS    10
  #define LCD_SCK   6      // Shared with the microSD slot, as SDIO0 (MOSI) and SDIO1 (MISO) are
  #define LCD_SDIO0 7
  #define LCD_SDIO1 2
  #define LCD_SDIO2 5
  #define LCD_SDIO3 4
  #define LCD_TE    1
  #define PANEL_WIDTH  368
  #define PANEL_HEIGHT 448
  #define LCD_WIDTH  240
  #define LCD_HEIGHT 292
  #define LCD_SPI_HZ 40000000
  #define LCD_CO5300_COL_OFFSET 16

  // Shared I2C bus: CST820 touch (0x15), TCA9554 I/O expander (0x20), AXP2101 power management (0x34),
  // ES8311 audio codec (0x18), PCF85063 RTC (0x51), QMI8658 IMU (0x6B)
  #define I2C_SDA   8
  #define I2C_SCL   9
  #define I2C_HZ 400000
  #define TP_INT    3
  #define TOUCH_I2C_ADDR 0x15
  #define TOUCH_MIRROR_X 0
  #define TOUCH_MIRROR_Y 0
  #define IMU_I2C_ADDR   0x6B
  #define RTC_I2C_ADDR   0x51
  #define RTC_INT   0
  #define CODEC_I2C_ADDR 0x18

  // TCA9554 I/O expander: not the S3 board's order
  #define EXPANDER_I2C_ADDR 0x20
  #define EXIO_TP_RESET   0
  #define EXIO_LCD_RESET  1
  #define EXIO_SD_CS      2          // High: the card has to ignore the display's traffic on its pins
  #define EXIO_PA_CTRL    3          // Speaker amplifier enable, high only around sounds and input
  #define EXIO_PWR_BUTTON 4          // High while PWR is pressed
  #define EXIO_PMU_INT    5
  #define EXIO_IMU_INT    6
  #define EXIO_IMU_INT2   7
  #define EXIO_OUTPUTS       (bit(EXIO_TP_RESET) | bit(EXIO_LCD_RESET) | bit(EXIO_SD_CS) | bit(EXIO_PA_CTRL))
  #define EXIO_OUTPUTS_RESET bit(EXIO_SD_CS)
  #define EXIO_OUTPUTS_ON    (bit(EXIO_TP_RESET) | bit(EXIO_LCD_RESET) | bit(EXIO_SD_CS))

  // Power: an AXP2101, as on the S3 board
  #define PMU_I2C_ADDR 0x34
  #define BOOT_BUTTON_PIN 28

  // ES8311 codec, for the button sounds (Speaker.cpp). The microphone and MCLK aren't used: Waveshare's demo
  // clocks the codec from BCLK as well
  #define I2S_MCLK 27
  #define I2S_BCLK 25
  #define I2S_WS   24
  #define I2S_DOUT 26    // To the codec
  #define I2S_DIN  23    // From the codec

  // Free GPIOs on the pads: 11 (TXD), 12 (RXD), plus the I2C bus above

#elif defined(LORIINI_HEADLESS)

  // Any ESP32 / ESP8266 board without the Waveshare screen: no buttons, buzzer, battery or power latch,
  // only an I2C bus for external chips. It is on the board's default pins unless I2C_SDA / I2C_SCL are
  // set as build flags:
  //   ESP32 DevKit 21 / 22, ESP32-C3 boards 7 / 6, ESP32-S3 DevKits 8 / 9, XIAO ESP32C3 D4 / D5 (6 / 7),
  //   XIAO ESP32S3 D4 / D5 (5 / 6), XIAO ESP32C6 D4 / D5 (22 / 23), ESP8266 D2 / D1 (4 / 5)

  #ifndef BOARD_NAME
    #if defined(ARDUINO_XIAO_ESP32C3)
      #define BOARD_NAME "Seeed XIAO ESP32C3"
    #elif defined(ARDUINO_XIAO_ESP32S3)
      #define BOARD_NAME "Seeed XIAO ESP32S3"
    #elif defined(ARDUINO_XIAO_ESP32C6)
      #define BOARD_NAME "Seeed XIAO ESP32C6"
    #elif defined(ARDUINO_XIAO_ESP32C5)
      #define BOARD_NAME "Seeed XIAO ESP32C5"
    #elif defined(ESP8266)
      #define BOARD_NAME "ESP8266"
    #elif defined(CONFIG_IDF_TARGET_ESP32C3)
      #define BOARD_NAME "ESP32-C3"
    #elif defined(CONFIG_IDF_TARGET_ESP32S3)
      #define BOARD_NAME "ESP32-S3"
    #elif defined(CONFIG_IDF_TARGET_ESP32C6)
      #define BOARD_NAME "ESP32-C6"
    #else
      #define BOARD_NAME "ESP32"
    #endif
  #endif

  // ESP32-C3 boards other than the XIAO: not the core's 8 / 9, which on the C3 SuperMini and many others
  // are the LED (a strapping pin) and the BOOT button
  #if defined(CONFIG_IDF_TARGET_ESP32C3) && !defined(ARDUINO_XIAO_ESP32C3)
    #ifndef I2C_SDA
      #define I2C_SDA GPIO_NUM_7
    #endif
    #ifndef I2C_SCL
      #define I2C_SCL GPIO_NUM_6
    #endif
  #endif

  #ifndef I2C_SDA
    #define I2C_SDA SDA
  #endif
  #ifndef I2C_SCL
    #define I2C_SCL SCL
  #endif
  #ifndef I2C_HZ
    #define I2C_HZ 100000   // Standard mode: breakouts on longer wires
  #endif

#else
  #error "Unknown board - define WAVESHARE_ESP32S3_TOUCH_LCD_169, WAVESHARE_ESP32S3_TOUCH_AMOLED_18, WAVESHARE_ESP32C5_TOUCH_AMOLED_18 or LORIINI_HEADLESS (see platformio.ini) or add a pin map here"
#endif

// The panel's own size when the UI is drawn smaller and scaled up to it
#if defined(LCD_WIDTH) && !defined(PANEL_WIDTH)
  #define PANEL_WIDTH  LCD_WIDTH
  #define PANEL_HEIGHT LCD_HEIGHT
#endif
