#include "power.h"
#include "board.h"
#include "display.h"
#include "radio.h"
#include "util.h"
#include "wifi_ap.h"

#include <Arduino.h>
#include <driver/gpio.h>
#include <esp_sleep.h>

#define SAMPLE_MS      5000u    // battery reading this often
#define ADC_MULT       5.42f    // MeshCore heltec_v3 / heltec_v4
#define NO_BATT_MV     2500     // below: no battery (or no measurement)
#define LOW_MV         3300     // below, steady: power off
#define LOW_SAMPLES    6        // 6 x 5 s = 30 s
#define LOW_SPREAD_MV  150      // steady: readings within this range (a charger with no cell jumps around)

namespace
{
  uint16_t s_mv;
  uint32_t s_sample_ms;
  int      s_low_n;
  uint16_t s_low_min, s_low_max;
  bool     s_adc_high = true;   // level of PIN_ADC_CTRL that switches the divider on

  // Pins radio::shutdown() and off() hold through the sleep.
  const int HELD[] = { PIN_LORA_NSS, PIN_LORA_RXEN, PIN_LED, PIN_VEXT,
#if LDFU_FEM_HELTEC_V4
                       PIN_FEM_POWER, PIN_FEM_CSD, PIN_KCT_CTX, PIN_GC1109_CPS,
#endif
  };

  uint16_t read_mv()
  {
#if PIN_VBAT_READ >= 0
    analogReadResolution(10);
    digitalWrite(PIN_ADC_CTRL, s_adc_high ? HIGH : LOW);
    delay(10);
    uint32_t raw = 0;
    for (int i = 0; i < 8; i++) raw += analogRead(PIN_VBAT_READ);
    raw /= 8;
    digitalWrite(PIN_ADC_CTRL, s_adc_high ? LOW : HIGH);
    return (uint16_t)(ADC_MULT * (3.3f / 1024.0f) * raw * 1000.0f);
#else
    return 0;
#endif
  }
}

void power::begin()
{
  gpio_deep_sleep_hold_dis();
  for (int pin : HELD)
    if (pin >= 0) gpio_hold_dis((gpio_num_t) pin);
#if PIN_ADC_CTRL >= 0
#if ADC_CTRL_ACTIVE < 0
  pinMode(PIN_ADC_CTRL, INPUT);   // Heltec V3: the pull shows the inactive level
  delay(1);
  s_adc_high = digitalRead(PIN_ADC_CTRL) == LOW;
#else
  s_adc_high = ADC_CTRL_ACTIVE != 0;
#endif
  pinMode(PIN_ADC_CTRL, OUTPUT);
  digitalWrite(PIN_ADC_CTRL, s_adc_high ? LOW : HIGH);
#endif
  s_mv = read_mv();
  s_sample_ms = millis();
}

void power::task()
{
  if (!has_battery() || millis() - s_sample_ms < SAMPLE_MS) return;
  s_sample_ms = millis();
  s_mv = read_mv();
  if (s_mv > NO_BATT_MV && s_mv < LOW_MV)
  {
    if (s_low_n == 0 || s_mv < s_low_min) s_low_min = s_mv;
    if (s_low_n == 0 || s_mv > s_low_max) s_low_max = s_mv;
    if (++s_low_n >= LOW_SAMPLES && s_low_max - s_low_min <= LOW_SPREAD_MV) off("battery");
  }
  else s_low_n = 0;
}

bool power::has_battery()
{
  return PIN_VBAT_READ >= 0;
}

uint16_t power::battery_mv()
{
  return has_battery() && s_mv > NO_BATT_MV ? s_mv : 0;
}

int power::battery_pct()
{
  uint16_t const mv = battery_mv();
  if (!mv) return -1;
  // Li-ion at rest, roughly
  static const uint16_t T[][2] = { { 4200, 100 }, { 4100, 90 }, { 4000, 78 }, { 3900, 65 }, { 3800, 50 },
                                   { 3700, 32 }, { 3600, 15 }, { 3500, 6 }, { 3400, 2 }, { 3300, 0 } };
  if (mv >= T[0][0]) return 100;
  for (size_t i = 1; i < sizeof(T) / sizeof(T[0]); i++)
    if (mv >= T[i][0])
      return T[i][1] + (int)(mv - T[i][0]) * (T[i - 1][1] - T[i][1]) / (T[i - 1][0] - T[i][0]);
  return 0;
}

void power::off(const char *reason)
{
  emit("{\"ev\":\"off\",\"reason\":\"%s\",\"battery_mv\":%u}", reason, (unsigned) battery_mv());
  delay(300);                          // the line leaves over USB, Bluetooth and Wi-Fi
  display::off_screen(!strcmp(reason, "battery"));   // a few seconds of "press RST", then dark
  wifi::set_active(false);
  radio::shutdown();
#if PIN_VEXT >= 0
  pinMode(PIN_VEXT, OUTPUT);
  digitalWrite(PIN_VEXT, HIGH);        // Vext (OLED) off
  gpio_hold_en((gpio_num_t) PIN_VEXT);
#endif
  gpio_deep_sleep_hold_en();
  Serial.flush();
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  esp_deep_sleep_start();              // no wake-up source: only RST starts it again
}
