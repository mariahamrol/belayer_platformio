#pragma once
// Środowisko belayer-demo: zastępuje radio i udaje wspinacza, odtwarzając nagrania z test_data.h.
// Na gołym ESP32 pozwala sprawdzić BLE, model, log w pamięci i pobieranie sesji przez aplikację.
// Ten sam interfejs co RadioReceiver, więc reszta programu działa bez zmian.
//
// Scenariusze (Serial Monitor: "s" = lista, "s <nr>" = wybór dla następnej sesji): przejście złożone
// z oznaczonych fragmentów nagrań, z ciągłą wysokością od 0 m; po ostatnim fragmencie sesja kończy się sama.
// Scenariusz "utrata łączności" udaje wspinacza poza zasięgiem: część próbek ginie, część dochodzi z opóźnieniem.
#include <Arduino.h>
#include "PacketReader.h"

class DemoClimber {
 public:
  bool begin();
  bool ready() const { return true; }
  bool poll(RadioMessage& out);
  void maintain() {}
  bool connected() const { return !inGap_; }
  uint32_t offlineMs() const { return inGap_ ? millis() - gapStartMs_ : 0; }
  void sendCommand(uint8_t command);
  // "s" / "s <nr>" z Serial Monitora
  void serialCommand(const String& command);
  void cancelCommand() {}
  int signalDbm() const { return 0; }
  uint8_t receivedPercent() const { return inGap_ ? 0 : 100; }
  bool commandPending() const { return false; }
  uint8_t pendingCommand() const { return 0; }

 private:
  void restart(bool session);
  void fillSample(RadioMessage& out);
  bool nextFrame(const float*& v);
  void beginPart();
  void finishScenario();
  void printScenarios() const;
  uint8_t tag_ = 1, calId_ = 0, endedTag_ = 0;
  bool session_ = false, statusDue_ = true, calDue_ = true;
  bool buttonDown_ = false;
  uint32_t startMs_ = 0, nextSampleMs_ = 0, nextStatusMs_ = 0, buttonMs_ = 0;
  uint32_t seq_ = 0, endedSamples_ = 0;
  bool hasEnded_ = false;
  uint32_t file_ = 0, pos_ = 0;

  // Scenariusz: 0 = wszystkie nagrania w pętli (jak dotąd), inne - patrz SCENARIOS w DemoClimber.cpp
  uint8_t scenario_ = 0, activeScenario_ = 0;
  uint8_t part_ = 0;
  uint32_t partEnd_ = 0;
  float altOffset_ = 0, lastAlt_ = 0;
  bool stopDue_ = false;

  // Utrata łączności: próbki z ostatnich GAP_BUFFER pozycji dochodzą po powrocie (jak bufor wspinacza)
  static constexpr uint16_t GAP_BUFFER = 100;
  bool gapDone_ = false, inGap_ = false;
  uint32_t gapStartMs_ = 0, lostInGap_ = 0;
  Proto::WireSample buffered_[GAP_BUFFER];
  uint16_t bufHead_ = 0, bufCount_ = 0;
};

// "t <plik> <pierwsza_probka>" w Serial Monitorze: model na wybranym oknie nagrania
void runModelTest(const String& command);
