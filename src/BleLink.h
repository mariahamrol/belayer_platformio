#pragma once
// Łącze BLE z aplikacją: jedna charakterystyka (NOTIFY do telefonu, WRITE z telefonu).
// Komendy przychodzą w wątku BLE – tu są tylko kolejkowane, a obsługuje je loop().
#include <Arduino.h>

struct BleCommand {
  enum Type : uint8_t { None, Start, Stop, Tare, Info, Time, List, Get, Done, Rate, Sync, GetSummary, Delete, Mode } type = None;
  uint32_t uid = 0;    // GET, GETSUM, DONE, DEL
  bool dev = false;    // MODE: true = deweloperski (surowe dane), false = zwykły
  uint32_t from = 0;   // GET: pierwsza potrzebna próbka
  int64_t unixMs = 0;  // TIME
};

class BleLink {
 public:
  void begin(const char* name);
  bool connected() const;
  bool take(BleCommand& out);
  void sendText(const String& text);
  void sendFrame(const uint8_t* data, size_t len);
  // Wznawia rozgłaszanie po rozłączeniu, bez wstrzymywania pętli – wywoływać w loop()
  void maintain();
};
