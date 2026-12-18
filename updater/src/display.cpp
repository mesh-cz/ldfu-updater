#include "display.h"
#include "ble.h"
#include "config.h"
#include "logo.h"
#include "scan.h"
#include "store.h"

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_SSD1306.h>

#ifndef LDFU_UPDATER_VERSION
#define LDFU_UPDATER_VERSION "dev"
#endif

#define SLEEP_MS       120000u   // display off after this long without activity
#define DONE_SHOW_MS   60000u    // result of an update stays on screen
#define REDRAW_MS      1000u     // idle screen (ages of the repeaters)
#define PROGRESS_MS    300u      // progress screen, at most this often
#define PAIR_FAIL_MS   8000u     // "pairing failed" stays on screen
#define SPLASH_MS      2000u     // logo after the start
#define USB_ACTIVE_MS  60000u    // the USB icon stays this long after the last USB command
#define LIST_ROWS      5         // repeaters on the idle screen

namespace
{
  Adafruit_SSD1306 s_oled(128, 64, &Wire, PIN_OLED_RST);
  bool     s_ok;
  bool     s_on;
  uint32_t s_active_ms;
  uint32_t s_drawn_ms;
  bool     s_dirty = true;
  bool     s_btn_down;
  uint32_t s_splash_until;
  uint32_t s_usb_ms;
  bool     s_usb_seen;

  uint32_t s_freq;
  int8_t   s_power;
  int      s_fw_count;

  // Update session shown instead of the idle screen.
  enum Mode : uint8_t { IDLE, SESSION, RESULT };
  Mode     s_mode;
  uint32_t s_id;
  uint16_t s_board;
  char     s_fw_name[22];
  char     s_stage[24];
  uint32_t s_base, s_total;
  int      s_rssi, s_rrssi;
  uint32_t s_t0;                 // session start
  uint32_t s_data_ms;            // first data progress (0: none yet)
  uint32_t s_data_base;          // chunks already there at that moment (resume)
  bool     s_res_ok;
  char     s_res_msg[64];
  uint32_t s_res_ms;
  uint32_t s_res_secs;           // duration of the session
  uint32_t s_res_bps;            // average data rate, bytes/s
  uint32_t s_pin_shown = UINT32_MAX;
  bool     s_failed_shown;

  // 8x8 icons, rows MSB first
  const uint8_t ICON_BT[8]     = { 0x10, 0x18, 0x54, 0x38, 0x38, 0x54, 0x18, 0x10 };
  const uint8_t ICON_USB[8]    = { 0x10, 0x38, 0x12, 0x56, 0x52, 0x34, 0x18, 0x10 };
  const uint8_t ICON_KEY[8]    = { 0x00, 0x60, 0x90, 0x9F, 0x95, 0x60, 0x00, 0x00 };
  const uint8_t ICON_RESUME[8] = { 0x3A, 0x46, 0x8E, 0x80, 0x81, 0x81, 0x42, 0x3C };
  const uint8_t ICON_NOAPP[8]  = { 0x3D, 0x42, 0x85, 0x89, 0x91, 0xA1, 0x42, 0xBC };
  const uint8_t ICON_WARN[8]   = { 0x10, 0x38, 0x28, 0x6C, 0x6C, 0xFE, 0xEE, 0xFE };

  // LDFU board number (beacon) -> short name, at most 9 characters (as the LDFU page names them)
  const char *board_name(uint16_t b, char *buf, size_t cap)
  {
    static const char *const names[] = { nullptr, "T114", "RAK4631", "XIAO", "XIAO Sns", "ProMicro",
                                         "YomaMesh", "AlbaMesh", "SenseCAP" };
    if (b < sizeof(names) / sizeof(names[0]) && names[b]) return names[b];
    snprintf(buf, cap, "deska %u", (unsigned) b);
    return buf;
  }

  void power(bool on)
  {
    if (on == s_on) return;
    s_oled.ssd1306_command(on ? SSD1306_DISPLAYON : SSD1306_DISPLAYOFF);
    s_on = on;
  }

  void freq_text(char *out, size_t cap, uint32_t hz)
  {
    snprintf(out, cap, "%lu.%03lu", (unsigned long)(hz / 1000000u), (unsigned long)((hz / 1000u) % 1000u));
  }

