#pragma once
// Okno próbek i model Edge Impulse. Długość okna bierze się z modelu, więc po jego podmianie
// (katalog lib/ClimbingEvents/src) nie trzeba tu nic zmieniać.
#include <stddef.h>
#include <stdint.h>
#include "ClimbingEvent.h"
#include "model-parameters/model_metadata.h"

class EventDetector {
 public:
  static constexpr size_t AXES = 8;
  static constexpr size_t WINDOW = EI_CLASSIFIER_RAW_SAMPLE_COUNT;
  static constexpr uint32_t WINDOW_MS = WINDOW * EI_CLASSIFIER_INTERVAL_MS;

  // Sprawdza, czy etykiety modelu są w kolejności z ClimbingEvent (po podmianie modelu)
  static bool labelsMatch();
  void reset();
  void addSample(const float sample[AXES]);
  bool shouldClassify() const;
  // Prawdopodobieństwa klas w kolejności ClimbingEvent
  bool classify(float scores[EVENT_CLASSES], uint32_t& durationMs);

 private:
  float ring_[WINDOW][AXES]{};
  float linear_[WINDOW * AXES]{};
  size_t next_ = 0, count_ = 0;
  uint32_t samplesSinceInference_ = 0;
  static EventDetector* active_;
  static int getData(size_t offset, size_t length, float* out);
};
