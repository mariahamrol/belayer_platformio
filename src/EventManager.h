#pragma once
// Zamienia kolejne wyniki modelu na zdarzenia z początkiem i końcem. Bez zależności od Arduino.
#include <stdint.h>
#include "ClimbingEvent.h"

struct DetectedEvent {
  uint16_t nr = 0;  // numer w sesji; ta sama wartość przy otwarciu i zamknięciu
  ClimbingEvent type = ClimbingEvent::Unknown;
  uint32_t tStartMs = 0, tEndMs = 0;
  float confidence = 0;  // największa w trakcie zdarzenia
  bool signalled = false;
  bool open = false;
};

struct EventUpdate {
  DetectedEvent changed[2];  // zamknięte i/lub otwarte w tym oknie
  uint8_t count = 0;
  ClimbingEvent sound = ClimbingEvent::Unknown;  // != Unknown: zagraj
};

class EventManager {
 public:
  void reset();
  // Przerwa w danych: ciągłość okien zerwana, ale numeracja zdarzeń zostaje
  EventUpdate interrupt();
  // tEndMs = czas ostatniej próbki okna
  EventUpdate process(const float scores[EVENT_CLASSES], uint32_t tEndMs);
  // Stan do pokazania na ekranie
  ClimbingEvent current() const { return event_.open ? event_.type : display_; }
  float confidence() const { return displayConfidence_; }
  uint16_t eventCount() const { return nextNr_ > 0 ? nextNr_ - 1 : 0; }

 private:
  void close(EventUpdate& out);
  DetectedEvent event_;
  ClimbingEvent candidate_ = ClimbingEvent::Unknown, display_ = ClimbingEvent::Unknown;
  float displayConfidence_ = 0;
  uint8_t streak_ = 0, misses_ = 0;
  uint32_t candidateSinceMs_ = 0, lastSeenMs_ = 0, lastSoundMs_ = 0;
  uint16_t nextNr_ = 1;
};
