#include "ble.h"
#include "util.h"

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <esp_mac.h>
#include <freertos/stream_buffer.h>

#define RX_BUFFER        4096
#define PAIR_TIMEOUT_MS  90000u   // a link that is not paired by then is dropped
#define NOTIFY_MAX       244      // payload per notification, at most

namespace
{
  NimBLEServer         *s_server;
  NimBLECharacteristic *s_tx;
  StreamBufferHandle_t  s_rx;
  char                  s_name[16];

  // Written by the NimBLE host task, read by loop().
  volatile uint16_t s_conn = BLE_HS_CONN_HANDLE_NONE;
  volatile uint16_t s_mtu  = 23;
  volatile uint32_t s_conn_ms;
  volatile bool     s_auth;
  volatile bool     s_sub;
  volatile bool     s_pairing;
  volatile uint32_t s_pin;        // passkey of the current link
  volatile bool     s_pin_new;    // passkey not yet reported on USB
  volatile int8_t   s_event;      // 1 paired, 2 pairing failed, 3 disconnected, 4 pairing started
  volatile uint32_t s_fail_ms;    // when pairing failed last (0: not since the last link came up)
  volatile uint32_t s_fixed_pin;  // 0: random passkey per link, shown on the display

  class ServerCb : public NimBLEServerCallbacks
  {
    void onConnect(NimBLEServer *, NimBLEConnInfo &ci) override
    {
      s_conn    = ci.getConnHandle();
      s_mtu     = ci.getMTU();
      s_conn_ms = millis();
      s_auth    = false;
      s_sub     = false;
      s_pairing = false;
      s_fail_ms = 0;
      // One passkey for the whole link: a retried pairing shows the same one.
      s_pin = s_fixed_pin ? s_fixed_pin : esp_random() % 1000000u;
      // No security request here: the browser pairs when its first write to
      // RX needs it. A request of our own can make the operating system start
      // a second pairing next to the browser's, and then both fail.
    }

    void onDisconnect(NimBLEServer *, NimBLEConnInfo &, int) override
    {
      s_conn    = BLE_HS_CONN_HANDLE_NONE;
      s_auth    = false;
      s_sub     = false;
      s_pairing = false;
      s_event   = 3;
    }

    void onMTUChange(uint16_t mtu, NimBLEConnInfo &) override
    {
      s_mtu = mtu;
    }

    uint32_t onPassKeyDisplay() override
    {
      s_pairing = true;
      s_pin_new = true;
      s_event   = 4;
      return s_pin;
    }

    // A failed pairing keeps the link: the browser may try again (with the
    // same passkey) until PAIR_TIMEOUT_MS.
    void onAuthenticationComplete(NimBLEConnInfo &ci) override
    {
      s_pairing = false;
      s_auth = ci.isEncrypted() && ci.isAuthenticated();
      s_event = s_auth ? 1 : 2;
      if (!s_auth) s_fail_ms = millis() | 1u;
    }
  };

  class RxCb : public NimBLECharacteristicCallbacks
  {
    void onWrite(NimBLECharacteristic *c, NimBLEConnInfo &ci) override
    {
      if (!ci.isAuthenticated()) return;
      NimBLEAttValue const v = c->getValue();
      xStreamBufferSend(s_rx, v.data(), v.size(), 0);
    }
  };

  class TxCb : public NimBLECharacteristicCallbacks
  {
    void onSubscribe(NimBLECharacteristic *, NimBLEConnInfo &, uint16_t sub) override
    {
      s_sub = (sub & 1) != 0;
    }
  };

  ServerCb s_server_cb;
  RxCb     s_rx_cb;
  TxCb     s_tx_cb;
}

// Notifies one line on TX; `any` also before pairing (pairing state only).
static void notify_line(const char *line, bool any);

