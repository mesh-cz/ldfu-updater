#include "store.h"
#include "config.h"
#include "util.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <mbedtls/base64.h>
#include <sys/stat.h>

#define MOUNT "/littlefs"

static const char *PATH_UP_BIN = "/up.bin";
static const char *PATH_UP_DAT = "/up.dat";

static File     s_up;
static bool     s_up_bin;      // an image (bin or bl), not the init packet
static bool     s_up_bl;       // the image is a bootloader
static uint32_t s_up_size;
static uint32_t s_up_done;
static char     s_up_name[STORE_NAME_MAX];
static bool     s_dat_ready;   // an init packet waits in /up.dat for its image
static File     s_bin;         // kept open during a session
static uint8_t  s_bin_slot;

static void slot_path(char *out, size_t cap, uint8_t slot, const char *ext)
{
  snprintf(out, cap, "/fw%u.%s", slot, ext);
}

// stat() instead of LittleFS.exists(): no error line in the log for a missing file.
static bool exists(const char *path)
{
  char full[48];
  snprintf(full, sizeof(full), MOUNT "%s", path);
  struct stat st;
  return stat(full, &st) == 0;
}

static void remove_if(const char *path)
{
  if (exists(path)) LittleFS.remove(path);
}

static void close_bin()
{
  if (s_bin) s_bin.close();
  s_bin_slot = 0;
}

static uint32_t file_crc(const char *path)
{
  File f = LittleFS.open(path, "r");
  if (!f) return 0;
  uint8_t buf[512];
  uint32_t crc = 0;
  size_t n;
  while ((n = f.read(buf, sizeof(buf))) > 0) crc = crc32_update(crc, buf, n);
  f.close();
  return crc;
}

// Names travel back in JSON: keep a safe subset of characters.
static void clean_name(char *dst, size_t cap, const char *src)
{
  size_t n = 0;
  for (; src && *src && n + 1 < cap; src++)
  {
    char const c = *src;
    if (isalnum((unsigned char) c) || c == '.' || c == '_' || c == '-' || c == '+') dst[n++] = c;
  }
  dst[n] = 0;
}

bool store::begin()
{
  if (!LittleFS.begin(true)) return false;   // formats the partition on first use
  remove_if(PATH_UP_BIN);
  remove_if(PATH_UP_DAT);
  remove_if("/upload.tmp");

  // Updater 0.2 kept one firmware in /fw.bin, /fw.dat, /fw.meta.
  if (exists("/fw.bin") && exists("/fw.dat") && exists("/fw.meta") && !exists("/fw1.bin"))
  {
    LittleFS.rename("/fw.bin", "/fw1.bin");
    LittleFS.rename("/fw.dat", "/fw1.dat");
    LittleFS.rename("/fw.meta", "/fw1.meta");
  }
  remove_if("/fw.bin");
  remove_if("/fw.dat");
  remove_if("/fw.meta");
  return true;
}

bool store::info(uint8_t slot, Info *out)
{
  memset(out, 0, sizeof(*out));
  if (slot < 1 || slot > STORE_SLOTS) return false;
  char bin[16], dat[16], meta[16];
  slot_path(bin, sizeof(bin), slot, "bin");
  slot_path(dat, sizeof(dat), slot, "dat");
  slot_path(meta, sizeof(meta), slot, "meta");
  if (!exists(bin) || !exists(dat) || !exists(meta)) return false;

  File m = LittleFS.open(meta, "r");
  String crc = m.readStringUntil('\n');
  String name = m.readStringUntil('\n');
  String type = m.readStringUntil('\n');   // missing before updater 0.4.0: app
  m.close();
  File b = LittleFS.open(bin, "r");
  File d = LittleFS.open(dat, "r");
  out->size    = b.size();
  out->dat_len = d.size();
  b.close();
  d.close();
  out->slot = slot;
  out->crc  = strtoul(crc.c_str(), nullptr, 16);
  strlcpy(out->name, name.c_str(), sizeof(out->name));
  out->bootloader = (type == "bl");
  out->present = true;
  return true;
}

int store::count()
{
  int n = 0;
  Info i;
  for (uint8_t s = 1; s <= STORE_SLOTS; s++)
    if (info(s, &i)) n++;
  return n;
}

uint32_t store::free_bytes()
{
  return LittleFS.totalBytes() - LittleFS.usedBytes();
}

void store::list()
{
  Info i;
  int n = 0;
  for (uint8_t s = 1; s <= STORE_SLOTS; s++)
  {
    if (!info(s, &i)) continue;
    n++;
    emit("{\"ev\":\"fw\",\"slot\":%u,\"size\":%lu,\"crc\":\"%08lX\",\"dat\":%lu,\"name\":\"%s\",\"type\":\"%s\"}", s,
         (unsigned long) i.size, (unsigned long) i.crc, (unsigned long) i.dat_len, i.name, i.bootloader ? "bl" : "app");
  }
  emit("{\"ev\":\"fw_end\",\"count\":%d,\"slots\":%d,\"free\":%lu}", n, STORE_SLOTS, (unsigned long) free_bytes());
}

