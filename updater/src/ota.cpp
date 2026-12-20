#include "ota.h"
#include "board.h"
#include "display.h"
#include "util.h"

#include <Arduino.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <mbedtls/base64.h>

// The board mark: in every image of this build, so an image for another board
// (or no updater at all) is refused. Kept by `used` and read in mark().
extern "C" const char LDFU_UPDATER_MARK[] __attribute__((used)) = "LDFU-UPDATER-BOARD:" LDFU_BOARD_ID ";";

#define APP_DESC_OFFSET 32            // esp_image_header_t (24) + first segment header (8)
#define APP_DESC_MAGIC  0xABCD5432u   // esp_app_desc_t.magic_word

namespace
{
  bool     s_active;
  uint32_t s_size;
  uint32_t s_done;
  uint32_t s_crc;
  size_t   s_mark_at;    // characters of the mark matched so far (it spans lines)
  bool     s_mark_found;
  uint8_t  s_pct = 255;

  void fail(const char *msg)
  {
    if (s_active) Update.abort();
    s_active = false;
    display::ota_progress(0, 0, msg);
    emit_error(msg);
  }

  // The mark has no repeated prefix (its only 'L' is the first character).
  void find_mark(const uint8_t *p, size_t n)
  {
    const char *m = LDFU_UPDATER_MARK;
    size_t const len = strlen(m);
    for (size_t i = 0; i < n && !s_mark_found; i++)
    {
      if ((char) p[i] == m[s_mark_at]) s_mark_at++;
      else s_mark_at = (char) p[i] == m[0] ? 1 : 0;
      if (s_mark_at == len) s_mark_found = true;
    }
  }
}

const char *ota::mark()
{
  return LDFU_UPDATER_MARK;
}

bool ota::active()
{
  return s_active;
}

void ota::cancel()
{
  if (s_active) Update.abort();
  s_active = false;
}

void ota::put(uint32_t size, const char *name)
{
  (void) name;
  cancel();
  if (size < 4096) { emit_error("put: bad size"); return; }
  const esp_partition_t *part = esp_ota_get_next_update_partition(nullptr);
  if (!part) { emit_error("put ota: no second application partition"); return; }
  if (size > part->size) { emit_error("put ota: too large for the application partition"); return; }
  if (!Update.begin(size, U_FLASH)) { emit_error("put ota: cannot start"); return; }
  s_active     = true;
  s_size       = size;
  s_done       = 0;
  s_crc        = 0;
  s_mark_at    = 0;
  s_mark_found = false;
  s_pct        = 255;
  display::ota_progress(0, size, nullptr);
  emit("{\"ev\":\"put\",\"kind\":\"ota\",\"size\":%lu}", (unsigned long) size);
}

void ota::write(uint32_t offset, const char *b64)
{
  if (!s_active) { emit_error("w: no upload"); return; }
  if (offset != s_done) { emit("{\"ev\":\"error\",\"msg\":\"w: offset\",\"expect\":%lu}", (unsigned long) s_done); return; }
  uint8_t buf[768];
  size_t n = 0;
  if (mbedtls_base64_decode(buf, sizeof(buf), &n, (const unsigned char *) b64, strlen(b64)) != 0 || s_done + n > s_size)
  {
    emit_error("w: bad data");
    return;
  }
  // The start of an application image: magic byte, then the app description.
  // A merged.bin starts with the second-stage bootloader instead.
  if (s_done == 0 && (n < APP_DESC_OFFSET + 4 || buf[0] != 0xE9 || rd32(&buf[APP_DESC_OFFSET]) != APP_DESC_MAGIC))
  {
    fail("put ota: not an application image (use the -app.bin file, not merged.bin)");
    return;
  }
  find_mark(buf, n);
  if (Update.write(buf, n) != n) { fail("w: flash write failed"); return; }
  s_crc = crc32_update(s_crc, buf, n);
  s_done += n;
  uint8_t const pct = (uint8_t)((uint64_t) s_done * 100 / s_size);
  if (pct != s_pct) { s_pct = pct; display::ota_progress(s_done, s_size, nullptr); }
  emit("{\"ev\":\"w\",\"done\":%lu}", (unsigned long) s_done);
}

void ota::end(uint32_t crc)
{
  if (!s_active) { emit_error("end: no upload"); return; }
  if (s_done != s_size) { fail("end: incomplete"); return; }
  if (s_crc != crc) { fail("end: CRC32 mismatch"); return; }
  if (!s_mark_found) { fail("put ota: not an updater image for this board (" LDFU_BOARD_ID ")"); return; }
  if (!Update.end(true))
  {
    char msg[80];
    snprintf(msg, sizeof(msg), "put ota: image check failed (%s)", Update.errorString());
    fail(msg);
    return;
  }
  s_active = false;
  emit("{\"ev\":\"end\",\"kind\":\"ota\",\"crc\":\"%08lX\"}", (unsigned long) crc);
  emit("{\"ev\":\"ota\",\"state\":\"restart\"}");
  display::ota_progress(s_size, s_size, nullptr);
  delay(1500);   // the lines leave over USB, Bluetooth and Wi-Fi
  ESP.restart();
}
