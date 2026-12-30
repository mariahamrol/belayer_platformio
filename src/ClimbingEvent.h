#pragma once
#include <stdint.h>
// Kolejność jak etykiety modelu (model-parameters/model_variables.h) i Proto::Prediction::p
enum class ClimbingEvent : uint8_t { Block = 0, Climbing = 1, Clip = 2, Fall = 3, ShortRope = 4, Unknown = 255 };
constexpr uint8_t EVENT_CLASSES = 5;

// Etykiety w protokole i w danych treningowych
inline const char* eventLabel(ClimbingEvent e) {
  static const char* const labels[EVENT_CLASSES] = {"block", "climbing", "clip", "fall", "shortRope"};
  return static_cast<uint8_t>(e) < EVENT_CLASSES ? labels[static_cast<uint8_t>(e)] : "unknown";
}

// Napisy na ekranie (czcionka bez polskich znaków)
inline const char* eventName(ClimbingEvent e) {
  switch (e) {
    case ClimbingEvent::Climbing: return "WSPINACZKA";
    case ClimbingEvent::Block: return "BLOK LINY";
    case ClimbingEvent::Clip: return "WPINKA";
    case ClimbingEvent::Fall: return "ODPADNIECIE";
    case ClimbingEvent::ShortRope: return "KROTKA LINA";
    default: return "ANALIZA...";
  }
}
