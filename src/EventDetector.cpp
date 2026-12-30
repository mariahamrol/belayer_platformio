#include "EventDetector.h"
#include <Arduino.h>
#include <string.h>
// Makra Arduino, które kolidują z SDK (to samo robi plik *_inferencing*.h z Edge Impulse).
// SDK dołączamy wprost, bo nazwa tamtego pliku zmienia się z każdym modelem.
#undef min
#undef max
#undef round
#undef DEFAULT
#undef A0
#undef A1
#undef A2
#include "edge-impulse-sdk/classifier/ei_run_classifier.h"
#include "Config.h"

static_assert(EI_CLASSIFIER_RAW_SAMPLES_PER_FRAME == EventDetector::AXES, "Nieprawidlowa liczba kanalow");
static_assert(EI_CLASSIFIER_INTERVAL_MS == 50, "Model wymaga 20 Hz");
static_assert(EI_CLASSIFIER_LABEL_COUNT == EVENT_CLASSES, "Model ma inna liczbe klas");

EventDetector* EventDetector::active_ = nullptr;

bool EventDetector::labelsMatch() {
  for (uint8_t i = 0; i < EVENT_CLASSES; i++)
    if (strcmp(ei_classifier_inferencing_categories[i], eventLabel(static_cast<ClimbingEvent>(i))) != 0) return false;
  return true;
}

void EventDetector::reset() { next_ = count_ = 0; samplesSinceInference_ = 0; }

void EventDetector::addSample(const float sample[AXES]) {
  memcpy(ring_[next_], sample, AXES * sizeof(float));
  next_ = (next_ + 1) % WINDOW;
  if (count_ < WINDOW) ++count_;
  ++samplesSinceInference_;
}

bool EventDetector::shouldClassify() const {
  return count_ == WINDOW && samplesSinceInference_ >= Config::AI_STEP_SAMPLES;
}

int EventDetector::getData(size_t offset, size_t length, float* out) {
  if (!active_ || offset + length > WINDOW * AXES) return -1;
  memcpy(out, active_->linear_ + offset, length * sizeof(float));
  return 0;
}

bool EventDetector::classify(float scores[EVENT_CLASSES], uint32_t& durationMs) {
  if (!shouldClassify()) return false;
  samplesSinceInference_ = 0;
  // Po pierwszym zapełnieniu bufora next_ wskazuje najstarszą próbkę
  for (size_t i = 0; i < WINDOW; i++) memcpy(linear_ + i * AXES, ring_[(next_ + i) % WINDOW], AXES * sizeof(float));
  active_ = this;
  signal_t signal{};
  signal.total_length = WINDOW * AXES;
  signal.get_data = &EventDetector::getData;
  ei_impulse_result_t result{};
  uint32_t started = millis();
  EI_IMPULSE_ERROR err = run_classifier(&signal, &result, false);
  durationMs = millis() - started;
  active_ = nullptr;
  if (err != EI_IMPULSE_OK) {
    Serial.printf("Blad modelu: %d\n", int(err));
    return false;
  }
  for (uint8_t i = 0; i < EVENT_CLASSES; i++) scores[i] = result.classification[i].value;
  return true;
}
