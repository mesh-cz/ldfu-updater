// LDFU updater for the Heltec V4, Heltec V3 and XIAO ESP32-S3 + Wio-SX1262
// (board.h).
//
// USB serial (115200), Bluetooth LE (ble.h) or the updater's own web page over
// Wi-Fi (wifi_ap.h), one command per line; every answer and event is one JSON
// object per line ("ev" names it), sent to all links. Commands:
//   info                          updater state, board, settings, stored firmware
//   freq <hz>                     configured frequency (also scanned: 869.525 MHz)
//   extra <hz,hz,...> | none      more frequencies to scan
//   power <dbm>                   SX1262 output, -9..22 (Heltec V4: 22 = ~28-30 dBm after the front end)
//   lna on|off                    KCT8103L receive LNA (Heltec V4.3 only)
//   list | clear                  repeaters heard
//   fw                            stored firmwares (slots 1-8)
//   put bin|bl|dat <size> [name]  start an upload (init packet first, then the image:
//                                 bin = application, bl = LDFU bootloader)
//   put ota <size> [name]         update the updater itself: its -app.bin (ota.h), then w / end;
//                                 it restarts from the new firmware
//   w <offset> <base64>           upload data, at most 512 bytes per line
//   end <crc32 hex>               finish the upload, checked against the CRC32
//   rm <slot>                     delete a stored firmware
//   flash <id hex> <slot> [token hex]  update a repeater heard in a beacon
//   abort                         stop a running update
//   ble [forget]                  Bluetooth state; forget deletes all paired devices
//   ble pin <6 digits>            fixed pairing PIN (boards without a display; default 123456)
//   wifi                          Wi-Fi state (network, password, address, devices, minutes left)
//   wifi on|off                   turn the access point on (15 minutes without a device) or off
//   wifi mode auto|on|off         after the start: on for 15 minutes (auto), always on, off
//   wifi pass <8-63 chars>|new|default  own password (no spaces, no " or \), a new random one,
//                                 or the default (boards without a display: 1234567890)
//   wifi scan                     networks around ("wifi_net" events, then "wifi_scan")
//   wifi net                      saved networks and the one joined ("wifi_sta")
//   wifi net add <name> [pass]    save a network to join (hotspot, home Wi-Fi; up to 3;
//                                 a space as %20, % as %25); no password: an open one
//   wifi net rm <1-3>             forget a saved network
//   off                           power off (deep sleep); the RST button starts it again
//   time <unix seconds>           the current time (the pages send it), for the history
//   history [clear]               the last updates ("hist" events, newest first, then "hist_end")
//   lang [en|cs|sk|de|pl]         language of the display and of the page (lang.h); kept
//   token                         repeater tokens kept in the updater: ids only ("token", "token_end")
//   token set <id|any> <16 hex>   keep a token for a repeater, or for any repeater (24 h; tokens.h)
//   token rm <id|any> | clear     forget one, or all
//   site [ldfu|cz]                where the page gets firmware: www.ldfu.eu or tools.meshcore.cz (lang.h); kept
// Button: with a display it runs the menu (display.h: short = next, held 1 s =
// choose); without one, held 2 s it turns Wi-Fi on or off.
#include <Arduino.h>
#include <Preferences.h>

#include "app.h"
#include "history.h"
#include "ota.h"
#include "ble.h"
#include "config.h"
#include "display.h"
#include "lang.h"
#include "power.h"
#include "radio.h"
#include "scan.h"
#include "session.h"
#include "store.h"
#include "tokens.h"
#include "util.h"
#include "wifi_ap.h"

#ifndef LDFU_UPDATER_VERSION
#define LDFU_UPDATER_VERSION "dev"
#endif

#define CMD_LINE_MAX  1100
#define EXTRA_MAX 4
#define BTN_LONG_MS   2000   // held this long without a display: Wi-Fi on / off
#define BTN_MENU_MS   1000   // held this long with a display: choose in the menu
#define BTN_DEBOUNCE_MS 30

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
static LineIn s_usb, s_bt, s_wifi;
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

