#pragma once
// Odbiór ESP-NOW ze wspinacza i sygnał obecności z komendami (opis: include/LinkPacket.h).
#include <Arduino.h>
#include "Config.h"
#include "PacketReader.h"

class RadioReceiver {
 public:
  bool begin();
  bool ready() const { return ready_; }
  // Jeden komunikat na wywołanie. Wołaj w pętli, aż zwróci false.
  bool poll(RadioMessage& out);
  void maintain();  // nadaje sygnał obecności – wołać w loop()
  bool connected() const;
  uint32_t offlineMs() const;

  // Komenda dla wspinacza: powtarzana w sygnale obecności, aż odeśle jej numer
  void sendCommand(uint8_t command);
  void cancelCommand() { command_ = 0; }
  bool commandPending() const { return command_ != 0; }
  uint8_t pendingCommand() const { return command_; }

  int signalDbm() const;
  uint8_t receivedPercent() const { return percent_; }

 private:
  void sendBeacon();
  PacketReader reader_;
  bool ready_ = false;
  uint8_t command_ = 0, commandId_ = 0, climberCmdId_ = 0, percent_ = 0;
  uint32_t nextBeaconMs_ = 0, nextStatsMs_ = 0;
  bool hasPacketNo_ = false;
  uint16_t lastPacketNo_ = 0;
  uint32_t received_ = 0, expected_ = 0;
};