  void icon(int16_t x, int16_t y, const uint8_t *bmp)
  {
    s_oled.drawBitmap(x, y, bmp, 8, 8, SSD1306_WHITE);
  }

  void text_at(int16_t x, int16_t y, const char *t)
  {
    s_oled.setCursor(x, y);
    s_oled.print(t);
  }

  void text_right(int16_t right, int16_t y, const char *t)
  {
    text_at(right - (int16_t) strlen(t) * 6 + 1, y, t);
  }

  // Signal level as 4 bars (11 px wide, 8 px high); -95 dBm and worse is weak
  void bars(int16_t x, int16_t y, int rssi)
  {
    int const n = rssi >= -70 ? 4 : rssi >= -85 ? 3 : rssi >= -95 ? 2 : rssi >= -105 ? 1 : 0;
    for (int i = 0; i < 4; i++)
    {
      int16_t const h = 2 + 2 * i;
      if (i < n) s_oled.fillRect(x + 3 * i, y + 8 - h, 2, h, SSD1306_WHITE);
      else s_oled.drawPixel(x + 3 * i, y + 7, SSD1306_WHITE);
    }
  }

  // Text that may be longer than one line: `rows` lines of at most 21 characters, broken at spaces
  void wrapped(int16_t y, const char *text, int rows)
  {
    char line[22];
    const char *p = text;
    for (int r = 0; r < rows && *p; r++)
    {
      while (*p == ' ') p++;
      size_t n = strlen(p);
      if (n > 21)
      {
        n = 21;
        while (n > 0 && p[n] != ' ') n--;    // the last space that fits
        if (n == 0) n = 21;                  // one long word: cut it
      }
      memcpy(line, p, n);
      line[n] = 0;
      text_at(0, y + r * 8, line);
      p += n;
    }
  }

  // Session messages (session.cpp, English) in short Czech for the screen; others as they are
  const char *result_text(const char *m)
  {
    static const char *const map[][2] = {
      { "image accepted, the application starts", "Firmware prijat, repeater startuje." },
      { "no answer to FINISH and no more beacons: probably updated", "Bez potvrzeni, ale repeater uz nevysila: nejspis hotovo." },
      { "no answer to FINISH, the repeater still beacons", "Repeater neprijal obraz (stale vysila beacon)." },
      { "cancelled", "Zruseno." },
      { "no answer to START", "Repeater neodpovida (START)." },
      { "no answer after the erase", "Repeater neodpovida po mazani." },
      { "repeater lost (no acknowledgement for 60 s)", "Spojeni ztraceno (60 s bez potvrzeni)." },
      { "BAD_TOKEN", "Spatny token." },
      { "BAD_CRC", "Chyba CRC obrazu." },
      { "INVALID_IMAGE", "Neplatny obraz pro tuto desku." },
      { "TOO_LARGE", "Firmware je moc velky." },
      { "no firmware stored", "Firmware neni v updateru." },
    };
    for (auto &e : map) if (!strcmp(m, e[0])) return e[1];
    return m;
  }

  void big_mark(int16_t x, int16_t y, bool ok)
  {
    s_oled.drawCircle(x + 12, y + 12, 12, SSD1306_WHITE);
    for (int d = -1; d <= 1; d++)
    {
      if (ok)
      {
        s_oled.drawLine(x + 5, y + 12 + d, x + 10, y + 17 + d, SSD1306_WHITE);
        s_oled.drawLine(x + 10, y + 17 + d, x + 19, y + 7 + d, SSD1306_WHITE);
      }
      else
      {
        s_oled.drawLine(x + 7 + d, y + 7, x + 17 + d, y + 17, SSD1306_WHITE);
        s_oled.drawLine(x + 17 + d, y + 7, x + 7 + d, y + 17, SSD1306_WHITE);
      }
    }
  }

  bool pair_failed_recent()
  {
    uint32_t const at = ble::pairing_failed_ms();
    return at && millis() - at < PAIR_FAIL_MS;
  }

  // ---- screens ----

  void draw_splash()
  {
    s_oled.drawBitmap(0, 0, LDFU_LOGO, 128, 64, SSD1306_WHITE);
    char line[22];
    snprintf(line, sizeof(line), "updater v%s", LDFU_UPDATER_VERSION);
    line[14] = 0;                                   // the space right of the mast: 14 characters
    int16_t const w = (int16_t) strlen(line) * 6 - 1;
    text_at(42 + (83 - w) / 2, 52, line);
  }

