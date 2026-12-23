#include "display.h"
#include "app.h"
#include "ble.h"
#include "config.h"
#include "lang.h"
#include "logo.h"
#include "power.h"
#include "scan.h"
#include "store.h"
#include "wifi_ap.h"

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_SSD1306.h>
#include <qrcode.h>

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
#define QR_MAX         29        // QR code version 3 at most (2 px a module on the screen)
#define UI_IDLE_MS     20000u    // menu, info, a question: closed after this long without a press
#define CONNECT_MS     120000u   // the QR codes stay this long without a press
#define MENU_ROWS      5
#define LDFU_SUBTITLE  "Radio DFU"   // under "LDFU" on the logo (firmware over the radio, GFSK)
#define LDFU_PROJECT   "github.com/mesh-cz"

namespace
{
  Adafruit_SSD1306 s_oled(128, 64, &Wire, PIN_OLED_RST);
  bool     s_ok;
  bool     s_on;
  uint32_t s_active_ms;
  uint32_t s_drawn_ms;
  bool     s_dirty = true;
  bool     s_wifi_on;            // as drawn in the status line
  int      s_wifi_sta;
  uint8_t  s_net_state;          // another network, as drawn (wifi::Sta)

  // QR codes: join the Wi-Fi (WIFI:...) and open the page (http://...)
  struct Qr { uint8_t m[QR_MAX][(QR_MAX + 7) / 8]; int size; };   // size 0: none (text too long)
  Qr       s_qr_wifi, s_qr_url, s_qr_net;   // ... and the page on another network
  Qr      *s_qr_target;

  // Menu and the screens it opens (button: short = next, held = choose)
  enum Ui : uint8_t { UI_NONE, UI_MENU, UI_CONNECT1, UI_CONNECT2, UI_NET, UI_INFO, UI_ASK_OFF, UI_ASK_FORGET, UI_LANG };
  Ui       s_ui;
  uint32_t s_ui_ms;              // the last press
  int      s_sel, s_top;         // menu item chosen, first one shown
  int      s_lang_sel;           // the language picker: the language marked
  bool     s_lang_first;         // ... opened by the first start (never chosen yet)
  bool     s_lang_asked;         // ... once a start
  enum Item : uint8_t { IT_WIFI, IT_CONNECT, IT_NET, IT_MODE, IT_POWER, IT_LANG, IT_INFO, IT_FORGET, IT_OFF, IT_BACK, IT_COUNT };
  const int8_t POWERS[] = { 22, 14, 5 };   // the menu goes round these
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
  char     s_res_msg[64];         // a message without a translation, as it came (3 lines of 21 at most)
  Txt      s_res_txt = T_COUNT;   // the translated one (result_id), looked up before s_res_msg cuts it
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
  const uint8_t ICON_WIFI[8]   = { 0x00, 0x7C, 0x82, 0x38, 0x44, 0x10, 0x10, 0x00 };

  // LDFU board number (beacon) -> short name, at most 9 characters (as the LDFU page names them)
  const char *board_name(uint16_t b, char *buf, size_t cap)
  {
    static const char *const names[] = { nullptr, "T114", "RAK4631", "XIAO", "XIAO Sns", "ProMicro",
                                         "YomaMesh", "AlbaMesh", "SenseCAP" };
    if (b < sizeof(names) / sizeof(names[0]) && names[b]) return names[b];
    snprintf(buf, cap, tr(T_BOARD_N), (unsigned) b);
    return buf;
  }

  void screen_on(bool on)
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

  // The message the own firmware update ends with (ota_progress)
  const char *const OTA_DONE_MSG = "updater restarts";

