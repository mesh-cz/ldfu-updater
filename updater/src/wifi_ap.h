// LDFU updater: Wi-Fi access point with the updater's own web page: control
// from any phone, tablet or computer with a browser (Android, iOS, Windows,
// macOS, Linux), with nothing to install and without internet; also where Web
// Serial and Web Bluetooth are missing (iPhone, iPad, Safari, Firefox).
//
// The updater opens the network LDFU-XXXX (the Bluetooth name, WPA2) and
// serves its page at http://192.168.111.1. The page talks over a WebSocket (/ws)
// with the same text lines as the USB serial port and Bluetooth: commands
// one per line, answers and events as JSON lines. No DNS server: a phone keeps
// its mobile data for the internet while it is on this network.
//
// Modes (command `wifi mode`, kept across restarts):
//   auto  on for 15 minutes after the start, then off; the button turns it on again (default)
//   on    always on
//   off   off after the start; the button turns it on
// Turned on by the button or `wifi on`, it goes off after 15 minutes with no
// device on the network (mode auto and off). A device on the network keeps it on.
// The password: on boards with a display random (10 characters, made once and
// kept) and shown there with a QR code to join; on boards without one the
// default LDFU_WIFI_PASS_DEFAULT (board.h). `wifi pass` sets one's own (also
// from the page), `wifi pass default` goes back (with a display: a new random one).
//
// Other networks: up to WIFI_NETS_MAX saved networks (a phone's hotspot,
// home Wi-Fi) the updater joins while its own network stays up (`wifi net add`,
// `wifi scan`). There the page is at the address it got or at http://ldfu-xxxx.local
// (mDNS) and asks for the updater's Wi-Fi password first; through the updater's
// own network it does not. With the internet there, the page can also download
// firmware from tools.meshcore.cz. Its own network moves to the channel of the
// one joined.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define WIFI_PASS_MIN 8
#define WIFI_PASS_MAX 63
#define WIFI_NETS_MAX 3

namespace wifi
{
  enum Mode : uint8_t { MODE_AUTO = 0, MODE_ON = 1, MODE_OFF = 2 };
  enum Sta : uint8_t { STA_OFF, STA_NONE, STA_CONNECTING, STA_UP, STA_FAILED };   // another network: Wi-Fi off, none saved, ...
  enum NetResult : uint8_t { NET_OK, NET_BAD_SSID, NET_BAD_PASS, NET_FULL };

  void        begin(const char *ssid);  // reads mode and password; starts the AP unless mode off
  void        task();                   // call from loop(): idle timer
  bool        active();                 // the access point is up
  void        set_active(bool on);      // button or `wifi on|off`; on starts the idle timer (the caller updates the display)
  Mode        mode();
  void        set_mode(Mode m);         // kept; on turns it on, the others keep the current state
  const char *mode_name(Mode m);        // "auto", "on", "off"
  bool        parse_mode(const char *text, Mode *out);
  const char *ssid();
  const char *password();
  bool        set_password(const char *pass);   // 8..63 printable ASCII; restarts the AP when up
  void        new_password();                   // a new random one
  void        default_password();               // back to the default (with a display: a new random one)
  bool        password_is_default();            // a board without a display still has the default
  int         stations();               // devices on the network
  int         clients();                // pages connected (WebSocket)
  uint32_t    off_in_s();               // seconds until the idle timer turns it off, 0: no timer
  const char *ip();                     // "192.168.111.1"
  void        emit_state();             // the "wifi" and "wifi_sta" events

  // Other networks
  Sta         sta_state();
  const char *sta_ssid();               // joined (or being tried), "" if none
  const char *sta_ip();                 // address there, "" if not joined
  int         sta_rssi();
  const char *host();                   // mDNS name without ".local"
  int         net_count();
  const char *net_ssid(int i);
  NetResult   net_add(const char *ssid, const char *pass);   // a saved name gets the new password; pass "" = open
  bool        net_remove(int i);
  bool        scan_start();             // `wifi scan`: "wifi_net" events, then "wifi_scan" done
  void        emit_sta();               // the "wifi_sta" event

  // Links like Bluetooth: bytes of the command lines the pages sent, and one
  // answer line to every page.
  int         read();                   // next byte, -1 if none
  void        send_line(const char *line);
}