static void cmd_info();

int8_t app_power()
{
  return s_power;
}

void app_set_lang(lang::Id id)
{
  lang::set(id);
  display::lang_changed();
  cmd_info();
}

void app_set_power(int8_t dbm)
{
  s_power = dbm;
  s_prefs.putChar("power", s_power);
  radio::set_power(s_power);
  display::set_config(s_freq, s_power);
  cmd_info();
}

// %XX in place (a network name or password with spaces: %20)
static void percent_decode(char *s)
{
  char *o = s;
  for (; *s; s++)
  {
    if (*s == '%' && isxdigit((unsigned char) s[1]) && isxdigit((unsigned char) s[2]))
    {
      char const h[3] = { s[1], s[2], 0 };
      *o++ = (char) strtoul(h, nullptr, 16);
      s += 2;
    }
    else *o++ = *s;
  }
  *o = 0;
}

static void cmd_wifi_net(const char *what, char *rest)
{
  char *save = nullptr;
  char *a = rest ? strtok_r(rest, " ", &save) : nullptr;
  char *b = a ? strtok_r(nullptr, " ", &save) : nullptr;
  if (!what) {}
  else if (!strcmp(what, "add"))
  {
    if (a) percent_decode(a);
    if (b) percent_decode(b);
    switch (wifi::net_add(a, b))
    {
      case wifi::NET_OK: break;
      case wifi::NET_BAD_SSID: emit_error("wifi net add: name 1-32 bytes (a space as %20, % as %25)"); return;
      case wifi::NET_BAD_PASS: emit_error("wifi net add: password none (open), 8-63 characters or 64 hex digits"); return;
      case wifi::NET_FULL: emit_error("wifi net add: 3 networks saved, remove one first"); return;
    }
  }
  else if (!strcmp(what, "rm"))
  {
    unsigned long const n = a ? strtoul(a, nullptr, 10) : 0;
    if (!n || !wifi::net_remove((int) n - 1)) { emit_error("wifi net rm: number of a saved network (1-3)"); return; }
  }
  else { emit_error("wifi net: use wifi net, wifi net add <name> [password] or wifi net rm <1-3>"); return; }
  wifi::emit_sta();
}

static void cmd_wifi(const char *arg, char *value, char *rest)
{
  wifi::Mode m;
  if (!arg) {}
  else if (!strcmp(arg, "net")) { cmd_wifi_net(value, rest); return; }
  else if (!strcmp(arg, "scan"))
  {
    if (!wifi::scan_start()) emit_error("wifi scan: turn Wi-Fi on first");
    return;
  }
  else if (!strcmp(arg, "on") || !strcmp(arg, "off"))
  {
    bool const on = !strcmp(arg, "on");
    wifi::set_active(on);
    display::wifi_changed(on);
  }
  else if (!strcmp(arg, "mode"))
  {
    if (!wifi::parse_mode(value, &m)) { emit_error("wifi mode: auto, on or off"); return; }
    bool const was = wifi::active();
    wifi::set_mode(m);
    display::wifi_changed(!was && wifi::active());
  }
  else if (!strcmp(arg, "pass"))
  {
    if (value && !strcmp(value, "new")) wifi::new_password();
    else if (value && !strcmp(value, "default")) wifi::default_password();
    else if (!wifi::set_password(value)) { emit_error("wifi pass: 8-63 characters without spaces, quotes or backslashes"); return; }
  }
  else { emit_error("wifi: use wifi, wifi on|off, wifi mode auto|on|off, wifi pass <password>|new|default, wifi scan or wifi net"); return; }
  wifi::emit_state();
}

