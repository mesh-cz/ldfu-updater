// LDFU updater: board wiring. platformio.ini selects the board with one of
//   LDFU_BOARD_HELTEC_V4        Heltec WiFi LoRa 32 V4 (GC1109 / KCT8103L front end, OLED)
//   LDFU_BOARD_HELTEC_V3        Heltec WiFi LoRa 32 V3 (SX1262 alone, OLED)
//   LDFU_BOARD_XIAO_S3_WIO      Seeed XIAO ESP32-S3 + Wio-SX1262 kit (no display)
// Pins as in the MeshCore variants heltec_v4, heltec_v3 and xiao_s3_wio.
// -1 = not present.
#pragma once

#if defined(LDFU_BOARD_HELTEC_V4)

#define LDFU_BOARD_ID      "heltec_v4"
#define LDFU_BOARD_NAME    "Heltec V4"
#define PIN_LORA_NSS       8
#define PIN_LORA_SCK       9
#define PIN_LORA_MOSI      10
#define PIN_LORA_MISO      11
#define PIN_LORA_RST       12
#define PIN_LORA_BUSY      13
#define PIN_LORA_DIO1      14
#define PIN_LORA_RXEN      -1   // antenna switch: DIO2 only
#define LDFU_FEM_HELTEC_V4 1    // GC1109 (V4.2) or KCT8103L (V4.3), told apart at start
#define PIN_FEM_POWER      7    // front end LDO enable
#define PIN_FEM_CSD        2    // front end chip enable; its pull level tells the type
#define PIN_GC1109_CPS     46   // GC1109: HIGH = full PA
#define PIN_KCT_CTX        5    // KCT8103L: HIGH = TX / LNA bypass, LOW = LNA on
#define PIN_LED            35
#define PIN_VEXT           36   // Vext (OLED power), LOW = on, as MeshCore leaves it
#define PIN_USER_BTN       0    // PRG button, LOW = pressed
#define PIN_OLED_SDA       17
#define PIN_OLED_SCL       18
#define PIN_OLED_RST       21
#define LDFU_HAS_DISPLAY   1    // built in: the Bluetooth PIN is random and shown on it
#define LDFU_TX_NOTE       "22 = ~28-30 dBm after the front end"
#define PIN_VBAT_READ      1    // battery divider (MeshCore heltec_v4: x5.42)
#define PIN_ADC_CTRL       37   // switches the divider on
#define ADC_CTRL_ACTIVE    1    // HIGH = measuring

#elif defined(LDFU_BOARD_HELTEC_V3)

#define LDFU_BOARD_ID      "heltec_v3"
#define LDFU_BOARD_NAME    "Heltec V3"
#define PIN_LORA_NSS       8
#define PIN_LORA_SCK       9
#define PIN_LORA_MOSI      10
#define PIN_LORA_MISO      11
#define PIN_LORA_RST       12
#define PIN_LORA_BUSY      13
#define PIN_LORA_DIO1      14
#define PIN_LORA_RXEN      -1
#define LDFU_FEM_HELTEC_V4 0
#define PIN_LED            35
#define PIN_VEXT           36   // Vext (OLED power), LOW = on
#define PIN_USER_BTN       0    // PRG button, LOW = pressed
#define PIN_OLED_SDA       17
#define PIN_OLED_SCL       18
#define PIN_OLED_RST       21
#define LDFU_HAS_DISPLAY   1
#define LDFU_TX_NOTE       "22 dBm, no front end"
#define PIN_VBAT_READ      1
#define PIN_ADC_CTRL       37
#define ADC_CTRL_ACTIVE    -1   // depends on the revision: the opposite of the pin's pull at the start

#elif defined(LDFU_BOARD_XIAO_S3_WIO)

#define LDFU_BOARD_ID      "xiao_s3_wio"
#define LDFU_BOARD_NAME    "XIAO ESP32-S3 + Wio-SX1262"
#define PIN_LORA_NSS       41
#define PIN_LORA_SCK       7
#define PIN_LORA_MOSI      9
#define PIN_LORA_MISO      8
#define PIN_LORA_RST       42
#define PIN_LORA_BUSY      40
#define PIN_LORA_DIO1      39
#define PIN_LORA_RXEN      38   // antenna switch: RXEN HIGH while receiving, together with DIO2
#define LDFU_FEM_HELTEC_V4 0
#define PIN_LED            -1
#define PIN_VEXT           -1
#define PIN_USER_BTN       21   // user button of the Wio-SX1262 kit, LOW = pressed
#define PIN_OLED_SDA       5    // D4: an SSD1306 added on the I2C pins is used when found
#define PIN_OLED_SCL       6    // D5
#define PIN_OLED_RST       -1
#define LDFU_HAS_DISPLAY   0    // the Bluetooth PIN is fixed (default 123456, command ble pin)
#define LDFU_TX_NOTE       "22 dBm, no front end"
#define PIN_VBAT_READ      -1   // no battery measurement
#define PIN_ADC_CTRL       -1
#define ADC_CTRL_ACTIVE    0

#else
#error "no board selected: define LDFU_BOARD_HELTEC_V4, LDFU_BOARD_HELTEC_V3 or LDFU_BOARD_XIAO_S3_WIO"
#endif

#define LDFU_BLE_PIN_DEFAULT 123456u   // boards without a built-in display
#define LDFU_WIFI_PASS_DEFAULT "1234567890"   // Wi-Fi on boards without a display, until `wifi pass` changes it
