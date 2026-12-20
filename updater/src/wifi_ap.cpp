#include "wifi_ap.h"
#include "board.h"
#include "display.h"
#include "util.h"
#include "web_page.h"   // the page, gzipped (tools/embed_web.py makes it from web/index.html)

#include <Arduino.h>
#include <Preferences.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_http_server.h>
#include <esp_netif.h>
#include <dhcpserver/dhcpserver.h>
#include <freertos/stream_buffer.h>
#include <lwip/sockets.h>
#include <atomic>

#define WIFI_CHANNEL     6
#define WIFI_IP          192, 168, 111, 1                  // the updater on its network (wifi::ip())
#define WIFI_MAX_STA     4
#define IDLE_MS          (15u * 60u * 1000u)   // off after this long with no device on the network
#define RX_BUFFER        8192                  // command lines from the pages
#define TX_BUFFER        8192                  // answer lines to the pages
#define FRAME_MAX        1100                  // one command line (as CMD_LINE_MAX in main.cpp)
#define SEND_MAX         1400                  // bytes per WebSocket frame to the pages
#define WS_MAX           4                     // pages at once
#define PASS_RANDOM_LEN  10
#define STA_TRY_MS       15000                 // one saved network this long, then the next
#define STA_RETRY_MS     60000                 // all failed: again after this (not while a device is on the AP)
#define SCAN_SHOW        15                    // networks reported by `wifi scan`

namespace
{
  Preferences      s_prefs;
  wifi::Mode       s_mode = wifi::MODE_AUTO;
  char             s_ssid[16];
  char             s_pass[WIFI_PASS_MAX + 1];
  bool             s_up;
  bool             s_timer;        // the idle timer may turn it off
  uint32_t         s_last_ms;      // a device was on the network last (or the AP came up)
  httpd_handle_t   s_srv;
  StreamBufferHandle_t s_rx, s_tx;
  std::atomic<bool> s_drain_queued{false};
  std::atomic<int>  s_clients{0};
  char             s_host[24];     // mDNS name, "ldfu-xxxx"

  // Saved networks (hotspot, home Wi-Fi) the updater joins besides its own.
  struct Net { char ssid[33]; char pass[65]; uint8_t fail; };
  enum Fail : uint8_t { FAIL_NONE, FAIL_NOTFOUND, FAIL_AUTH, FAIL_OTHER };
  Net              s_nets[WIFI_NETS_MAX];
  int              s_net_n;
  enum StaRun : uint8_t { RUN_START, RUN_TRY, RUN_UP, RUN_WAIT };
  StaRun           s_run;
  int              s_try;          // the network tried or joined
  int              s_try_left;     // networks left in this round
  uint32_t         s_try_ms;
  char             s_sta_ssid[33];
  char             s_sta_ip[16];
  bool             s_scanning;
  bool             s_sta_changed;
  std::atomic<uint8_t> s_disc{0};  // a failed attempt (disconnect reason), from the Wi-Fi event task

  // Touched by the server task only.
  int     s_ws[WS_MAX] = { -1, -1, -1, -1 };
  bool    s_ws_ok[WS_MAX];   // may use the updater: joined through its own network, or `auth` with its password
  uint8_t s_frame[FRAME_MAX];
  uint8_t s_send[SEND_MAX];

  int ws_slot(int fd)
  {
    for (int i = 0; i < WS_MAX; i++) if (s_ws[i] == fd) return i;
    return -1;
  }

  void ws_add(int fd, bool ok)
  {
    int i = ws_slot(fd);
    if (i < 0)
      for (i = 0; i < WS_MAX && s_ws[i] >= 0; i++) {}
    if (i >= WS_MAX) return;
    if (s_ws[i] < 0) s_clients++;
    s_ws[i] = fd;
    s_ws_ok[i] = ok;
  }

  void ws_remove(int fd)
  {
    for (int i = 0; i < WS_MAX; i++)
      if (s_ws[i] == fd) { s_ws[i] = -1; s_ws_ok[i] = false; s_clients--; }
  }