static void cmd_info()
{
  char extra[64];
  extra_text(extra, sizeof(extra));
  char pin[8];
  emit("{\"ev\":\"info\",\"ver\":\"%s\",\"board\":\"%s\",\"radio\":%s,\"fem\":\"%s\",\"freq\":%lu,\"extra\":\"%s\","
       "\"power\":%d,\"lna\":%s,\"ble\":\"%s\",\"bonds\":%d,\"pin\":\"%s\","
       "\"wifi\":{\"on\":%s,\"mode\":\"%s\"},\"battery\":{\"mv\":%u,\"pct\":%d},"
       "\"fw\":{\"count\":%d,\"slots\":%d,\"free\":%lu},\"ota\":true,\"hist\":true,\"time\":%lu,"
       "\"lang\":\"%s\",\"lang_set\":%s,\"langs\":\"%s\",\"site\":\"%s\",\"tokens\":true}",
       LDFU_UPDATER_VERSION, LDFU_BOARD_ID, s_radio_ok ? "true" : "false", radio::fem_name(), (unsigned long) s_freq,
       extra, s_power, s_lna ? "true" : "false", ble::name(), ble::bonds(), pin_text(pin, sizeof(pin)),
       wifi::active() ? "true" : "false", wifi::mode_name(wifi::mode()),
       (unsigned) power::battery_mv(), power::battery_pct(),
       store::count(), STORE_SLOTS, (unsigned long) store::free_bytes(), (unsigned long) history::now(),
       lang::code(lang::get()), lang::chosen() ? "true" : "false", lang::codes(), site::code(site::get()));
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
  // no token given: the one kept in the updater, only for a repeater that asks for one
  if ((r->flags & 0x01) && memcmp(p.token, zero, LDFU_TOKEN_LEN) == 0) tokens::get(r->id, p.token);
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

// "any" or a repeater id (8 hex digits) -> id, 0 for any; false: neither
static bool parse_rep(const char *text, uint32_t *id)
{
  if (!text) return false;
  if (!strcmp(text, "any")) { *id = 0; return true; }
  char *end;
  unsigned long const v = strtoul(text, &end, 16);
  if (*end || !v || strlen(text) > 8) return false;
  *id = (uint32_t) v;
  return true;
}

static void cmd_token(const char *what, const char *a, const char *b)
{
  uint32_t id;
  uint8_t tok[LDFU_TOKEN_LEN];
  static const uint8_t zero[LDFU_TOKEN_LEN] = {};
  if (!what) {}
  else if (!strcmp(what, "set"))
  {
    if (!parse_rep(a, &id)) { emit_error("token set: repeater id (8 hex digits) or any"); return; }
    if (!b || !parse_token(b, tok) || !memcmp(tok, zero, LDFU_TOKEN_LEN)) { emit_error("token set: token is 16 hex digits"); return; }
    if (!tokens::set(id, tok)) { emit_error("token set: 16 tokens kept, remove one first"); return; }
  }
  else if (!strcmp(what, "rm"))
  {
    if (!parse_rep(a, &id) || !tokens::remove(id)) { emit_error("token rm: no token kept for it"); return; }
  }
  else if (!strcmp(what, "clear")) tokens::clear();
  else { emit_error("token: use token, token set <id|any> <token>, token rm <id|any> or token clear"); return; }
  tokens::list();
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
    app_set_power((int8_t) dbm);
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
  else if (!strcmp(cmd, "put"))
  {
    ota::cancel();
    uint32_t const size = a2 ? strtoul(a2, nullptr, 10) : 0;
    if (a1 && !strcmp(a1, "ota")) ota::put(size, save);
    else store::put(a1 ? a1 : "", size, save);
  }
  else if (!strcmp(cmd, "w"))
  {
    if (ota::active()) ota::write(a1 ? strtoul(a1, nullptr, 10) : 0, a2 ? a2 : "");
    else store::write(a1 ? strtoul(a1, nullptr, 10) : 0, a2 ? a2 : "");
  }
  else if (!strcmp(cmd, "end"))
  {
    if (ota::active()) ota::end(a1 ? strtoul(a1, nullptr, 16) : 0);
    else { store::end(a1 ? strtoul(a1, nullptr, 16) : 0); display::fw_changed(); }
  }
  else if (!strcmp(cmd, "fw")) store::list();
  else if (!strcmp(cmd, "rm"))
  {
    if (!store::remove(parse_slot(a1))) emit_error("rm: no firmware in this slot");
    display::fw_changed();
    store::list();
  }
  else if (!strcmp(cmd, "ble")) cmd_ble(a1, a2);
  else if (!strcmp(cmd, "wifi")) cmd_wifi(a1, a2, save);
  else if (!strcmp(cmd, "off")) power::off("command");
  else if (!strcmp(cmd, "time"))
  {
    history::set_time(a1 ? strtoul(a1, nullptr, 10) : 0);
    emit("{\"ev\":\"time\",\"time\":%lu}", (unsigned long) history::now());
  }
  else if (!strcmp(cmd, "history"))
  {
    if (a1 && !strcmp(a1, "clear")) history::clear();
    else history::list();
  }
  else if (!strcmp(cmd, "flash"))
  {
    if (!s_radio_ok) { emit_error("flash: radio not initialised"); return; }
    cmd_flash(a1, a2, strtok_r(nullptr, " ", &save));
  }
  else if (!strcmp(cmd, "lang"))
  {
    lang::Id id;
    if (!a1) cmd_info();
    else if (!lang::parse(a1, &id)) emit_error("lang: use lang en|cs|sk|de|pl");
    else app_set_lang(id);
  }
  else if (!strcmp(cmd, "token")) cmd_token(a1, a2, strtok_r(nullptr, " ", &save));
  else if (!strcmp(cmd, "site"))
  {
    site::Id id;
    if (!a1) cmd_info();
    else if (!site::parse(a1, &id)) emit_error("site: use site ldfu|cz");
    else { site::set(id); cmd_info(); }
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

// Collects one line from USB, Bluetooth or Wi-Fi; true when s_line holds a line.
static bool read_line()
{
  while (Serial.available())
    if (feed(s_usb, Serial.read())) { s_line = s_usb.buf; display::usb_activity(); return true; }
  if (!ble::connected()) s_bt.len = 0;   // drop half a line of a lost link
  int c;
  while ((c = ble::read()) >= 0)
    if (feed(s_bt, c)) { s_line = s_bt.buf; return true; }
  if (!wifi::clients()) s_wifi.len = 0;
  while ((c = wifi::read()) >= 0)
    if (feed(s_wifi, c)) { s_line = s_wifi.buf; return true; }
  return false;
}

// The button: the menu on the display (short press, held BTN_MENU_MS); with
// no display, held BTN_LONG_MS turns Wi-Fi on or off.
static void button_task()
{
#if PIN_USER_BTN >= 0
  static bool     down, long_done;
  static uint32_t t0;
  bool const now = digitalRead(PIN_USER_BTN) == LOW;
  bool const menu = display::present();
  if (now && !down) { t0 = millis(); long_done = false; }
  if (now && !long_done && millis() - t0 >= (menu ? BTN_MENU_MS : BTN_LONG_MS))
  {
    long_done = true;
    if (menu) display::button(true);
    else
    {
      wifi::set_active(!wifi::active());
      wifi::emit_state();
    }
  }
  if (!now && down && !long_done && millis() - t0 >= BTN_DEBOUNCE_MS) display::button(false);
  down = now;
#endif
}

void setup()
{
  Serial.setRxBufferSize(4096);
  Serial.begin(115200);
  delay(200);

#if PIN_USER_BTN >= 0
  pinMode(PIN_USER_BTN, INPUT_PULLUP);
#endif
  power::begin();   // releases the pins held through a power off, battery
  load_settings();
  if (!store::begin()) emit_error("LittleFS mount failed");
  lang::begin();    // after the store: an updater in use keeps Czech
  tokens::begin();
  bool const oled = display::begin();
  display::set_config(s_freq, s_power);
  ble::begin(LDFU_HAS_DISPLAY ? 0 : s_ble_pin);
  wifi::begin(ble::name());   // after Bluetooth: its random numbers are truly random then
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
  wifi::task();
  power::task();
  button_task();
  display::task();
  delay(1);
}
