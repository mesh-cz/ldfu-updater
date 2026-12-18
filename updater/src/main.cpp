// LDFU updater for the Heltec V4, Heltec V3 and XIAO ESP32-S3 + Wio-SX1262
// (board.h).
//
// USB serial (115200) or Bluetooth LE (ble.h), one command per line; every
// answer and event is one JSON object per line ("ev" names it), sent to
// both links. Commands:
//   info                          updater state, board, settings, stored firmware
//   freq <hz>                     configured frequency (also scanned: 869.525 MHz)
//   extra <hz,hz,...> | none      more frequencies to scan
//   power <dbm>                   SX1262 output, -9..22 (Heltec V4: 22 = ~28-30 dBm after the front end)
//   lna on|off                    KCT8103L receive LNA (Heltec V4.3 only)
//   list | clear                  repeaters heard
//   fw                            stored firmwares (slots 1-8)
//   put bin|bl|dat <size> [name]  start an upload (init packet first, then the image:
//                                 bin = application, bl = LDFU bootloader)
//   w <offset> <base64>           upload data, at most 512 bytes per line
//   end <crc32 hex>               finish the upload, checked against the CRC32
//   rm <slot>                     delete a stored firmware
//   flash <id hex> <slot> [token hex]  update a repeater heard in a beacon
//   abort                         stop a running update
//   ble [forget]                  Bluetooth state; forget deletes all paired devices
//   ble pin <6 digits>            fixed pairing PIN (boards without a display; default 123456)
#include <Arduino.h>
#include <Preferences.h>

#include "ble.h"
#include "config.h"
#include "display.h"
#include "radio.h"
#include "scan.h"
#include "session.h"
#include "store.h"
#include "util.h"

#ifndef LDFU_UPDATER_VERSION
#define LDFU_UPDATER_VERSION "dev"
#endif

#define CMD_LINE_MAX  1100
#define EXTRA_MAX 4

static Preferences s_prefs;
static uint32_t    s_freq = LDFU_DEFAULT_FREQ_HZ;
static uint32_t    s_extra[EXTRA_MAX];
static size_t      s_extra_n;
static int8_t      s_power = LDFU_DEFAULT_POWER;
static bool        s_lna;
static bool        s_radio_ok;
static uint32_t    s_ble_pin = LDFU_BLE_PIN_DEFAULT;   // boards without a display

// One line buffer per link, so the two never mix.
struct LineIn
{
  char   buf[CMD_LINE_MAX];
  size_t len;
};
static LineIn s_usb, s_bt;
static char  *s_line;   // the line read last

static bool freq_valid(uint32_t hz)
{
  return (hz >= 430000000u && hz <= 440000000u) ||
         (hz >= 863000000u && hz <= 870000000u) ||
         (hz >= 902000000u && hz <= 928000000u);
}

static void extra_text(char *out, size_t cap)
{
  out[0] = 0;
  for (size_t i = 0; i < s_extra_n; i++)
  {
    size_t const n = strlen(out);
    snprintf(out + n, cap - n, i ? ",%lu" : "%lu", (unsigned long) s_extra[i]);
  }
}

static void parse_extra(const char *text)
{
  s_extra_n = 0;
  while (text && *text && s_extra_n < EXTRA_MAX)
  {
    uint32_t const hz = strtoul(text, (char **) &text, 10);
    if (freq_valid(hz)) s_extra[s_extra_n++] = hz;
    while (*text == ',' || *text == ' ') text++;
    if (*text && !isdigit((unsigned char) *text)) break;
  }
}

static void load_settings()
{
  s_prefs.begin("ldfu", false);
  uint32_t const f = s_prefs.getULong("freq", LDFU_DEFAULT_FREQ_HZ);
  if (freq_valid(f)) s_freq = f;
  if (s_prefs.isKey("extra")) parse_extra(s_prefs.getString("extra", "").c_str());
  s_power = (int8_t) s_prefs.getChar("power", LDFU_DEFAULT_POWER);
  s_lna   = s_prefs.getBool("lna", false);
  uint32_t const pin = s_prefs.getULong("blepin", LDFU_BLE_PIN_DEFAULT);
  if (pin <= 999999u) s_ble_pin = pin;
}

// "123456" (fixed PIN) or "display" (random PIN shown on the display)
static const char *pin_text(char *buf, size_t cap)
{
  if (!ble::fixed_pin()) return "display";
  snprintf(buf, cap, "%06lu", (unsigned long) ble::fixed_pin());
  return buf;
}

static void apply_plan()
{
  scan::set_plan(s_freq, s_extra, s_extra_n);
  display::set_config(s_freq, s_power);
}