void ble::begin(uint32_t fixed_pin)
{
  s_fixed_pin = fixed_pin;
  uint8_t mac[6] = {};
  esp_read_mac(mac, ESP_MAC_BT);
  snprintf(s_name, sizeof(s_name), "LDFU-%02X%02X", mac[4], mac[5]);
  s_rx = xStreamBufferCreate(RX_BUFFER, 1);

  NimBLEDevice::init(s_name);
  NimBLEDevice::setPower(9);
  NimBLEDevice::setMTU(247);
  NimBLEDevice::setSecurityAuth(true, true, true);      // bonding, MITM, LE Secure Connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);

  s_server = NimBLEDevice::createServer();
  s_server->setCallbacks(&s_server_cb, false);
  s_server->advertiseOnDisconnect(true);

  NimBLEService *svc = s_server->createService(LDFU_BLE_SERVICE_UUID);
  NimBLECharacteristic *rx = svc->createCharacteristic(
      LDFU_BLE_RX_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_ENC | NIMBLE_PROPERTY::WRITE_AUTHEN, 512);
  rx->setCallbacks(&s_rx_cb);
  s_tx = svc->createCharacteristic(LDFU_BLE_TX_UUID, NIMBLE_PROPERTY::NOTIFY, NOTIFY_MAX);
  s_tx->setCallbacks(&s_tx_cb);

  NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
  NimBLEAdvertisementData ad;
  ad.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  ad.addServiceUUID(LDFU_BLE_SERVICE_UUID);
  NimBLEAdvertisementData sr;
  sr.setName(s_name);
  adv->enableScanResponse(true);
  adv->setAdvertisementData(ad);
  adv->setScanResponseData(sr);
  adv->start();
}

void ble::task()
{
  uint16_t const conn = s_conn;
  if (conn != BLE_HS_CONN_HANDLE_NONE && !s_auth && millis() - s_conn_ms > PAIR_TIMEOUT_MS)
  {
    s_conn_ms = millis();
    s_server->disconnect(conn);
  }

  if (s_pin_new)
  {
    s_pin_new = false;
    emit("{\"ev\":\"pin\",\"pin\":\"%06lu\"}", (unsigned long) s_pin);
  }
  int8_t const ev = s_event;
  if (ev)
  {
    s_event = 0;
    const char *line = ev == 1 ? "{\"ev\":\"ble\",\"state\":\"paired\"}"
                     : ev == 2 ? "{\"ev\":\"ble\",\"state\":\"pairing failed\"}"
                     : ev == 4 ? "{\"ev\":\"ble\",\"state\":\"pairing\"}"
                     : "{\"ev\":\"ble\",\"state\":\"disconnected\"}";
    emit("%s", line);
    // The page on the link waits for its first answer until pairing ends:
    // tell it the state already before pairing (never the passkey).
    if (!s_auth && ev != 3) notify_line(line, true);
  }
}

const char *ble::name()
{
  return s_name;
}

bool ble::connected()
{
  return s_conn != BLE_HS_CONN_HANDLE_NONE && s_auth;
}

int ble::read()
{
  uint8_t c;
  return s_rx && xStreamBufferReceive(s_rx, &c, 1, 0) == 1 ? c : -1;
}

void ble::send_line(const char *line)
{
  notify_line(line, false);
}

static void notify_line(const char *line, bool any)
{
  uint16_t const conn = s_conn;
  if (conn == BLE_HS_CONN_HANDLE_NONE || !(s_auth || any) || !s_sub) return;

  size_t const len = strlen(line);
  size_t const total = len + 1;   // with the line end
  size_t chunk = s_mtu > 3 ? s_mtu - 3u : 20u;
  if (chunk > NOTIFY_MAX) chunk = NOTIFY_MAX;

  uint8_t buf[NOTIFY_MAX];
  for (size_t off = 0; off < total; off += chunk)
  {
    size_t const n = total - off < chunk ? total - off : chunk;
    for (size_t i = 0; i < n; i++) buf[i] = off + i < len ? (uint8_t) line[off + i] : '\n';
    // Retry while the stack has no buffer for the notification.
    bool sent = false;
    for (int i = 0; i < 50 && !sent && s_conn == conn; i++)
    {
      sent = s_tx->notify(buf, n, conn);
      if (!sent) delay(4);
    }
    if (!sent) return;
  }
}

uint32_t ble::pairing_failed_ms()
{
  return s_fail_ms;   // kept after the link drops, cleared by the next link
}

uint32_t ble::fixed_pin()
{
  return s_fixed_pin;
}

void ble::set_fixed_pin(uint32_t pin)
{
  if (s_fixed_pin) s_fixed_pin = pin;   // the next link uses it; bonded devices stay paired
}

bool ble::pairing(uint32_t *pin)
{
  if (!s_pairing || s_conn == BLE_HS_CONN_HANDLE_NONE) return false;
  *pin = s_pin;
  return true;
}

void ble::forget()
{
  if (s_conn != BLE_HS_CONN_HANDLE_NONE) s_server->disconnect(s_conn);
  NimBLEDevice::deleteAllBonds();
}

int ble::bonds()
{
  return NimBLEDevice::getNumBonds();
}