  // Top line: Bluetooth (filled = connected), USB, frequency, power, stored firmwares
  void draw_status()
  {
    char line[24];
    if (ble::connected())
    {
      s_oled.fillRect(0, 0, 9, 9, SSD1306_WHITE);   // connected: inverted
      s_oled.drawBitmap(0, 0, ICON_BT, 8, 8, SSD1306_BLACK);
    }
    else icon(0, 0, ICON_BT);
    if (s_usb_seen && millis() - s_usb_ms < USB_ACTIVE_MS) icon(10, 0, ICON_USB);
    freq_text(line, sizeof(line), s_freq);
    text_at(21, 0, line);
    snprintf(line, sizeof(line), "%ddB", s_power);
    text_at(66, 0, line);
    snprintf(line, sizeof(line), "FW%d", s_fw_count);
    text_right(127, 0, line);
    s_oled.drawFastHLine(0, 9, 128, SSD1306_WHITE);
  }

  void draw_pairing(uint32_t pin)
  {
    icon(0, 0, ICON_BT);
    text_at(11, 0, "Parovani Bluetooth");
    s_oled.drawFastHLine(0, 9, 128, SSD1306_WHITE);
    text_at(0, 14, "PIN do telefonu/PC:");
    char text[8];
    snprintf(text, sizeof(text), "%06lu", (unsigned long) pin);
    s_oled.setTextSize(3);
    s_oled.setCursor(10, 32);
    s_oled.print(text);
    s_oled.setTextSize(1);
  }

  void draw_pair_failed()
  {
    icon(0, 0, ICON_BT);
    text_at(11, 0, "Parovani Bluetooth");
    s_oled.drawFastHLine(0, 9, 128, SSD1306_WHITE);
    big_mark(0, 16, false);
    s_oled.setTextSize(2);
    s_oled.setCursor(32, 21);
    s_oled.print("SELHALO");
    s_oled.setTextSize(1);
    text_at(0, 46, "Spatny PIN nebo");
    text_at(0, 55, "zruseno. Zkus znovu.");
  }

  // Repeaters heard: board, signal, dBm, age, a mark (resume / no firmware / YomaMesh / token)
  void draw_idle()
  {
    draw_status();
    const scan::Repeater *rep[LIST_ROWS];
    size_t const n = scan::recent(rep, LIST_ROWS);
    if (!n)
    {
      text_at(0, 22, "Zadny repeater.");
      text_at(0, 34, "Na repeateru zadej");
      text_at(0, 44, "start ldfu ota");
      return;
    }
    char buf[16], line[12];
    for (size_t i = 0; i < n; i++)
    {
      const scan::Repeater *r = rep[i];
      int16_t const y = 12 + 10 * (int16_t) i;
      text_at(0, y, board_name(r->board, buf, sizeof(buf)));
      bars(56, y, r->rssi);
      snprintf(line, sizeof(line), "%d", r->rssi);
      text_right(91, y, line);
      uint32_t const age = (millis() - r->seen_ms) / 1000;
      if (age < 60) snprintf(line, sizeof(line), "%lus", (unsigned long) age);
      else if (age < 600) snprintf(line, sizeof(line), "%lum", (unsigned long)(age / 60));
      else strlcpy(line, ">9m", sizeof(line));
      text_right(117, y, line);
      const uint8_t *mark = (r->flags & 4) ? ICON_RESUME : !(r->flags & 2) ? ICON_NOAPP
                          : r->board == 6 ? ICON_WARN : (r->flags & 1) ? ICON_KEY : nullptr;
      if (mark) icon(120, y, mark);
    }
  }

  void draw_header()
  {
    char buf[16], line[24];
    snprintf(line, sizeof(line), "%s %08lX", board_name(s_board, buf, sizeof(buf)), (unsigned long) s_id);
    text_at(0, 0, line);
    s_oled.drawFastHLine(0, 9, 128, SSD1306_WHITE);
  }

