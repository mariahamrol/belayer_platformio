#include "RadioReceiver.h"
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include "EspNowRadio.h"

namespace {
struct RawPacket {
  uint8_t data[Link::MAX_PACKET];
};
// Tylko na czas zapisu do flash albo liczenia modelu (0,2 s). Pełny bufor traci najstarsze pakiety.
constexpr uint8_t BUFFER_PACKETS = 4;
QueueHandle_t packets = nullptr;
volatile bool everReceived = false;
volatile uint32_t lastPacketMs = 0;
volatile int lastRssi = 0;

// Wątek Wi-Fi
void onReceive(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
  if (len <= 0 || !PacketReader::valid(data, len)) return;
  RawPacket p;
  memcpy(p.data, data, len);
  if (uxQueueSpacesAvailable(packets) == 0) {
    RawPacket oldest;
    xQueueReceive(packets, &oldest, 0);
  }
  xQueueSend(packets, &p, 0);
  lastRssi = info->rx_ctrl->rssi;
  lastPacketMs = millis();
  everReceived = true;
}
}  // namespace

bool RadioReceiver::begin() {
  // Moduł nRF24, jeśli jest jeszcze podłączony, ma milczeć (CSN ustawia main.cpp)
  pinMode(Config::NRF_CE, OUTPUT);
  digitalWrite(Config::NRF_CE, LOW);
  lastPacketMs = millis();
  packets = xQueueCreate(BUFFER_PACKETS, sizeof(RawPacket));
  ready_ = packets && EspNowRadio::begin(onReceive);
  Serial.printf("[RADIO] ESP-NOW: %s\n", ready_ ? "OK" : "BLAD");
  return ready_;
}

bool RadioReceiver::poll(RadioMessage& out) {
  if (!ready_) return false;
  if (!reader_.next(out)) {
    RawPacket p;
    if (xQueueReceive(packets, &p, 0) != pdTRUE) return false;
    Link::PacketHeader h;
    memcpy(&h, p.data, sizeof(h));
    const uint16_t step = h.packet - lastPacketNo_;
    // Duży skok = długa przerwa albo restart wspinacza, nie straty w bieżącej łączności
    expected_ += hasPacketNo_ && step > 0 && step < 200 ? step : 1;
    received_++;
    hasPacketNo_ = true;
    lastPacketNo_ = h.packet;
    reader_.load(p.data);
    if (!reader_.next(out)) return false;
  }
  if (out.type == RadioMessage::Status) {
    climberCmdId_ = out.status.lastCmdId;
    if (command_ != 0 && climberCmdId_ == commandId_) command_ = 0;
  }
  return true;
}

void RadioReceiver::sendBeacon() {
  Link::Beacon b = {Link::BEACON_MAGIC, Link::VERSION, Link::NETWORK, command_ != 0 ? commandId_ : uint8_t(0), command_,
                    static_cast<int8_t>(lastRssi), percent_};
  esp_now_send(EspNowRadio::broadcastAddress(), reinterpret_cast<const uint8_t*>(&b), sizeof(b));
}

void RadioReceiver::maintain() {
  if (!ready_) return;
  const uint32_t now = millis();
  if (static_cast<int32_t>(now - nextStatsMs_) >= 0) {
    nextStatsMs_ = now + 2000;
    percent_ = expected_ > 0 ? static_cast<uint8_t>(100 * received_ / expected_) : 0;
    received_ = expected_ = 0;
  }
  if (static_cast<int32_t>(now - nextBeaconMs_) < 0) return;
  nextBeaconMs_ = now + (command_ != 0 ? Config::BEACON_COMMAND_INTERVAL_MS : Config::BEACON_INTERVAL_MS);
  sendBeacon();
}

bool RadioReceiver::connected() const { return everReceived && offlineMs() < Config::CONNECTION_TIMEOUT_MS; }

uint32_t RadioReceiver::offlineMs() const {
  // Najpierw znacznik: wątek Wi-Fi może go odświeżyć między odczytami
  const uint32_t last = lastPacketMs;
  return millis() - last;
}

int RadioReceiver::signalDbm() const { return lastRssi; }

void RadioReceiver::sendCommand(uint8_t command) {
  // Numer inny niż ostatni wykonany przez wspinacza i inny niż poprzednio wysłany
  uint8_t id = climberCmdId_ + 1;
  if (id == commandId_) id++;
  if (id == 0) id = 1;
  commandId_ = id;
  command_ = command;
  nextBeaconMs_ = millis();  // bez czekania na kolejny termin
}
