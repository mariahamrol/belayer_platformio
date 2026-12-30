#pragma once
// Pilnuje równych odstępów 50 ms między próbkami dla modelu: krótkie luki uzupełnia interpolacją,
// przy dłuższych zgłasza zerwanie ciągłości. Bez zależności od Arduino.
#include <stdint.h>
#include <string.h>

class GapFiller {
 public:
  static constexpr int AXES = 8;
  GapFiller(uint32_t periodMs, uint8_t maxGap) : period_(periodMs), maxGap_(maxGap) {}
  void reset() { has_ = false; }
  uint32_t filled() const { return filled_; }
  void clearCount() { filled_ = 0; }

  // sink(const float[8]) dostaje kolejne próbki; onBreak() – ciągłość zerwana, zacznij okno od nowa
  template <typename Sink, typename OnBreak>
  void add(uint32_t tMs, const float x[AXES], Sink sink, OnBreak onBreak) {
    if (has_) {
      // Zaokrąglenie toleruje drobne wahania taktu wspinacza
      uint32_t steps = tMs > last_ ? (tMs - last_ + period_ / 2) / period_ : 1;
      if (steps > static_cast<uint32_t>(maxGap_) + 1) {
        onBreak();
      } else {
        for (uint32_t k = 1; k < steps; k++) {
          float y[AXES];
          const float w = static_cast<float>(k) / steps;
          for (int i = 0; i < AXES; i++) y[i] = prev_[i] + (x[i] - prev_[i]) * w;
          filled_++;
          sink(y);
        }
      }
    }
    sink(x);
    memcpy(prev_, x, sizeof(prev_));
    last_ = tMs;
    has_ = true;
  }

 private:
  uint32_t period_, last_ = 0, filled_ = 0;
  uint8_t maxGap_;
  bool has_ = false;
  float prev_[AXES]{};
};
