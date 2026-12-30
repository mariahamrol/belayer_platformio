#pragma once
#include <stdint.h>
#include "ClimbingEvent.h"

// Co ma być na ekranie. Rysowane są tylko te pola, które się zmieniły.
struct DisplayState {
  enum Screen : uint8_t { RadioError, NoLink, Ready, Taring, Session, Downloading } screen = NoLink;
  bool phone = false;       // telefon połączony
  bool link = false;        // łączność ze wspinaczem
  bool calibrated = false;  // model ma odniesienie
  bool logFull = false;
  ClimbingEvent event = ClimbingEvent::Unknown;
  ClimbingEvent lastEvent = ClimbingEvent::Unknown;
  uint16_t eventCount = 0;
  uint32_t seconds = 0;      // czas sesji
  bool hasForce = false, hasAltitude = false;
  int16_t forceN = 0, altitudeDm = 0;
};

class Display {
 public:
  void begin();
  void show(const DisplayState& s);

 private:
  void field(uint8_t index, int16_t x, int16_t y, int16_t w, int16_t h, uint8_t size, uint16_t color, const char* text);
  static constexpr uint8_t FIELDS = 6;
  char shown_[FIELDS][28]{};
  uint16_t shownColor_[FIELDS]{};
};
