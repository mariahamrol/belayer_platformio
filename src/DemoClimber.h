#pragma once
// Środowisko belayer-demo: zastępuje radio i udaje wspinacza, odtwarzając nagrania z test_data.h.
// Na gołym ESP32 pozwala sprawdzić BLE, model, log w pamięci i pobieranie sesji przez aplikację.
// Ten sam interfejs co RadioReceiver, więc reszta programu działa bez zmian.
#include <Arduino.h>
#include "PacketReader.h"

class DemoClimber {
 public:
  bool begin();
  bool ready() const { return true; }
  bool poll(RadioMessage& out);
  void maintain() {}
  bool connected() const { return true; }
  uint32_t offlineMs() const { return 0; }
  void sendCommand(uint8_t command);
  void cancelCommand() {}
  int signalDbm() const { return 0; }
  uint8_t receivedPercent() const { return 100; }
  bool commandPending() const { return false; }
  uint8_t pendingCommand() const { return 0; }

 private:
  void restart(bool session);
  void fillSample(RadioMessage& out);
  uint8_t tag_ = 1, calId_ = 0, endedTag_ = 0;
  bool session_ = false, statusDue_ = true, calDue_ = true;
  bool buttonDown_ = false;
  uint32_t startMs_ = 0, nextSampleMs_ = 0, nextStatusMs_ = 0, buttonMs_ = 0;
  uint32_t seq_ = 0, endedSamples_ = 0;
  bool hasEnded_ = false;
  uint32_t file_ = 0, pos_ = 0;
};

// "t <plik> <pierwsza_probka>" w Serial Monitorze: model na wybranym oknie nagrania
void runModelTest(const String& command);