  void draw_result()
  {
    draw_header();
    big_mark(0, 13, s_res_ok);
    s_oled.setTextSize(2);
    s_oled.setCursor(32, 18);
    s_oled.print(s_res_ok ? "HOTOVO" : "CHYBA");
    s_oled.setTextSize(1);
    char line[24];
    if (s_res_ok && s_res_bps)
    {
      snprintf(line, sizeof(line), "%lu:%02lu  %lu.%lu kB/s", (unsigned long)(s_res_secs / 60), (unsigned long)(s_res_secs % 60),
               (unsigned long)(s_res_bps / 1000), (unsigned long)(s_res_bps / 100 % 10));
      text_at(0, 39, line);
      wrapped(48, result_text(s_res_msg), 2);
    }
    else wrapped(39, result_text(s_res_msg), 3);
  }

  void draw_session()
  {
    if (s_mode == RESULT) { draw_result(); return; }
    draw_header();
    text_at(0, 11, s_fw_name);

    char line[24];
    uint32_t const pct = s_total ? s_base * 100u / s_total : 0;
    snprintf(line, sizeof(line), "%lu%%", (unsigned long) pct);
    s_oled.setTextSize(2);
    s_oled.setCursor(0, 21);
    s_oled.print(line);
    s_oled.setTextSize(1);

    // rate and time left once data flows
    if (s_data_ms && s_base > s_data_base && millis() > s_data_ms + 1000)
    {
      uint32_t const ms = millis() - s_data_ms;
      uint32_t const bps = (uint32_t)((uint64_t)(s_base - s_data_base) * LDFU_CHUNK_LEN * 1000u / ms);
      snprintf(line, sizeof(line), "%lu.%lu kB/s", (unsigned long)(bps / 1000), (unsigned long)(bps / 100 % 10));
      text_right(127, 21, line);
      if (bps)
      {
        uint32_t const left = (uint32_t)((uint64_t)(s_total - s_base) * LDFU_CHUNK_LEN / bps);
        snprintf(line, sizeof(line), "zbyva %lu:%02lu", (unsigned long)(left / 60), (unsigned long)(left % 60));
        text_right(127, 30, line);
      }
    }

    text_at(0, 39, s_stage);
    s_oled.drawRect(0, 48, 128, 7, SSD1306_WHITE);
    s_oled.fillRect(2, 50, (int16_t)(124u * pct / 100u), 3, SSD1306_WHITE);

    // the repeater as the updater hears it (down) and the updater as the repeater hears it (up)
    if (s_rssi || s_rrssi)
    {
      s_oled.setCursor(0, 57);
      s_oled.write(0x19);
      snprintf(line, sizeof(line), "%d", s_rssi);
      text_at(7, 57, line);
      bars(34, 56, s_rssi);
      s_oled.setCursor(66, 57);
      s_oled.write(0x18);
      snprintf(line, sizeof(line), "%d", s_rrssi);
      text_at(73, 57, line);
      bars(100, 56, s_rrssi);
    }
  }

  void draw()
  {
    s_oled.clearDisplay();
    s_oled.setTextSize(1);
    s_oled.setTextColor(SSD1306_WHITE);
    s_oled.setTextWrap(false);
    uint32_t pin;
    if (ble::pairing(&pin)) draw_pairing(pin);
    else if (pair_failed_recent()) draw_pair_failed();
    else if (s_mode != IDLE) draw_session();
    else if (millis() < s_splash_until) draw_splash();
    else draw_idle();
    s_oled.display();
    s_drawn_ms = millis();
    s_dirty = false;
  }
}

bool display::begin()
{
#if PIN_VEXT >= 0
  pinMode(PIN_VEXT, OUTPUT);
  digitalWrite(PIN_VEXT, LOW);    // Vext on (MeshCore runs the Heltec OLED with this pin LOW)
#endif
#if PIN_USER_BTN >= 0
  pinMode(PIN_USER_BTN, INPUT_PULLUP);
#endif
  delay(100);
  Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);
  s_ok = s_oled.begin(SSD1306_SWITCHCAPVCC, 0x3C, true, false);   // Wire started above
  if (!s_ok) return false;
  s_oled.cp437(true);             // the right glyphs for the arrows 0x18 / 0x19
  s_on = true;
  s_fw_count = store::count();
  s_splash_until = millis() + SPLASH_MS;
  wake();
  draw();                         // the logo at once, while the radio and Bluetooth start
  return true;
}

void display::wake()
{
  s_active_ms = millis();
  s_dirty = true;
}

void display::set_config(uint32_t freq, int8_t power)
{
  s_freq = freq;
  s_power = power;
  s_dirty = true;
}