  // Session messages (session.cpp, English) in short words of the display language: their text, or T_COUNT
  Txt result_id(const char *m)
  {
    static const struct { const char *msg; Txt t; } map[] = {
      { "image accepted, the application starts", T_R_ACCEPTED },
      { "no answer to FINISH and no more beacons: probably updated", T_R_SILENT },
      { "no answer to FINISH, the repeater still beacons", T_R_REJECTED },
      { "cancelled", T_R_CANCELLED },
      { "no answer to START", T_R_NO_START },
      { "no answer after the erase", T_R_NO_ERASE },
      { "repeater lost (no acknowledgement for 60 s)", T_R_LOST },
      { "BAD_TOKEN", T_R_BAD_TOKEN },
      { "BAD_CRC", T_R_BAD_CRC },
      { "INVALID_IMAGE", T_R_INVALID },
      { "TOO_LARGE", T_R_TOO_LARGE },
      { "no firmware stored", T_R_NO_FW },
      { OTA_DONE_MSG, T_R_RESTART },
      { "end: CRC32 mismatch", T_R_FILE_CRC },
      { "end: incomplete", T_R_FILE_PART },
      { "put ota: not an updater image for this board (" LDFU_BOARD_ID ")", T_R_NOT_UPDATER },
      { "put ota: not an application image (use the -app.bin file, not merged.bin)", T_R_NOT_APP },
    };
    for (auto &e : map) if (!strcmp(m, e.msg)) return e.t;
    return T_COUNT;
  }
  const char *result_text() { return s_res_txt < T_COUNT ? tr(s_res_txt) : s_res_msg; }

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
    text_at(42 + (83 - ((int16_t) strlen(LDFU_SUBTITLE) * 6 - 1)) / 2, 40, LDFU_SUBTITLE);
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
    if (wifi::active())   // inverted: a device is on the network
    {
      if (wifi::stations() > 0)
      {
        s_oled.fillRect(96, 0, 9, 9, SSD1306_WHITE);
        s_oled.drawBitmap(96, 0, ICON_WIFI, 8, 8, SSD1306_BLACK);
      }
      else icon(96, 0, ICON_WIFI);
    }
    snprintf(line, sizeof(line), "FW%d", s_fw_count);
    text_right(127, 0, line);
    s_oled.drawFastHLine(0, 9, 128, SSD1306_WHITE);
  }

  void draw_pairing(uint32_t pin)
  {
    icon(0, 0, ICON_BT);
    text_at(11, 0, tr(T_PAIR_TITLE));
    s_oled.drawFastHLine(0, 9, 128, SSD1306_WHITE);
    text_at(0, 14, tr(T_PAIR_PIN));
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
    text_at(11, 0, tr(T_PAIR_TITLE));
    s_oled.drawFastHLine(0, 9, 128, SSD1306_WHITE);
    big_mark(0, 16, false);
    s_oled.setTextSize(2);
    s_oled.setCursor(32, 21);
    s_oled.print(tr(T_PAIR_FAILED));
    s_oled.setTextSize(1);
    text_at(0, 46, tr(T_PAIR_FAIL1));
    text_at(0, 55, tr(T_PAIR_FAIL2));
  }

  void qr_take(esp_qrcode_handle_t q)
  {
    Qr &t = *s_qr_target;
    int const n = esp_qrcode_get_size(q);
    t.size = n <= QR_MAX ? n : 0;
    memset(t.m, 0, sizeof(t.m));
    for (int y = 0; y < t.size; y++)
      for (int x = 0; x < t.size; x++)
        if (esp_qrcode_get_module(q, x, y)) t.m[y][x / 8] |= 0x80 >> (x % 8);
  }

  void qr_encode(Qr &t, const char *text)
  {
    t.size = 0;
    s_qr_target = &t;
    esp_qrcode_config_t cfg = ESP_QRCODE_CONFIG_DEFAULT();
    cfg.display_func = qr_take;
    cfg.max_qrcode_version = 3;
    cfg.qrcode_ecc_level = ESP_QRCODE_ECC_LOW;
    esp_qrcode_generate(&cfg, text);   // fails (no code) when the text needs a larger version
  }

  void qr_escape(char *out, size_t cap, const char *in)
  {
    size_t n = 0;
    for (; *in && n + 2 < cap; in++)
    {
      if (strchr("\\;,:\"", *in)) out[n++] = '\\';
      out[n++] = *in;
    }
    out[n] = 0;
  }

  void qr_make()
  {
    char ssid[40], pass[2 * WIFI_PASS_MAX + 1], text[200];
    qr_escape(ssid, sizeof(ssid), wifi::ssid());
    qr_escape(pass, sizeof(pass), wifi::password());
    snprintf(text, sizeof(text), "WIFI:T:WPA;S:%s;P:%s;;", ssid, pass);
    qr_encode(s_qr_wifi, text);
    snprintf(text, sizeof(text), "http://%s", wifi::ip());
    qr_encode(s_qr_url, text);
    s_qr_net.size = 0;
    if (wifi::sta_state() == wifi::STA_UP)
    {
      snprintf(text, sizeof(text), "http://%s", wifi::sta_ip());
      qr_encode(s_qr_net, text);
    }
  }

  // A QR code at 2 px a module, dark on a white box (x, y, w, h); false if there is none
  bool draw_qr(const Qr &q, int16_t x, int16_t y, int16_t w, int16_t h)
  {
    if (!q.size) return false;
    s_oled.fillRect(x, y, w, h, SSD1306_WHITE);
    int16_t const side = (int16_t)(2 * q.size);
    int16_t const ox = x + (w - side) / 2, oy = y + (h - side) / 2;
    for (int r = 0; r < q.size; r++)
      for (int c = 0; c < q.size; c++)
        if (q.m[r][c / 8] & (0x80 >> (c % 8))) s_oled.fillRect(ox + 2 * c, oy + 2 * r, 2, 2, SSD1306_BLACK);
    return true;
  }

  // At most `cols` characters of t from `from` at (x, y)
  void text_cut(int16_t x, int16_t y, const char *t, size_t from, size_t cols)
  {
    char line[22];
    if (from >= strlen(t)) return;
    strlcpy(line, t + from, cols + 1 < sizeof(line) ? cols + 1 : sizeof(line));
    text_at(x, y, line);
  }

  // Battery in a top line: "3.92V" and a gauge ending at the right edge
  void draw_battery(int16_t right)
  {
    uint16_t const mv = power::battery_mv();
    if (!mv) return;
    char line[12];
    snprintf(line, sizeof(line), "%u.%02uV", mv / 1000, (mv % 1000) / 10);
    text_right(right - 15, 0, line);
    int16_t const x = right - 12;
    s_oled.drawRect(x, 0, 12, 7, SSD1306_WHITE);
    s_oled.fillRect(x + 12, 2, 1, 3, SSD1306_WHITE);
    int const pct = power::battery_pct();
    if (pct > 0) s_oled.fillRect(x + 2, 2, (int16_t)((8 * pct + 50) / 100), 3, SSD1306_WHITE);
  }

  const char *mode_text(wifi::Mode m)
  {
    return tr(m == wifi::MODE_ON ? T_MODE_ON : m == wifi::MODE_OFF ? T_MODE_OFF : T_MODE_AUTO);
  }

  void item_text(int i, char *out, size_t cap)
  {
    switch (i)
    {
      case IT_WIFI:
        if (!wifi::active()) strlcpy(out, tr(T_IT_WIFI_OFF), cap);
        else if (wifi::off_in_s()) snprintf(out, cap, tr(T_IT_WIFI_ON_MIN), (unsigned long)((wifi::off_in_s() + 59) / 60));
        else strlcpy(out, tr(T_IT_WIFI_ON), cap);
        break;
      case IT_CONNECT: strlcpy(out, tr(T_IT_CONNECT), cap); break;
      case IT_NET:
        switch (wifi::sta_state())
        {
          case wifi::STA_UP:         snprintf(out, cap, tr(T_IT_NET_UP), wifi::sta_ssid()); break;
          case wifi::STA_CONNECTING: strlcpy(out, tr(T_IT_NET_JOINING), cap); break;
          case wifi::STA_FAILED:     strlcpy(out, tr(T_IT_NET_FAILED), cap); break;
          case wifi::STA_NONE:       strlcpy(out, tr(T_IT_NET_NONE), cap); break;
          default:                   strlcpy(out, tr(T_IT_NET_WIFI_OFF), cap); break;
        }
        break;
      case IT_MODE:    snprintf(out, cap, tr(T_IT_MODE), mode_text(wifi::mode())); break;
      case IT_POWER:   snprintf(out, cap, tr(T_IT_POWER), app_power()); break;
      case IT_LANG:    strlcpy(out, tr(T_IT_LANG), cap); break;
      case IT_INFO:    strlcpy(out, tr(T_IT_INFO), cap); break;
      case IT_FORGET:  strlcpy(out, tr(T_IT_FORGET), cap); break;
      case IT_OFF:     strlcpy(out, tr(T_IT_OFF), cap); break;
      default:         strlcpy(out, tr(T_IT_BACK), cap); break;
    }
  }

  void draw_menu()
  {
    char line[24];
    snprintf(line, sizeof(line), "MENU %d/%d", s_sel + 1, (int) IT_COUNT);
    text_at(0, 0, line);
    draw_battery(127);
    s_oled.drawFastHLine(0, 9, 128, SSD1306_WHITE);
    for (int i = 0; i < MENU_ROWS && s_top + i < IT_COUNT; i++)
    {
      int16_t const y = 11 + 10 * i;
      item_text(s_top + i, line, 21);
      if (s_top + i == s_sel)
      {
        s_oled.fillRect(0, y - 1, 124, 10, SSD1306_WHITE);
        s_oled.setTextColor(SSD1306_BLACK);
        text_at(2, y, line);
        s_oled.setTextColor(SSD1306_WHITE);
      }
      else text_at(2, y, line);
    }
    // where the window is in the list
    s_oled.drawFastVLine(126, 11, 52, SSD1306_WHITE);
    int16_t const h = (int16_t)(52 * MENU_ROWS / IT_COUNT);
    s_oled.fillRect(125, (int16_t)(11 + 52 * s_top / IT_COUNT), 3, h, SSD1306_WHITE);
  }

  // Connect a phone 1/2: join the network (QR, name, password)
  void draw_connect1()
  {
    int16_t const tx = draw_qr(s_qr_wifi, 0, 0, 62, 64) ? 66 : 0;
    size_t const cols = (size_t)((128 - tx + 1) / 6);
    text_cut(tx, 0, tr(T_C1_TITLE), 0, cols);
    s_oled.drawFastHLine(tx, 9, 128 - tx, SSD1306_WHITE);
    text_cut(tx, 12, wifi::ssid(), 0, cols);
    text_cut(tx, 24, tr(T_PASSWORD), 0, cols);
    text_cut(tx, 34, wifi::password(), 0, cols);
    if (strlen(wifi::password()) > cols) text_cut(tx, 43, wifi::password(), cols, cols);
    else text_cut(tx, 47, tr(T_HINT_NEXT), 0, cols);
    text_cut(tx, 56, tr(T_HINT_CLOSE), 0, cols);
  }

  // Connect a phone 2/2: open the page (QR, address)
  void draw_connect2()
  {
    char url[32];
    snprintf(url, sizeof(url), "http://%s", wifi::ip());
    int16_t const tx = draw_qr(s_qr_url, 0, 0, 54, 54) ? 59 : 0;
    size_t const cols = (size_t)((128 - tx + 1) / 6);
    text_cut(tx, 0, tr(T_C2_TITLE), 0, cols);
    s_oled.drawFastHLine(tx, 9, 128 - tx, SSD1306_WHITE);
    text_cut(tx, 12, tr(T_C2_L1), 0, cols);
    text_cut(tx, 22, tr(T_C2_L2), 0, cols);
    text_cut(tx, 32, tr(T_C2_L3), 0, cols);
    text_cut(tx, 44, tr(T_HINT_CLOSE), 0, cols);
    text_at(4, 56, url);
  }

  // Another network (hotspot, home Wi-Fi): joined -> QR and address of the page there
  void draw_net()
  {
    char line[40];
    if (wifi::sta_state() == wifi::STA_UP)
    {
      int16_t const tx = draw_qr(s_qr_net, 0, 0, 54, 54) ? 59 : 0;
      size_t const cols = (size_t)((128 - tx + 1) / 6);
      text_cut(tx, 0, tr(T_NET_TITLE), 0, cols);
      s_oled.drawFastHLine(tx, 9, 128 - tx, SSD1306_WHITE);
      text_cut(tx, 12, wifi::sta_ssid(), 0, cols);
      snprintf(line, sizeof(line), "%d dBm", wifi::sta_rssi());
      text_cut(tx, 22, line, 0, cols);
      text_cut(tx, 32, tr(T_NET_PASS1), 0, cols);
      text_cut(tx, 41, tr(T_NET_PASS2), 0, cols);
      snprintf(line, sizeof(line), "http://%s", wifi::sta_ip());
      text_cut(0, 56, line, 0, 21);
      return;
    }
    text_at(0, 0, tr(T_NET_TITLE));
    s_oled.drawFastHLine(0, 9, 128, SSD1306_WHITE);
    switch (wifi::sta_state())
    {
      case wifi::STA_CONNECTING:
        text_at(0, 14, tr(T_NET_JOINING));
        text_cut(0, 24, wifi::sta_ssid(), 0, 21);
        break;
      case wifi::STA_FAILED:
        text_at(0, 14, tr(T_NET_FAILED1));
        text_at(0, 24, tr(T_NET_FAILED2));
        break;
      case wifi::STA_NONE:
        text_at(0, 14, tr(T_NET_NONE1));
        text_at(0, 24, tr(T_NET_NONE2));
        text_at(0, 34, tr(T_NET_NONE3));
        break;
      default:
        text_at(0, 14, tr(T_NET_WIFI_OFF));
        break;
    }
    snprintf(line, sizeof(line), "%s.local", wifi::host());
    text_cut(0, 46, line, 0, 21);
    text_at(0, 56, tr(T_PRESS_BACK));
  }

  void draw_info()
  {
    text_at(0, 0, tr(T_IT_INFO));
    s_oled.drawFastHLine(0, 9, 128, SSD1306_WHITE);
    char line[48];
    uint16_t const mv = power::battery_mv();
    if (mv) snprintf(line, sizeof(line), tr(T_INFO_BATT), mv / 1000, (mv % 1000) / 10, power::battery_pct());
    else strlcpy(line, tr(power::has_battery() ? T_INFO_NO_BATT : T_INFO_NOT_READ), sizeof(line));
    text_cut(0, 12, line, 0, 21);
    snprintf(line, sizeof(line), "v%s %s", LDFU_UPDATER_VERSION, LDFU_BOARD_NAME);
    text_cut(0, 21, line, 0, 21);
    text_cut(0, 30, LDFU_PROJECT, 0, 21);
    snprintf(line, sizeof(line), tr(T_INFO_BT), ble::name(), ble::bonds());
    text_cut(0, 39, line, 0, 21);
    if (!wifi::active()) strlcpy(line, tr(T_INFO_WIFI_OFF), sizeof(line));
    else if (wifi::off_in_s()) snprintf(line, sizeof(line), tr(T_INFO_WIFI_MIN), wifi::stations(), (unsigned long)((wifi::off_in_s() + 59) / 60));
    else snprintf(line, sizeof(line), tr(T_INFO_WIFI), wifi::stations());
    text_cut(0, 48, line, 0, 21);
    uint32_t const kb = store::free_bytes() / 1024;
    snprintf(line, sizeof(line), tr(T_INFO_FW), store::count(), STORE_SLOTS, (unsigned long)(kb / 1024),
             (unsigned long)(kb % 1024 * 10 / 1024));
    text_cut(0, 57, line, 0, 21);
  }

  void draw_ask(const char *title, const char *l1, const char *l2, const char *l3, const char *yes)
  {
    text_at(0, 0, title);
    s_oled.drawFastHLine(0, 9, 128, SSD1306_WHITE);
    text_at(0, 14, l1);
    text_at(0, 23, l2);
    text_at(0, 32, l3);
    s_oled.fillRect(0, 43, 128, 10, SSD1306_WHITE);
    s_oled.setTextColor(SSD1306_BLACK);
    text_at(2, 44, yes);
    s_oled.setTextColor(SSD1306_WHITE);
    text_at(0, 56, tr(T_ASK_BACK));
  }

  // Language: every language in its own name, the one in use marked (also at the first start)
  void draw_lang()
  {
    text_at(0, 0, tr(T_IT_LANG));
    s_oled.drawFastHLine(0, 9, 128, SSD1306_WHITE);
    // five rows of 9 px (y 11..54), the hint on the last line
    for (int i = 0; i < lang::COUNT && i < 5; i++)
    {
      int16_t const y = 11 + 9 * i;
      char line[24];
      snprintf(line, sizeof(line), "%c %s", i == (int) lang::get() ? '*' : ' ', lang::name((lang::Id) i));
      if (i == s_lang_sel)
      {
        s_oled.fillRect(0, y - 1, 128, 9, SSD1306_WHITE);
        s_oled.setTextColor(SSD1306_BLACK);
        text_at(2, y, line);
        s_oled.setTextColor(SSD1306_WHITE);
      }
      else text_at(2, y, line);
    }
    text_at(0, 56, tr(T_LANG_HINT));
  }

  void draw_ui()
  {
    switch (s_ui)
    {
      case UI_MENU:     draw_menu(); break;
      case UI_CONNECT1: draw_connect1(); break;
      case UI_CONNECT2: draw_connect2(); break;
      case UI_NET:      draw_net(); break;
      case UI_INFO:     draw_info(); break;
      case UI_LANG:     draw_lang(); break;
      case UI_ASK_OFF:
        draw_ask(tr(T_IT_OFF), tr(T_OFF1), tr(T_OFF2), tr(T_OFF3), tr(T_OFF_YES));
        break;
      case UI_ASK_FORGET:
        draw_ask(tr(T_IT_FORGET), tr(T_FORGET1), tr(T_FORGET2), tr(T_FORGET3), tr(T_FORGET_YES));
        break;
      default: break;
    }
  }

  void open_ui(Ui ui)
  {
    s_ui = ui;
    s_ui_ms = millis();
    s_dirty = true;
  }

  void choose(int item)
  {
    switch (item)
    {
      case IT_WIFI:
        wifi::set_active(!wifi::active());
        qr_make();
        wifi::emit_state();
        break;
      case IT_CONNECT:
        if (!wifi::active()) { wifi::set_active(true); wifi::emit_state(); }
        qr_make();
        open_ui(UI_CONNECT1);
        break;
      case IT_NET:
        qr_make();
        open_ui(UI_NET);
        break;
      case IT_MODE:
      {
        wifi::Mode const m = wifi::mode();
        wifi::set_mode(m == wifi::MODE_AUTO ? wifi::MODE_ON : m == wifi::MODE_ON ? wifi::MODE_OFF : wifi::MODE_AUTO);
        wifi::emit_state();
        break;
      }
      case IT_POWER:
      {
        size_t i = 0;
        while (i < sizeof(POWERS) && POWERS[i] != app_power()) i++;
        app_set_power(POWERS[i < sizeof(POWERS) ? (i + 1) % sizeof(POWERS) : 0]);
        break;
      }
      case IT_LANG:
        s_lang_sel = lang::get();
        s_lang_first = false;
        open_ui(UI_LANG);
        break;
      case IT_INFO:   open_ui(UI_INFO); break;
      case IT_FORGET: open_ui(UI_ASK_FORGET); break;
      case IT_OFF:    open_ui(UI_ASK_OFF); break;
      default:        open_ui(UI_NONE); break;
    }
  }

  // Repeaters heard: board, signal, dBm, age, a mark (resume / no firmware / YomaMesh / token)
  void draw_idle()
  {
    draw_status();
    const scan::Repeater *rep[LIST_ROWS];
    size_t const n = scan::recent(rep, LIST_ROWS);
    if (!n)
    {
      text_at(0, 22, tr(T_IDLE_NONE));
      text_at(0, 34, tr(T_IDLE_HINT));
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
    if (s_id) snprintf(line, sizeof(line), "%s %08lX", board_name(s_board, buf, sizeof(buf)), (unsigned long) s_id);
    else strlcpy(line, "Updater LDFU", sizeof(line));   // its own firmware update
    text_at(0, 0, line);
    s_oled.drawFastHLine(0, 9, 128, SSD1306_WHITE);
  }

  void draw_result()
  {
    draw_header();
    big_mark(0, 13, s_res_ok);
    s_oled.setTextSize(2);
    s_oled.setCursor(32, 18);
    s_oled.print(tr(s_res_ok ? T_RES_DONE : T_RES_ERROR));
    s_oled.setTextSize(1);
    char line[24];
    if (s_res_ok && s_res_bps)
    {
      snprintf(line, sizeof(line), "%lu:%02lu  %lu.%lu kB/s", (unsigned long)(s_res_secs / 60), (unsigned long)(s_res_secs % 60),
               (unsigned long)(s_res_bps / 1000), (unsigned long)(s_res_bps / 100 % 10));
      text_at(0, 39, line);
      wrapped(48, result_text(), 2);
    }
    else wrapped(39, result_text(), 3);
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
        snprintf(line, sizeof(line), tr(T_LEFT), (unsigned long)(left / 60), (unsigned long)(left % 60));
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
    else if (s_ui != UI_NONE) draw_ui();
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

bool display::present()
{
  return s_ok;
}

void display::button(bool held)
{
  if (!s_ok) return;
  bool const was_on = s_on;
  wake();
  uint32_t pin;
  if (!was_on || ble::pairing(&pin)) return;            // a press on a dark screen only lights it
  if (s_mode == RESULT) { s_mode = IDLE; return; }      // dismisses the result
  if (s_mode != IDLE) return;                           // (no presses reach here during an update)
  if (s_splash_until) { s_splash_until = 0; return; }   // skips the logo
  s_ui_ms = millis();
  s_dirty = true;
  switch (s_ui)
  {
    case UI_NONE:
      s_sel = s_top = 0;
      open_ui(UI_MENU);
      break;
    case UI_MENU:
      if (held) { choose(s_sel); break; }
      s_sel = (s_sel + 1) % IT_COUNT;
      if (s_sel < s_top) s_top = s_sel;
      if (s_sel >= s_top + MENU_ROWS) s_top = s_sel - MENU_ROWS + 1;
      break;
    case UI_CONNECT1: open_ui(held ? UI_NONE : UI_CONNECT2); break;
    case UI_CONNECT2: open_ui(held ? UI_NONE : UI_CONNECT1); break;
    case UI_NET:      open_ui(UI_MENU); break;
    case UI_INFO:     open_ui(UI_MENU); break;
    case UI_LANG:
      if (!held) { s_lang_sel = (s_lang_sel + 1) % lang::COUNT; break; }
      app_set_lang((lang::Id) s_lang_sel);
      open_ui(s_lang_first ? UI_NONE : UI_MENU);
      s_lang_first = false;
      break;
    case UI_ASK_OFF:
      if (held) power::off("menu");
      open_ui(UI_MENU);
      break;
    case UI_ASK_FORGET:
      if (held) ble::forget();
      open_ui(UI_MENU);
      break;
  }
}

void display::lang_changed()
{
  if (!s_ok) return;
  if (s_ui == UI_LANG && s_lang_first) s_ui = UI_NONE;   // chosen on a page: the question is answered
  s_lang_sel = lang::get();
  wake();
}

void display::wifi_changed(bool show)
{
  if (!s_ok) return;
  qr_make();   // the password may have changed
  if (show && wifi::active() && s_mode == IDLE) open_ui(UI_CONNECT1);
  wake();
}

void display::off_screen(bool low_battery)
{
  if (!s_ok) return;
  s_oled.clearDisplay();
  s_oled.setTextSize(1);
  s_oled.setTextColor(SSD1306_WHITE);
  text_at(0, 0, tr(low_battery ? T_OFF_LOW : T_OFF_NOW));
  s_oled.drawFastHLine(0, 9, 128, SSD1306_WHITE);
  text_at(0, 16, tr(T_OFF_TURN_ON));
  s_oled.setTextSize(2);
  s_oled.setCursor(0, 28);
  s_oled.print("RST");
  s_oled.setTextSize(1);
  text_at(40, 32, tr(T_OFF_NEXT_PRG));
  text_at(0, 48, tr(low_battery ? T_OFF_CHARGE : T_OFF_DARK1));
  if (!low_battery) text_at(0, 56, tr(T_OFF_DARK2));
  screen_on(true);
  s_oled.display();
  delay(3000);
  s_oled.clearDisplay();
  s_oled.display();
  screen_on(false);
}

void display::task()
{
  if (!s_ok) return;

  // the Wi-Fi icon follows the access point and the devices on it
  bool const won = wifi::active();
  int const sta = wifi::stations();
  if (won != s_wifi_on || sta != s_wifi_sta) { s_wifi_on = won; s_wifi_sta = sta; s_dirty = true; }
  uint8_t const net = wifi::sta_state();
  if (net != s_net_state)
  {
    s_net_state = net;
    if (s_ui == UI_NET) qr_make();   // the address there
    s_dirty = true;
  }
  if (s_ui != UI_NONE)
  {
    bool const qr = s_ui == UI_CONNECT1 || s_ui == UI_CONNECT2 || s_ui == UI_NET;
    bool const slow = qr || (s_ui == UI_LANG && s_lang_first);   // the first start: as long as the QR codes
    if ((qr && !won) || s_mode != IDLE || millis() - s_ui_ms > (slow ? CONNECT_MS : UI_IDLE_MS)) { s_ui = UI_NONE; s_dirty = true; }
    else s_active_ms = millis();   // stays lit while open
  }

  uint32_t pin;
  bool const pairing = ble::pairing(&pin);
  if (pairing && pin != s_pin_shown) { s_pin_shown = pin; wake(); }
  if (!pairing && s_pin_shown != UINT32_MAX) { s_pin_shown = UINT32_MAX; wake(); }
  bool const failed = pair_failed_recent();
  if (failed != s_failed_shown) { s_failed_shown = failed; wake(); }

  if (s_mode == RESULT && millis() - s_res_ms > DONE_SHOW_MS) { s_mode = IDLE; s_dirty = true; }
  if (s_splash_until && millis() >= s_splash_until) { s_splash_until = 0; s_dirty = true; }
  // the first start (no language chosen yet): ask once the logo is gone
  if (!s_splash_until && !s_lang_asked && s_mode == IDLE && s_ui == UI_NONE && !pairing)
  {
    s_lang_asked = true;
    if (!lang::chosen())
    {
      s_lang_sel = lang::get();
      s_lang_first = true;
      open_ui(UI_LANG);
      wake();
    }
  }

  if (!pairing && millis() - s_active_ms > SLEEP_MS) { screen_on(false); return; }
  screen_on(true);
  if (s_dirty || millis() - s_drawn_ms >= REDRAW_MS) draw();
}

void display::session_start(uint32_t id, uint32_t freq, uint32_t total, const char *fw_name)
{
  (void) freq;
  strlcpy(s_fw_name, fw_name && *fw_name ? fw_name : tr(T_NO_NAME), sizeof(s_fw_name));
  s_mode = SESSION;
  s_id = id;
  const scan::Repeater *r = scan::find(id);
  s_board = r ? r->board : 0;
  strlcpy(s_stage, tr(T_ST_CONNECT), sizeof(s_stage));
  s_base = 0;
  s_total = total;
  s_rssi = s_rrssi = 0;
  s_t0 = millis();
  s_data_ms = 0;
  s_data_base = 0;
  s_splash_until = 0;
  if (!s_ok) return;
  wake();
  screen_on(true);
  draw();
}

void display::session_progress(const char *stage, uint32_t base, uint32_t total, int rssi, int rrssi, uint32_t hold_ms)
{
  if (!strcmp(stage, "erase")) snprintf(s_stage, sizeof(s_stage), tr(T_ST_ERASE), (unsigned long)((hold_ms + 999) / 1000));
  else if (!strcmp(stage, "data")) strlcpy(s_stage, tr(T_ST_DATA), sizeof(s_stage));
  else if (!strcmp(stage, "finish")) strlcpy(s_stage, tr(T_ST_FINISH), sizeof(s_stage));
  else strlcpy(s_stage, tr(T_ST_CONNECT), sizeof(s_stage));
  if (!strcmp(stage, "data") && !s_data_ms) { s_data_ms = millis(); s_data_base = base; }
  s_base = base;
  s_total = total;
  if (rssi || rrssi) { s_rssi = rssi; s_rrssi = rrssi; }
  if (!s_ok) return;
  s_active_ms = millis();
  if (strcmp(stage, "data") == 0 && millis() - s_drawn_ms < PROGRESS_MS) return;
  screen_on(true);
  draw();
}

void display::session_done(bool ok, const char *msg)
{
  s_mode = RESULT;
  s_res_ok = ok;
  s_res_txt = result_id(msg);   // before the copy: longer messages do not fit s_res_msg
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
  screen_on(true);
  draw();
}

void display::ota_progress(uint32_t done, uint32_t total, const char *err)
{
  if (err) { session_done(false, err); return; }
  uint32_t const chunks = (total + LDFU_CHUNK_LEN - 1) / LDFU_CHUNK_LEN;
  if (done == 0)
  {
    session_start(0, 0, chunks, tr(T_OTA_NAME));
    s_board = 0;
    strlcpy(s_stage, tr(T_OTA_STAGE), sizeof(s_stage));
    s_data_ms = millis();
    s_data_base = 0;
    return;
  }
  if (done >= total) { session_done(true, OTA_DONE_MSG); return; }
  s_base = done / LDFU_CHUNK_LEN;
  if (!s_ok) return;
  s_active_ms = millis();
  if (millis() - s_drawn_ms < PROGRESS_MS) return;
  screen_on(true);
  draw();
}