static bool six_digits(const char *t)
{
  if (!t || strlen(t) != 6) return false;
  for (const char *c = t; *c; c++)
    if (!isdigit((unsigned char) *c)) return false;
  return true;
}

static void cmd_ble(const char *arg, const char *value)
{
  if (arg && !strcmp(arg, "forget")) ble::forget();
  else if (arg && !strcmp(arg, "pin"))
  {
    if (!ble::fixed_pin()) { emit_error("ble pin: this updater shows a random PIN on its display"); return; }
    if (!six_digits(value)) { emit_error("ble pin: 6 digits"); return; }
    s_ble_pin = strtoul(value, nullptr, 10);
    s_prefs.putULong("blepin", s_ble_pin);
    ble::set_fixed_pin(s_ble_pin);
  }
  else if (arg) { emit_error("ble: use ble, ble forget or ble pin <6 digits>"); return; }
  char pin[8];
  emit("{\"ev\":\"ble\",\"name\":\"%s\",\"connected\":%s,\"bonds\":%d,\"pin\":\"%s\"}", ble::name(),
       ble::connected() ? "true" : "false", ble::bonds(), pin_text(pin, sizeof(pin)));
}

static void cmd_info()
{
  char extra[64];
  extra_text(extra, sizeof(extra));
  char pin[8];
  emit("{\"ev\":\"info\",\"ver\":\"%s\",\"board\":\"%s\",\"radio\":%s,\"fem\":\"%s\",\"freq\":%lu,\"extra\":\"%s\","
       "\"power\":%d,\"lna\":%s,\"ble\":\"%s\",\"bonds\":%d,\"pin\":\"%s\","
       "\"fw\":{\"count\":%d,\"slots\":%d,\"free\":%lu}}",
       LDFU_UPDATER_VERSION, LDFU_BOARD_ID, s_radio_ok ? "true" : "false", radio::fem_name(), (unsigned long) s_freq,
       extra, s_power, s_lna ? "true" : "false", ble::name(), ble::bonds(), pin_text(pin, sizeof(pin)),
       store::count(), STORE_SLOTS, (unsigned long) store::free_bytes());
}

static uint8_t parse_slot(const char *text)
{
  unsigned long const n = text ? strtoul(text, nullptr, 10) : 0;
  return n <= STORE_SLOTS ? (uint8_t) n : 0;
}

static bool parse_token(const char *hex, uint8_t *out)
{
  memset(out, 0, LDFU_TOKEN_LEN);
  if (!hex || !*hex) return true;
  if (strlen(hex) != 2 * LDFU_TOKEN_LEN) return false;
  for (size_t i = 0; i < LDFU_TOKEN_LEN; i++)
  {
    char byte[3] = { hex[2 * i], hex[2 * i + 1], 0 };
    char *end;
    out[i] = (uint8_t) strtoul(byte, &end, 16);
    if (*end) return false;
  }
  return true;
}

// Lines that arrive during an update: only "abort" is accepted.
static bool read_line();
static bool session_cancelled()
{
  if (!read_line()) return false;
  bool const abort = strcmp(s_line, "abort") == 0;
  if (!abort) emit_error("busy: an update is running (only abort is accepted)");
  return abort;
}

static void cmd_flash(const char *id_hex, const char *slot_text, const char *token_hex)
{
  if (!id_hex) { emit_error("flash: repeater id missing"); return; }
  store::Info fw;
  uint8_t const slot = parse_slot(slot_text);
  if (!store::info(slot, &fw)) { emit_error("flash: no firmware in this slot (see fw)"); return; }
  const scan::Repeater *r = scan::find(strtoul(id_hex, nullptr, 16));
  if (!r) { emit_error("flash: repeater not heard (no beacon)"); return; }

  session::Params p = {};
  p.id   = r->id;
  p.freq = r->freq;
  p.slot = slot;
  if (!parse_token(token_hex, p.token)) { emit_error("flash: token is 16 hex digits"); return; }
  static const uint8_t zero[LDFU_TOKEN_LEN] = {};
  if ((r->flags & 0x01) && memcmp(p.token, zero, LDFU_TOKEN_LEN) == 0) { emit_error("flash: the repeater requires a token"); return; }
  if (fw.bootloader && !(r->flags & 0x08))
  {
    emit_error("flash: this bootloader cannot update itself (needs LDFU 1.0.0rc.6 or newer, update it over USB)");
    return;
  }

  p.resume = (r->flags & 0x04) && r->susp_crc == fw.crc && r->susp_size == fw.size;

  session::run(p, session_cancelled);
  scan::resume();
}

