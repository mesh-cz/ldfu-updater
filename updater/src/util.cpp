#include "util.h"
#include "ble.h"
#include "wifi_ap.h"

#include <Arduino.h>
#include <stdarg.h>
#include <stdio.h>

void emit(const char *fmt, ...)
{
  char line[512];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(line, sizeof(line), fmt, ap);
  va_end(ap);
  Serial.println(line);
  ble::send_line(line);
  wifi::send_line(line);
}

void emit_error(const char *msg)
{
  emit("{\"ev\":\"error\",\"msg\":\"%s\"}", msg);
}

// CRC32 (IEEE 802.3), as in START and the bootloader.
uint32_t crc32_update(uint32_t crc, const uint8_t *data, size_t len)
{
  static uint32_t table[256];
  if (table[1] == 0)
  {
    for (uint32_t i = 0; i < 256; i++)
    {
      uint32_t c = i;
      for (int b = 0; b < 8; b++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
      table[i] = c;
    }
  }
  crc = ~crc;
  while (len--) crc = (crc >> 8) ^ table[(crc ^ *data++) & 0xFF];
  return ~crc;
}