void display::fw_changed()
{
  s_fw_count = store::count();
  s_dirty = true;
}

void display::usb_activity()
{
  bool const was = s_usb_seen && millis() - s_usb_ms < USB_ACTIVE_MS;
  s_usb_seen = true;
  s_usb_ms = millis();
  if (!was) s_dirty = true;
}

void display::task()
{
  if (!s_ok) return;

#if PIN_USER_BTN >= 0
  bool const down = digitalRead(PIN_USER_BTN) == LOW;
#else
  bool const down = false;
#endif
  if (down && !s_btn_down)
  {
    if (s_mode == RESULT) s_mode = IDLE;   // a press dismisses the result
    s_splash_until = 0;                    // and skips the logo
    wake();
  }
  s_btn_down = down;

  uint32_t pin;
  bool const pairing = ble::pairing(&pin);
  if (pairing && pin != s_pin_shown) { s_pin_shown = pin; wake(); }
  if (!pairing && s_pin_shown != UINT32_MAX) { s_pin_shown = UINT32_MAX; wake(); }
  bool const failed = pair_failed_recent();
  if (failed != s_failed_shown) { s_failed_shown = failed; wake(); }

  if (s_mode == RESULT && millis() - s_res_ms > DONE_SHOW_MS) { s_mode = IDLE; s_dirty = true; }
  if (s_splash_until && millis() >= s_splash_until) { s_splash_until = 0; s_dirty = true; }

  if (!pairing && millis() - s_active_ms > SLEEP_MS) { power(false); return; }
  power(true);
  if (s_dirty || millis() - s_drawn_ms >= REDRAW_MS) draw();
}

void display::session_start(uint32_t id, uint32_t freq, uint32_t total, const char *fw_name)
{
  (void) freq;
  strlcpy(s_fw_name, fw_name && *fw_name ? fw_name : "(bez nazvu)", sizeof(s_fw_name));
  s_mode = SESSION;
  s_id = id;
  const scan::Repeater *r = scan::find(id);
  s_board = r ? r->board : 0;
  strlcpy(s_stage, "Spojeni...", sizeof(s_stage));
  s_base = 0;
  s_total = total;
  s_rssi = s_rrssi = 0;
  s_t0 = millis();
  s_data_ms = 0;
  s_data_base = 0;
  s_splash_until = 0;
  if (!s_ok) return;
  wake();
  power(true);
  draw();
}

void display::session_progress(const char *stage, uint32_t base, uint32_t total, int rssi, int rrssi, uint32_t hold_ms)
{
  if (!strcmp(stage, "erase")) snprintf(s_stage, sizeof(s_stage), "1/3 Mazani ~%lu s", (unsigned long)((hold_ms + 999) / 1000));
  else if (!strcmp(stage, "data")) strlcpy(s_stage, "2/3 Prenos dat", sizeof(s_stage));
  else if (!strcmp(stage, "finish")) strlcpy(s_stage, "3/3 Kontrola obrazu", sizeof(s_stage));
  else strlcpy(s_stage, "Spojeni...", sizeof(s_stage));
  if (!strcmp(stage, "data") && !s_data_ms) { s_data_ms = millis(); s_data_base = base; }
  s_base = base;
  s_total = total;
  if (rssi || rrssi) { s_rssi = rssi; s_rrssi = rrssi; }
  if (!s_ok) return;
  s_active_ms = millis();
  if (strcmp(stage, "data") == 0 && millis() - s_drawn_ms < PROGRESS_MS) return;
  power(true);
  draw();
}

void display::session_done(bool ok, const char *msg)
{
  s_mode = RESULT;
  s_res_ok = ok;
  strlcpy(s_res_msg, msg, sizeof(s_res_msg));
  s_res_ms = millis();
  s_res_secs = (millis() - s_t0) / 1000;
  s_res_bps = 0;
  if (ok)
  {
    s_base = s_total;
    uint32_t const ms = s_data_ms ? millis() - s_data_ms : 0;
    if (ms > 1000 && s_total > s_data_base)
      s_res_bps = (uint32_t)((uint64_t)(s_total - s_data_base) * LDFU_CHUNK_LEN * 1000u / ms);
  }
  if (!s_ok) return;
  wake();
  power(true);
  draw();
}