  // The page came through the updater's own network (to 192.168.111.1): it
  // knows the Wi-Fi password already. Through another network (hotspot, home
  // Wi-Fi) it has to send it first (`auth`).
  bool via_own_network(int fd)
  {
    struct sockaddr_storage a = {};
    socklen_t len = sizeof(a);
    if (getsockname(fd, (struct sockaddr *) &a, &len) != 0) return false;
    const uint8_t *b;
    if (a.ss_family == AF_INET) b = (const uint8_t *) &((struct sockaddr_in *) &a)->sin_addr.s_addr;
    else if (a.ss_family == AF_INET6)
    {
      static const uint8_t V4_MAPPED[12] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF };
      const uint8_t *s = ((struct sockaddr_in6 *) &a)->sin6_addr.s6_addr;
      if (memcmp(s, V4_MAPPED, sizeof(V4_MAPPED))) return false;
      b = s + 12;
    }
    else return false;
    uint8_t const own[4] = { WIFI_IP };
    return !memcmp(b, own, 4);
  }

  // A browser sends the page's address as Origin: only this updater's own page
  // may open the WebSocket (not another web site the same browser has open).
  bool origin_ok(httpd_req_t *req)
  {
    char origin[96], host[80], want[96];
    esp_err_t const e = httpd_req_get_hdr_value_str(req, "Origin", origin, sizeof(origin));
    if (e == ESP_ERR_HTTPD_RESULT_TRUNC) return false;   // no address of the updater is that long
    if (e != ESP_OK) return true;                        // none: not a browser
    if (httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host)) != ESP_OK) return true;
    snprintf(want, sizeof(want), "http://%s", host);
    return !strcasecmp(origin, want);
  }

  void ws_reply(httpd_req_t *req, const char *line)
  {
    char buf[64];
    int const n = snprintf(buf, sizeof(buf), "%s\n", line);
    httpd_ws_frame_t f = {};
    f.type    = HTTPD_WS_TYPE_BINARY;
    f.payload = (uint8_t *) buf;
    f.len     = (size_t) n;
    httpd_ws_send_frame(req, &f);
  }

  // A session ends (page closed, link lost, server stopped).
  void on_close(httpd_handle_t, int fd)
  {
    ws_remove(fd);
    close(fd);
  }

  esp_err_t page_get(httpd_req_t *req)
  {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, (const char *) WEB_PAGE_GZ, sizeof(WEB_PAGE_GZ));
  }

  // Anything else: to the page (a typed address, a browser asking for an icon).
  esp_err_t other_get(httpd_req_t *req)
  {
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "/");
    return httpd_resp_send(req, nullptr, 0);
  }

  // One command line per frame (text or binary); the line end is added here.
  // `auth [password]` is answered here: {"ev":"auth","ok":true|false,"own":..}; a page
  // that has to send it and has not gets {"ev":"auth","need":true} instead.
  esp_err_t ws_handler(httpd_req_t *req)
  {
    int const fd = httpd_req_to_sockfd(req);
    if (req->method == HTTP_GET)   // the handshake
    {
      if (!origin_ok(req)) return ESP_FAIL;   // drops the link
      ws_add(fd, via_own_network(fd));
      return ESP_OK;
    }
    httpd_ws_frame_t f = {};
    esp_err_t e = httpd_ws_recv_frame(req, &f, 0);
    if (e != ESP_OK) return e;
    if (f.len > FRAME_MAX) return ESP_FAIL;   // drops the link
    f.payload = s_frame;
    if (f.len && (e = httpd_ws_recv_frame(req, &f, f.len)) != ESP_OK) return e;
    if (f.type != HTTPD_WS_TYPE_TEXT && f.type != HTTPD_WS_TYPE_BINARY) return ESP_OK;
    int const slot = ws_slot(fd);
    if (slot < 0) return ESP_FAIL;
    size_t len = f.len;
    while (len && (s_frame[len - 1] == '\n' || s_frame[len - 1] == '\r')) len--;
    if ((len == 4 || (len > 4 && s_frame[4] == ' ')) && !memcmp(s_frame, "auth", 4))
    {
      size_t const plen = len > 5 ? len - 5 : 0;
      bool const ok = s_ws_ok[slot] || (plen && plen == strlen(s_pass) && !memcmp(s_frame + 5, s_pass, plen));
      if (!ok && plen) vTaskDelay(pdMS_TO_TICKS(700));   // slows guessing
      s_ws_ok[slot] = ok;
      // own: through the updater's network (the page offers no download from the internet then)
      ws_reply(req, !ok ? "{\"ev\":\"auth\",\"ok\":false}"
                   : via_own_network(fd) ? "{\"ev\":\"auth\",\"ok\":true,\"own\":true}"
                   : "{\"ev\":\"auth\",\"ok\":true,\"own\":false}");
      return ESP_OK;
    }
    if (!s_ws_ok[slot]) { ws_reply(req, "{\"ev\":\"auth\",\"need\":true}"); return ESP_OK; }
    // Waits while loop() works through earlier lines (an upload sends many).
    xStreamBufferSend(s_rx, s_frame, f.len, pdMS_TO_TICKS(3000));
    xStreamBufferSend(s_rx, "\n", 1, pdMS_TO_TICKS(3000));
    return ESP_OK;
  }

  // Server task: the answer lines queued by send_line() to every page, as
  // binary frames (a line may span two frames; the page joins them).
  void drain(void *)
  {
    s_drain_queued = false;
    size_t n;
    while (s_srv && (n = xStreamBufferReceive(s_tx, s_send, sizeof(s_send), 0)) > 0)
    {
      httpd_ws_frame_t f = {};
      f.type    = HTTPD_WS_TYPE_BINARY;
      f.payload = s_send;
      f.len     = n;
      for (int i = 0; i < WS_MAX; i++)
      {
        int const w = s_ws[i];
        if (w < 0) continue;
        if (httpd_ws_get_fd_info(s_srv, w) != HTTPD_WS_CLIENT_WEBSOCKET) { ws_remove(w); continue; }
        if (s_ws_ok[i]) httpd_ws_send_frame_async(s_srv, w, &f);   // the events carry the Wi-Fi password
      }
    }
  }

  // DHCP without the Router option: a phone or computer gets only an address
  // on 192.168.111.0/24, no default route through the updater, so it keeps
  // its own internet (mobile data, another network) for everything else.
  // With a gateway offered, it sends its internet traffic here and has none.
  void no_gateway()
  {
    esp_netif_t *n = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
    if (!n) return;
    dhcps_offer_t off = 0;
    esp_netif_dhcps_stop(n);
    if (esp_netif_dhcps_option(n, ESP_NETIF_OP_SET, ESP_NETIF_ROUTER_SOLICITATION_ADDRESS, &off, sizeof(off)) != ESP_OK)
      emit_error("wifi: DHCP without gateway not set");
    esp_netif_dhcps_start(n);
  }

  void mdns_start()
  {
    MDNS.end();
    if (MDNS.begin(s_host)) MDNS.addService("http", "tcp", 80);
  }

  bool start()
  {
    WiFi.persistent(false);
    WiFi.setAutoReconnect(false);   // sta_task() goes through the saved networks itself
    WiFi.setHostname(s_host);
    IPAddress const ip(WIFI_IP);
    if (!WiFi.mode(WIFI_AP_STA) || !WiFi.softAPConfig(ip, ip, IPAddress(255, 255, 255, 0)) ||
        !WiFi.softAP(s_ssid, s_pass, WIFI_CHANNEL, 0, WIFI_MAX_STA))
    {
      WiFi.mode(WIFI_OFF);
      emit_error("wifi: access point did not start");
      return false;
    }
    // Modem sleep stays on (Arduino's default): with Bluetooth running too the
    // Wi-Fi driver requires it and aborts otherwise (the updater restarts in a loop).
    no_gateway();
    s_run = RUN_START;
    s_sta_ip[0] = 0;
    s_sta_changed = true;
    xStreamBufferReset(s_rx);
    xStreamBufferReset(s_tx);

    httpd_config_t c = HTTPD_DEFAULT_CONFIG();
    c.uri_match_fn     = httpd_uri_match_wildcard;
    c.lru_purge_enable = true;
    c.close_fn         = on_close;
    c.stack_size       = 6144;
    if (httpd_start(&s_srv, &c) != ESP_OK)
    {
      s_srv = nullptr;
      WiFi.softAPdisconnect(true);
      WiFi.mode(WIFI_OFF);
      emit_error("wifi: web server did not start");
      return false;
    }
    httpd_uri_t page = {};
    page.uri = "/";
    page.method = HTTP_GET;
    page.handler = page_get;
    httpd_register_uri_handler(s_srv, &page);
    httpd_uri_t ws = {};
    ws.uri = "/ws";
    ws.method = HTTP_GET;
    ws.handler = ws_handler;
    ws.is_websocket = true;
    httpd_register_uri_handler(s_srv, &ws);
    httpd_uri_t other = {};
    other.uri = "/*";
    other.method = HTTP_GET;
    other.handler = other_get;
    httpd_register_uri_handler(s_srv, &other);
    mdns_start();
    return true;
  }

  void stop()
  {
    if (s_srv)
    {
      httpd_handle_t const srv = s_srv;
      s_srv = nullptr;
      httpd_stop(srv);
    }
    for (int i = 0; i < WS_MAX; i++) { s_ws[i] = -1; s_ws_ok[i] = false; }
    s_clients = 0;
    MDNS.end();
    if (s_scanning) { WiFi.scanDelete(); s_scanning = false; }
    s_run = RUN_START;
    s_sta_ip[0] = 0;
    s_sta_changed = true;
    WiFi.disconnect(false, false);
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);
  }

  // --- Saved networks ---

  void nets_save()
  {
    char key[4] = "n0s";
    for (int i = 0; i < WIFI_NETS_MAX; i++)
    {
      key[1] = (char)('0' + i);
      key[2] = 's';
      if (i < s_net_n) s_prefs.putString(key, s_nets[i].ssid); else s_prefs.remove(key);
      key[2] = 'p';
      if (i < s_net_n) s_prefs.putString(key, s_nets[i].pass); else s_prefs.remove(key);
    }
  }

  void nets_load()
  {
    char key[4] = "n0s";
    s_net_n = 0;
    for (int i = 0; i < WIFI_NETS_MAX; i++)
    {
      key[1] = (char)('0' + i);
      key[2] = 's';
      String const ssid = s_prefs.getString(key, "");
      key[2] = 'p';
      String const pass = s_prefs.getString(key, "");
      if (ssid.isEmpty() || ssid.length() > 32 || pass.length() > 64) continue;
      Net &n = s_nets[s_net_n++];
      strlcpy(n.ssid, ssid.c_str(), sizeof(n.ssid));
      strlcpy(n.pass, pass.c_str(), sizeof(n.pass));
      n.fail = FAIL_NONE;
    }
  }

  // WPA2: 8..63 characters or 64 hex digits; empty: an open network
  bool net_pass_valid(const char *p)
  {
    size_t const n = strlen(p);
    if (n == 0 || (n >= 8 && n <= 63)) return true;
    if (n != 64) return false;
    for (const char *c = p; *c; c++) if (!isxdigit((unsigned char) *c)) return false;
    return true;
  }

  // From the Wi-Fi event task: why an attempt ended (0 = left on purpose, ignored)
  void on_sta_disconnected(arduino_event_id_t, arduino_event_info_t info)
  {
    uint8_t const reason = info.wifi_sta_disconnected.reason;
    if (reason != WIFI_REASON_ASSOC_LEAVE) s_disc = reason ? reason : WIFI_REASON_UNSPECIFIED;
  }

  void sta_try(int i)
  {
    s_run = RUN_TRY;
    s_try = i;
    s_try_ms = millis();
    s_disc = 0;
    WiFi.begin(s_nets[i].ssid, s_nets[i].pass[0] ? s_nets[i].pass : nullptr);
    s_sta_changed = true;
  }

  // A round through the saved networks, from `first`
  void sta_round(int first)
  {
    s_try_left = s_net_n;
    sta_try(first < s_net_n ? first : 0);
  }

  void sta_idle()
  {
    if (s_run == RUN_TRY || s_run == RUN_UP) WiFi.disconnect(false, false);
    s_run = RUN_START;
    s_sta_ip[0] = 0;
    s_sta_changed = true;
  }

  void sta_task()
  {
    if (s_scanning) return;
    if (!s_net_n) { if (s_run != RUN_START) sta_idle(); return; }
    uint32_t const now = millis();
    bool const linked = WiFi.status() == WL_CONNECTED;
    switch (s_run)
    {
      case RUN_START:
        sta_round(0);
        break;
      case RUN_TRY:
      {
        if (linked)
        {
          s_run = RUN_UP;
          s_nets[s_try].fail = FAIL_NONE;
          strlcpy(s_sta_ssid, s_nets[s_try].ssid, sizeof(s_sta_ssid));
          strlcpy(s_sta_ip, WiFi.localIP().toString().c_str(), sizeof(s_sta_ip));
          mdns_start();   // answers on this network too
          configTime(0, 0, "pool.ntp.org", "time.google.com");   // the time for the history
          s_sta_changed = true;
          break;
        }
        uint8_t const reason = s_disc.load();
        if (!reason && now - s_try_ms < STA_TRY_MS) break;
        s_nets[s_try].fail = reason == WIFI_REASON_NO_AP_FOUND ? FAIL_NOTFOUND
                           : (reason == WIFI_REASON_AUTH_FAIL || reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT ||
                              reason == WIFI_REASON_HANDSHAKE_TIMEOUT || reason == WIFI_REASON_AUTH_EXPIRE ||
                              reason == WIFI_REASON_MIC_FAILURE) ? FAIL_AUTH : FAIL_OTHER;
        if (--s_try_left > 0) sta_try((s_try + 1) % s_net_n);
        else
        {
          WiFi.disconnect(false, false);
          s_run = RUN_WAIT;
          s_try_ms = now;
          s_sta_changed = true;
        }
        break;
      }
      case RUN_UP:
        if (!linked) { s_sta_ip[0] = 0; sta_round(s_try); }   // lost: the same network first
        break;
      case RUN_WAIT:
        // Each attempt sweeps the channels and upsets the devices on the
        // updater's own network: none while one is there.
        if (now - s_try_ms > STA_RETRY_MS && WiFi.softAPgetStationNum() == 0) sta_round(0);
        break;
    }
  }

  void json_text(char *out, size_t cap, const char *in)
  {
    size_t n = 0;
    for (; *in && n + 3 < cap; in++)
    {
      unsigned char const c = (unsigned char) *in;
      if (c == '"' || c == '\\') { out[n++] = '\\'; out[n++] = (char) c; }
      else out[n++] = c < 0x20 ? '?' : (char) c;
    }
    out[n] = 0;
  }

  // `wifi scan` done: the networks heard, strongest first, each name once
  void scan_report(int16_t found)
  {
    int idx[SCAN_SHOW];
    int n = 0;
    for (int i = 0; i < found; i++)
    {
      String const ssid = WiFi.SSID(i);
      if (ssid.isEmpty()) continue;   // hidden
      int j = 0;
      while (j < n && WiFi.SSID(idx[j]) != ssid) j++;
      if (j < n) { if (WiFi.RSSI(i) > WiFi.RSSI(idx[j])) idx[j] = i; continue; }
      if (n < SCAN_SHOW) idx[n++] = i;
      else
      {
        int weak = 0;
        for (int k = 1; k < n; k++) if (WiFi.RSSI(idx[k]) < WiFi.RSSI(idx[weak])) weak = k;
        if (WiFi.RSSI(i) > WiFi.RSSI(idx[weak])) idx[weak] = i;
      }
    }
    for (int a = 1; a < n; a++)
      for (int b = a; b > 0 && WiFi.RSSI(idx[b]) > WiFi.RSSI(idx[b - 1]); b--) { int t = idx[b]; idx[b] = idx[b - 1]; idx[b - 1] = t; }
    char ssid[66];
    for (int k = 0; k < n; k++)
    {
      json_text(ssid, sizeof(ssid), WiFi.SSID(idx[k]).c_str());
      wifi_auth_mode_t const enc = WiFi.encryptionType(idx[k]);
      emit("{\"ev\":\"wifi_net\",\"ssid\":\"%s\",\"rssi\":%d,\"ch\":%ld,\"open\":%s,\"ent\":%s}", ssid, (int) WiFi.RSSI(idx[k]),
           (long) WiFi.channel(idx[k]), enc == WIFI_AUTH_OPEN ? "true" : "false", enc == WIFI_AUTH_WPA2_ENTERPRISE ? "true" : "false");
    }
    emit("{\"ev\":\"wifi_scan\",\"state\":\"done\",\"count\":%d}", n);
  }

  void scan_task()
  {
    if (!s_scanning) return;
    int16_t const r = WiFi.scanComplete();
    if (r == WIFI_SCAN_RUNNING) return;
    s_scanning = false;
    if (r < 0) emit("{\"ev\":\"wifi_scan\",\"state\":\"failed\"}");
    else scan_report(r);
    WiFi.scanDelete();
    if (s_run != RUN_UP) s_run = RUN_START;   // try the saved networks again (maybe one was just added)
  }

  bool pass_valid(const char *p)
  {
    size_t const n = p ? strlen(p) : 0;
    if (n < WIFI_PASS_MIN || n > WIFI_PASS_MAX) return false;
    for (const char *c = p; *c; c++)
      if (*c < 0x21 || *c > 0x7E || *c == '"' || *c == '\\') return false;   // no space (command line), JSON-safe
    return true;
  }

  void random_pass(char *out)
  {
    static const char ALPHA[] = "abcdefghijkmnpqrstuvwxyz23456789";   // no l, o, 0, 1
    for (int i = 0; i < PASS_RANDOM_LEN; i++) out[i] = ALPHA[esp_random() % (sizeof(ALPHA) - 1)];
    out[PASS_RANDOM_LEN] = 0;
  }
}