bool store::remove(uint8_t slot)
{
  if (slot < 1 || slot > STORE_SLOTS) return false;
  if (s_bin_slot == slot) close_bin();
  char path[16];
  bool had = false;
  for (const char *ext : { "bin", "dat", "meta" })
  {
    slot_path(path, sizeof(path), slot, ext);
    if (exists(path)) { LittleFS.remove(path); had = true; }
  }
  return had;
}

void store::put(const char *kind, uint32_t size, const char *name)
{
  if (s_up) s_up.close();
  bool const bl  = strcmp(kind, "bl") == 0;
  bool const bin = bl || strcmp(kind, "bin") == 0;
  if (!bin && strcmp(kind, "dat") != 0) { emit_error("put: kind is bin, bl or dat"); return; }
  if (size == 0 || (bin && (size & 3)) || (!bin && size > LDFU_INIT_MAX) || (bl && size > LDFU_BL_MAX))
  {
    emit_error("put: bad size");
    return;
  }
  if (bin && !s_dat_ready) { emit_error("put: send the init packet (dat) first"); return; }
  if (bin && count() >= STORE_SLOTS) { emit_error("put: all slots used, delete a firmware first"); return; }
  if (bin && size + 8192u > free_bytes()) { emit_error("put: no space, delete a firmware first"); return; }

  if (!bin) s_dat_ready = false;
  s_up = LittleFS.open(bin ? PATH_UP_BIN : PATH_UP_DAT, "w");
  if (!s_up) { emit_error("put: cannot open file"); return; }
  s_up_bin  = bin;
  s_up_bl   = bl;
  s_up_size = size;
  s_up_done = 0;
  if (bin) clean_name(s_up_name, sizeof(s_up_name), name);
  emit("{\"ev\":\"put\",\"kind\":\"%s\",\"size\":%lu}", kind, (unsigned long) size);
}

void store::write(uint32_t offset, const char *b64)
{
  if (!s_up) { emit_error("w: no upload"); return; }
  if (offset != s_up_done) { emit("{\"ev\":\"error\",\"msg\":\"w: offset\",\"expect\":%lu}", (unsigned long) s_up_done); return; }

  uint8_t buf[768];
  size_t n = 0;
  if (mbedtls_base64_decode(buf, sizeof(buf), &n, (const unsigned char *) b64, strlen(b64)) != 0 ||
      s_up_done + n > s_up_size)
  {
    emit_error("w: bad data");
    return;
  }
  if (s_up.write(buf, n) != n) { emit_error("w: write failed"); return; }
  s_up_done += n;
  emit("{\"ev\":\"w\",\"done\":%lu}", (unsigned long) s_up_done);
}

// Slot for a new image: the one that holds the same image, else the first free one.
static uint8_t slot_for(uint32_t crc, uint32_t size)
{
  store::Info i;
  for (uint8_t s = 1; s <= STORE_SLOTS; s++)
    if (store::info(s, &i) && i.crc == crc && i.size == size) return s;
  for (uint8_t s = 1; s <= STORE_SLOTS; s++)
    if (!store::info(s, &i)) return s;
  return 0;
}

void store::end(uint32_t crc)
{
  if (!s_up) { emit_error("end: no upload"); return; }
  s_up.close();
  const char *up = s_up_bin ? PATH_UP_BIN : PATH_UP_DAT;
  if (s_up_done != s_up_size) { remove_if(up); emit_error("end: incomplete"); return; }
  if (file_crc(up) != crc) { remove_if(up); emit_error("end: CRC32 mismatch"); return; }

  if (!s_up_bin)
  {
    s_dat_ready = true;
    emit("{\"ev\":\"end\",\"kind\":\"dat\",\"crc\":\"%08lX\"}", (unsigned long) crc);
    return;
  }

  uint8_t const slot = slot_for(crc, s_up_size);
  if (!slot) { remove_if(up); emit_error("end: all slots used, delete a firmware first"); return; }
  remove(slot);
  char path[16];
  slot_path(path, sizeof(path), slot, "bin");
  LittleFS.rename(PATH_UP_BIN, path);
  slot_path(path, sizeof(path), slot, "dat");
  LittleFS.rename(PATH_UP_DAT, path);
  slot_path(path, sizeof(path), slot, "meta");
  File m = LittleFS.open(path, "w");
  m.printf("%08lX\n%s\n%s\n", (unsigned long) crc, s_up_name, s_up_bl ? "bl" : "app");
  m.close();
  s_dat_ready = false;
  emit("{\"ev\":\"end\",\"kind\":\"bin\",\"crc\":\"%08lX\",\"slot\":%u,\"type\":\"%s\"}", (unsigned long) crc, slot,
       s_up_bl ? "bl" : "app");
}

size_t store::read_bin(uint8_t slot, uint32_t offset, uint8_t *buf, size_t len)
{
  if (s_bin_slot != slot)
  {
    close_bin();
    char path[16];
    slot_path(path, sizeof(path), slot, "bin");
    s_bin = LittleFS.open(path, "r");
    if (s_bin) s_bin_slot = slot;
  }
  if (!s_bin || !s_bin.seek(offset)) return 0;
  return s_bin.read(buf, len);
}

size_t store::read_dat(uint8_t slot, uint8_t *buf, size_t cap)
{
  char path[16];
  slot_path(path, sizeof(path), slot, "dat");
  File d = LittleFS.open(path, "r");
  if (!d) return 0;
  size_t const n = d.read(buf, cap);
  d.close();
  return n;
}
