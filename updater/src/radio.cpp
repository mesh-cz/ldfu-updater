#include "radio.h"
#include "config.h"

#include <Arduino.h>
#include <SPI.h>
#include <RadioLib.h>
#include <driver/rtc_io.h>

static SPIClass s_spi(FSPI);
static SX1262   s_radio = new Module(PIN_LORA_NSS, PIN_LORA_DIO1, PIN_LORA_RST, PIN_LORA_BUSY, s_spi);

static volatile bool s_irq;
static uint32_t      s_freq;
static bool          s_lna;
static bool          s_kct;   // Heltec V4 only: false GC1109 (V4.2), true KCT8103L (V4.3)

static void IRAM_ATTR on_dio1()
{
  s_irq = true;
}

static void led(bool on)
{
#if PIN_LED >= 0
  digitalWrite(PIN_LED, on ? HIGH : LOW);
#else
  (void) on;
#endif
}

// Front end, as the MeshCore heltec_v4 variant drives it (other boards have
// none). TX/RX switching of the antenna path itself is done by the SX1262
// through DIO2 (and RXEN on the XIAO + Wio-SX1262, set up in init()).
static void fem_rx()
{
#if LDFU_FEM_HELTEC_V4
  if (s_kct) digitalWrite(PIN_KCT_CTX, s_lna ? LOW : HIGH);
  else       digitalWrite(PIN_GC1109_CPS, LOW);
#endif
  led(false);
}

static void fem_tx()
{
#if LDFU_FEM_HELTEC_V4
  if (s_kct) digitalWrite(PIN_KCT_CTX, HIGH);
  else       digitalWrite(PIN_GC1109_CPS, HIGH);   // full PA
#endif
  led(true);
}

static void fem_init()
{
#if PIN_LED >= 0
  pinMode(PIN_LED, OUTPUT);
#endif
#if LDFU_FEM_HELTEC_V4
  rtc_gpio_hold_dis((gpio_num_t) PIN_FEM_POWER);
  rtc_gpio_hold_dis((gpio_num_t) PIN_FEM_CSD);
  rtc_gpio_hold_dis((gpio_num_t) PIN_KCT_CTX);
  pinMode(PIN_FEM_POWER, OUTPUT);
  digitalWrite(PIN_FEM_POWER, HIGH);
  delay(1);

  // GC1109 CSD has a pull-down, KCT8103L CSD a pull-up.
  pinMode(PIN_FEM_CSD, INPUT);
  delay(1);
  s_kct = digitalRead(PIN_FEM_CSD) == HIGH;
  pinMode(PIN_FEM_CSD, OUTPUT);
  digitalWrite(PIN_FEM_CSD, HIGH);
  pinMode(s_kct ? PIN_KCT_CTX : PIN_GC1109_CPS, OUTPUT);
#endif
  fem_rx();
}

static bool ok(int16_t st)
{
  return st == RADIOLIB_ERR_NONE;
}

bool radio::init(uint32_t freq_hz, int8_t power_dbm, bool lna)
{
  s_lna = lna;
  fem_init();
  s_spi.begin(PIN_LORA_SCK, PIN_LORA_MISO, PIN_LORA_MOSI, PIN_LORA_NSS);

  if (!ok(s_radio.beginFSK(freq_hz / 1e6f, LDFU_BITRATE_KBPS, LDFU_DEVIATION_KHZ, LDFU_RX_BW_KHZ,
                           power_dbm, LDFU_PREAMBLE_BITS, LDFU_TCXO_V, false)))
    return false;

  // Must match the bootloader (ldfu-bootloader src/ldfu/ldfu_radio.c):
  // sync "LD", BT 0.5, CRC16 CCITT not inverted (init 0x1D0F), whitening seed
  // 0x0100 (SX1262 reset value), variable length.
  uint8_t sync[2] = { 0x4C, 0x44 };
  bool good = ok(s_radio.setSyncWord(sync, 2)) &&
              ok(s_radio.setDataShaping(RADIOLIB_SHAPING_0_5)) &&
              ok(s_radio.setCRC(2, 0x1D0F, 0x1021, false)) &&
              ok(s_radio.setWhitening(true, 0x0100)) &&
              ok(s_radio.setDio2AsRfSwitch(true)) &&
#if PIN_LORA_RXEN >= 0
              (s_radio.setRfSwitchPins(PIN_LORA_RXEN, RADIOLIB_NC), true) &&
#endif
              ok(s_radio.setCurrentLimit(140)) &&
              ok(s_radio.setRxBoostedGainMode(true));
  if (!good) return false;

  s_freq = freq_hz;
  s_radio.setPacketReceivedAction(on_dio1);
  s_irq = false;
  return ok(s_radio.startReceive());
}

bool radio::set_freq(uint32_t freq_hz)
{
  if (freq_hz == s_freq) return true;
  s_radio.standby();
  bool const good = ok(s_radio.setFrequency(freq_hz / 1e6f));
  if (good) s_freq = freq_hz;
  s_irq = false;
  s_radio.startReceive();
  return good;
}

uint32_t radio::freq()
{
  return s_freq;
}

bool radio::set_power(int8_t power_dbm)
{
  s_radio.standby();
  bool const good = ok(s_radio.setOutputPower(power_dbm));
  s_irq = false;
  s_radio.startReceive();
  return good;
}

void radio::set_lna(bool on)
{
  s_lna = on;
  fem_rx();
}

bool radio::send(const uint8_t *buf, size_t len)
{
  fem_tx();
  int16_t const st = s_radio.transmit(buf, len);
  fem_rx();
  s_irq = false;
  s_radio.startReceive();
  return ok(st);
}

int radio::poll(uint8_t *buf, size_t cap, int8_t *rssi)
{
  if (!s_irq) return 0;
  s_irq = false;

  size_t const len = s_radio.getPacketLength();
  int16_t st = RADIOLIB_ERR_UNKNOWN;
  if (len > 0 && len <= cap) st = s_radio.readData(buf, len);
  if (rssi) *rssi = (int8_t) s_radio.getRSSI(true);
  s_radio.startReceive();
  return ok(st) ? (int) len : 0;
}

float radio::rssi_now()
{
  return s_radio.getRSSI(false);
}

static void hold_low(int pin)
{
  if (pin < 0) return;
  pinMode(pin, OUTPUT);
  digitalWrite(pin, LOW);
  gpio_hold_en((gpio_num_t) pin);
}

void radio::shutdown()
{
  s_radio.standby();
  s_radio.sleep(false);           // cold sleep: the SX1262 draws well under 1 uA
  pinMode(PIN_LORA_NSS, OUTPUT);
  digitalWrite(PIN_LORA_NSS, HIGH);
  gpio_hold_en((gpio_num_t) PIN_LORA_NSS);   // no stray chip select while asleep
  hold_low(PIN_LORA_RXEN);
  hold_low(PIN_LED);
#if LDFU_FEM_HELTEC_V4
  hold_low(s_kct ? PIN_KCT_CTX : PIN_GC1109_CPS);
  hold_low(PIN_FEM_CSD);
  hold_low(PIN_FEM_POWER);        // front end LDO off
#endif
}

const char *radio::fem_name()
{
#if LDFU_FEM_HELTEC_V4
  return s_kct ? "KCT8103L" : "GC1109";
#else
  return "none";
#endif
}