static void restart_ap();

void wifi::begin(const char *ssid)
{
  strlcpy(s_ssid, ssid, sizeof(s_ssid));
  strlcpy(s_host, ssid, sizeof(s_host));
  for (char *c = s_host; *c; c++) *c = (char) tolower((unsigned char) *c);
  s_rx = xStreamBufferCreate(RX_BUFFER, 1);
  s_tx = xStreamBufferCreate(TX_BUFFER, 1);
  s_prefs.begin("ldfuwifi", false);
  uint8_t const m = s_prefs.getUChar("mode", MODE_AUTO);
  s_mode = m <= MODE_OFF ? (Mode) m : MODE_AUTO;
  nets_load();
  WiFi.onEvent(on_sta_disconnected, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  // With a display: a random password, made once and kept (shown there).
  // Without one: LDFU_WIFI_PASS_DEFAULT until a password of one's own is set.
  String const p = s_prefs.getString("pass", "");
  bool const own = s_prefs.getBool("passown", false);
  if (pass_valid(p.c_str()) && (LDFU_HAS_DISPLAY || own)) strlcpy(s_pass, p.c_str(), sizeof(s_pass));
  else if (!LDFU_HAS_DISPLAY) strlcpy(s_pass, LDFU_WIFI_PASS_DEFAULT, sizeof(s_pass));
  else
  {
    random_pass(s_pass);   // Bluetooth is up already: esp_random() is truly random
    s_prefs.putString("pass", s_pass);
  }
  if (s_mode != MODE_OFF) set_active(true);
  display::wifi_changed(false);
}

void wifi::task()
{
  if (!s_up) return;
  // A device on the updater's network or a page open (also through another network)
  if (WiFi.softAPgetStationNum() > 0 || s_clients.load() > 0) s_last_ms = millis();
  if (s_timer && millis() - s_last_ms > IDLE_MS)
  {
    set_active(false);
    display::wifi_changed(false);
    emit_state();
    return;
  }
  scan_task();
  sta_task();
  if (s_sta_changed)
  {
    s_sta_changed = false;
    emit_sta();
  }
}

bool wifi::active()
{
  return s_up;
}

void wifi::set_active(bool on)
{
  if (on)
  {
    s_timer = s_mode != MODE_ON;
    s_last_ms = millis();
    if (!s_up) s_up = start();
  }
  else if (s_up)
  {
    s_up = false;
    stop();
  }
}

wifi::Mode wifi::mode()
{
  return s_mode;
}

void wifi::set_mode(Mode m)
{
  s_mode = m;
  s_prefs.putUChar("mode", m);
  if (m == MODE_ON) set_active(true);
  else if (s_up) { s_timer = true; s_last_ms = millis(); }
}

const char *wifi::mode_name(Mode m)
{
  return m == MODE_ON ? "on" : m == MODE_OFF ? "off" : "auto";
}

bool wifi::parse_mode(const char *text, Mode *out)
{
  if (!text) return false;
  if (!strcmp(text, "auto")) *out = MODE_AUTO;
  else if (!strcmp(text, "on")) *out = MODE_ON;
  else if (!strcmp(text, "off")) *out = MODE_OFF;
  else return false;
  return true;
}

const char *wifi::ssid()
{
  return s_ssid;
}

const char *wifi::password()
{
  return s_pass;
}

bool wifi::set_password(const char *pass)
{
  if (!pass_valid(pass)) return false;
  strlcpy(s_pass, pass, sizeof(s_pass));
  s_prefs.putString("pass", s_pass);
  s_prefs.putBool("passown", true);
  restart_ap();
  return true;
}

void wifi::default_password()
{
  if (LDFU_HAS_DISPLAY) { new_password(); return; }
  s_prefs.remove("pass");
  s_prefs.putBool("passown", false);
  strlcpy(s_pass, LDFU_WIFI_PASS_DEFAULT, sizeof(s_pass));
  restart_ap();
}

bool wifi::password_is_default()
{
  return !LDFU_HAS_DISPLAY && !strcmp(s_pass, LDFU_WIFI_PASS_DEFAULT);
}

// After a password change: the devices on the network have to join again.
static void restart_ap()
{
  if (s_up)
  {
    stop();
    s_up = start();
    s_last_ms = millis();
  }
  display::wifi_changed(true);   // the new password on the screen
}

void wifi::new_password()
{
  char p[PASS_RANDOM_LEN + 1];
  random_pass(p);
  set_password(p);
}

int wifi::stations()
{
  return s_up ? WiFi.softAPgetStationNum() : 0;
}

int wifi::clients()
{
  return s_up ? s_clients.load() : 0;
}

uint32_t wifi::off_in_s()
{
  if (!s_up || !s_timer) return 0;
  uint32_t const idle = stations() > 0 || clients() > 0 ? 0 : millis() - s_last_ms;
  return idle >= IDLE_MS ? 1 : (IDLE_MS - idle + 999) / 1000;
}

const char *wifi::ip()
{
  return "192.168.111.1";
}

void wifi::emit_state()
{
  emit("{\"ev\":\"wifi\",\"on\":%s,\"mode\":\"%s\",\"ssid\":\"%s\",\"pass\":\"%s\",\"ip\":\"%s\","
       "\"stations\":%d,\"clients\":%d,\"off_in\":%lu,\"has_default\":%s,\"default\":%s}",
       s_up ? "true" : "false", mode_name(s_mode), s_ssid, s_pass, ip(), stations(), clients(),
       (unsigned long) off_in_s(), LDFU_HAS_DISPLAY ? "false" : "true", password_is_default() ? "true" : "false");
  emit_sta();
}

wifi::Sta wifi::sta_state()
{
  if (!s_up) return STA_OFF;
  if (!s_net_n) return STA_NONE;
  return s_run == RUN_UP ? STA_UP : s_run == RUN_WAIT ? STA_FAILED : STA_CONNECTING;
}

const char *wifi::sta_ssid()
{
  return sta_state() == STA_UP ? s_sta_ssid : s_run == RUN_TRY && s_try < s_net_n ? s_nets[s_try].ssid : "";
}

const char *wifi::sta_ip()
{
  return sta_state() == STA_UP ? s_sta_ip : "";
}

int wifi::sta_rssi()
{
  return sta_state() == STA_UP ? WiFi.RSSI() : 0;
}

const char *wifi::host()
{
  return s_host;
}

int wifi::net_count()
{
  return s_net_n;
}

const char *wifi::net_ssid(int i)
{
  return i >= 0 && i < s_net_n ? s_nets[i].ssid : "";
}

wifi::NetResult wifi::net_add(const char *ssid, const char *pass)
{
  if (!pass) pass = "";
  size_t const len = ssid ? strlen(ssid) : 0;
  if (len < 1 || len > 32) return NET_BAD_SSID;
  if (!net_pass_valid(pass)) return NET_BAD_PASS;
  int i = 0;
  while (i < s_net_n && strcmp(s_nets[i].ssid, ssid)) i++;
  if (i == s_net_n)
  {
    if (s_net_n >= WIFI_NETS_MAX) return NET_FULL;
    s_net_n++;
  }
  strlcpy(s_nets[i].ssid, ssid, sizeof(s_nets[i].ssid));
  strlcpy(s_nets[i].pass, pass, sizeof(s_nets[i].pass));
  s_nets[i].fail = FAIL_NONE;
  nets_save();
  // Not joined to one yet: this one now (also a new password for the one tried)
  if (s_up && !s_scanning && s_run != RUN_UP) sta_round(i);
  else if (s_up && s_run == RUN_UP && s_try == i) { WiFi.disconnect(false, false); sta_round(i); }
  s_sta_changed = true;
  return NET_OK;
}

bool wifi::net_remove(int i)
{
  if (i < 0 || i >= s_net_n) return false;
  bool const current = s_up && (s_run == RUN_TRY || s_run == RUN_UP) && s_try == i;
  for (int k = i; k + 1 < s_net_n; k++) s_nets[k] = s_nets[k + 1];
  s_net_n--;
  nets_save();
  if (current) sta_idle();                       // the next round starts from task()
  else if (s_try > i) s_try--;
  s_sta_changed = true;
  return true;
}

bool wifi::scan_start()
{
  if (!s_up) return false;
  if (s_scanning) return true;
  if (s_run == RUN_TRY) { WiFi.disconnect(false, false); s_run = RUN_START; }   // a scan and an attempt do not go together
  if (WiFi.scanNetworks(true) == WIFI_SCAN_FAILED) return false;
  s_scanning = true;
  emit("{\"ev\":\"wifi_scan\",\"state\":\"running\"}");
  return true;
}

void wifi::emit_sta()
{
  static const char *const STATE[] = { "off", "none", "connecting", "up", "failed" };
  static const char *const FAIL[] = { "", "notfound", "auth", "other" };
  char nets[3 * 90], ssid[66], cur[66];
  size_t n = 0;
  nets[0] = 0;
  for (int i = 0; i < s_net_n && n < sizeof(nets); i++)
  {
    json_text(ssid, sizeof(ssid), s_nets[i].ssid);
    n += snprintf(nets + n, sizeof(nets) - n, "%s{\"ssid\":\"%s\",\"fail\":\"%s\"}", i ? "," : "", ssid, FAIL[s_nets[i].fail]);
  }
  json_text(cur, sizeof(cur), sta_ssid());
  emit("{\"ev\":\"wifi_sta\",\"state\":\"%s\",\"ssid\":\"%s\",\"ip\":\"%s\",\"rssi\":%d,\"host\":\"%s.local\",\"max\":%d,\"nets\":[%s]}",
       STATE[sta_state()], cur, sta_ip(), sta_rssi(), s_host, WIFI_NETS_MAX, nets);
}

int wifi::read()
{
  uint8_t c;
  return s_rx && xStreamBufferReceive(s_rx, &c, 1, 0) == 1 ? c : -1;
}

// loop() only (the one writer of s_tx); a line that does not fit is dropped.
void wifi::send_line(const char *line)
{
  if (!s_up || !s_srv || s_clients.load() == 0) return;
  size_t const len = strlen(line);
  if (xStreamBufferSpacesAvailable(s_tx) < len + 1) return;
  xStreamBufferSend(s_tx, line, len, 0);
  xStreamBufferSend(s_tx, "\n", 1, 0);
  if (!s_drain_queued.exchange(true) && httpd_queue_work(s_srv, drain, nullptr) != ESP_OK) s_drain_queued = false;
}