static void handle(char *line)
{
  char *save = nullptr;
  char *cmd = strtok_r(line, " ", &save);
  if (!cmd) return;
  char *a1 = strtok_r(nullptr, " ", &save);
  char *a2 = strtok_r(nullptr, " ", &save);

  if (!strcmp(cmd, "info")) cmd_info();
  else if (!strcmp(cmd, "freq"))
  {
    uint32_t const hz = a1 ? strtoul(a1, nullptr, 10) : 0;
    if (!freq_valid(hz)) { emit_error("freq: allowed 430-440, 863-870, 902-928 MHz (in Hz)"); return; }
    s_freq = hz;
    s_prefs.putULong("freq", hz);
    apply_plan();
    cmd_info();
  }
  else if (!strcmp(cmd, "extra"))
  {
    parse_extra(a1 && strcmp(a1, "none") ? a1 : "");
    char extra[64];
    extra_text(extra, sizeof(extra));
    s_prefs.putString("extra", extra);
    apply_plan();
    cmd_info();
  }
  else if (!strcmp(cmd, "power"))
  {
    long const dbm = a1 ? strtol(a1, nullptr, 10) : 99;
    if (dbm < -9 || dbm > 22) { emit_error("power: -9..22"); return; }
    s_power = (int8_t) dbm;
    s_prefs.putChar("power", s_power);
    radio::set_power(s_power);
    display::set_config(s_freq, s_power);
    cmd_info();
  }
  else if (!strcmp(cmd, "lna"))
  {
    s_lna = a1 && !strcmp(a1, "on");
    s_prefs.putBool("lna", s_lna);
    radio::set_lna(s_lna);
    cmd_info();
  }
  else if (!strcmp(cmd, "list")) scan::list();
  else if (!strcmp(cmd, "clear")) { scan::clear(); scan::list(); }
  else if (!strcmp(cmd, "put")) store::put(a1 ? a1 : "", a2 ? strtoul(a2, nullptr, 10) : 0, save);
  else if (!strcmp(cmd, "w")) store::write(a1 ? strtoul(a1, nullptr, 10) : 0, a2 ? a2 : "");
  else if (!strcmp(cmd, "end")) { store::end(a1 ? strtoul(a1, nullptr, 16) : 0); display::fw_changed(); }
  else if (!strcmp(cmd, "fw")) store::list();
  else if (!strcmp(cmd, "rm"))
  {
    if (!store::remove(parse_slot(a1))) emit_error("rm: no firmware in this slot");
    display::fw_changed();
    store::list();
  }
  else if (!strcmp(cmd, "ble")) cmd_ble(a1, a2);
  else if (!strcmp(cmd, "flash"))
  {
    if (!s_radio_ok) { emit_error("flash: radio not initialised"); return; }
    cmd_flash(a1, a2, strtok_r(nullptr, " ", &save));
  }
  else if (!strcmp(cmd, "abort")) emit_error("abort: no update running");
  else emit_error("unknown command");
}

// Adds one character; true when it completed a non-empty line.
static bool feed(LineIn &in, int c)
{
  if (c == '\r') return false;
  if (c == '\n')
  {
    in.buf[in.len] = 0;
    bool const have = in.len > 0;
    in.len = 0;
    return have;
  }
  if (in.len + 1 < CMD_LINE_MAX) in.buf[in.len++] = (char) c;
  return false;
}

// Collects one line from USB or Bluetooth; true when s_line holds a line.
static bool read_line()
{
  while (Serial.available())
    if (feed(s_usb, Serial.read())) { s_line = s_usb.buf; display::usb_activity(); return true; }
  if (!ble::connected()) s_bt.len = 0;   // drop half a line of a lost link
  int c;
  while ((c = ble::read()) >= 0)
    if (feed(s_bt, c)) { s_line = s_bt.buf; return true; }
  return false;
}

void setup()
{
  Serial.setRxBufferSize(4096);
  Serial.begin(115200);
  delay(200);

  load_settings();
  if (!store::begin()) emit_error("LittleFS mount failed");
  bool const oled = display::begin();
  display::set_config(s_freq, s_power);
  ble::begin(LDFU_HAS_DISPLAY ? 0 : s_ble_pin);
  s_radio_ok = radio::init(s_freq, s_power, s_lna);
  if (!s_radio_ok) emit_error("SX1262 init failed");
  scan::begin();
  if (s_radio_ok) apply_plan();

  emit("{\"ev\":\"hello\",\"ver\":\"%s\",\"board\":\"%s\"}", LDFU_UPDATER_VERSION, LDFU_BOARD_ID);
  if (!oled && LDFU_HAS_DISPLAY) emit_error("no display found");
  cmd_info();
}

void loop()
{
  if (read_line()) handle(s_line);
  if (s_radio_ok) scan::task();
  ble::task();
  display::task();
  delay(1);
}
