#pragma once
// Wspólna konfiguracja radia ESP-NOW. TEN PLIK MUSI BYĆ IDENTYCZNY w obu projektach.
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "LinkPacket.h"

namespace EspNowRadio {
inline const uint8_t* broadcastAddress() {
  static const uint8_t address[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  return address;
}

inline bool begin(esp_now_recv_cb_t onReceive) {
  WiFi.persistent(false);
  if (!WiFi.mode(WIFI_STA)) return false;
  // Long Range 250 kb/s: tryb Espressif o najlepszej czułości, działa tylko między układami ESP32
  if (esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_LR) != ESP_OK) return false;
  if (esp_wifi_set_channel(Link::CHANNEL, WIFI_SECOND_CHAN_NONE) != ESP_OK) return false;
  esp_wifi_set_max_tx_power(80);  // jednostka 0,25 dBm: 20 dBm = najwyższa moc ESP32
  if (esp_now_init() != ESP_OK) return false;
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, broadcastAddress(), 6);
  peer.channel = Link::CHANNEL;
  peer.ifidx = WIFI_IF_STA;
  if (esp_now_add_peer(&peer) != ESP_OK) return false;
  esp_now_rate_config_t rate = {};
  rate.phymode = WIFI_PHY_MODE_LR;
  rate.rate = WIFI_PHY_RATE_LORA_250K;
  if (esp_now_set_peer_rate_config(broadcastAddress(), &rate) != ESP_OK) return false;
  return esp_now_register_recv_cb(onReceive) == ESP_OK;
}
}  // namespace EspNowRadio
