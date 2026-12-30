#include "EventManager.h"
#include "EventDetector.h"
#include "EventRules.h"

namespace {
// Czas zdarzenia liczymy od środka pierwszego okna do środka ostatniego.
constexpr uint32_t HALF_WINDOW_MS = EventDetector::WINDOW_MS / 2;
uint32_t center(uint32_t tEndMs) { return tEndMs > HALF_WINDOW_MS ? tEndMs - HALF_WINDOW_MS : 0; }
const EventRule& rule(ClimbingEvent e) { return EVENT_RULES[static_cast<uint8_t>(e)]; }
}  // namespace

void EventManager::reset() { *this = EventManager(); }

void EventManager::close(EventUpdate& out) {
  if (!event_.open) return;
  event_.open = false;
  event_.tEndMs = lastSeenMs_;
  out.changed[out.count++] = event_;
  misses_ = 0;
}

EventUpdate EventManager::interrupt() {
  EventUpdate out;
  close(out);
  candidate_ = display_ = ClimbingEvent::Unknown;
  displayConfidence_ = 0;
  streak_ = 0;
  return out;
}

EventUpdate EventManager::process(const float scores[EVENT_CLASSES], uint32_t tEndMs) {
  EventUpdate out;
  uint8_t best = 0;
  for (uint8_t i = 1; i < EVENT_CLASSES; i++)
    if (scores[i] > scores[best]) best = i;
  ClimbingEvent seen = static_cast<ClimbingEvent>(best);
  const float score = scores[best];
  if (score < rule(seen).threshold) seen = ClimbingEvent::Unknown;

  const uint32_t t = center(tEndMs);
  if (seen != ClimbingEvent::Unknown && seen == candidate_) {
    if (streak_ < 255) streak_++;
  } else {
    candidate_ = seen;
    streak_ = seen == ClimbingEvent::Unknown ? 0 : 1;
    candidateSinceMs_ = t;
  }
  display_ = seen == ClimbingEvent::Climbing ? seen : ClimbingEvent::Unknown;
  displayConfidence_ = score;

  // Trwające zdarzenie
  if (event_.open) {
    if (seen == event_.type) {
      lastSeenMs_ = t;
      misses_ = 0;
      if (score > event_.confidence) event_.confidence = score;
    } else if (++misses_ >= EVENT_RELEASE_WINDOWS) {
      close(out);
    }
  }

  // Nowe zdarzenie
  const bool isEvent = seen != ClimbingEvent::Unknown && seen != ClimbingEvent::Climbing;
  if (isEvent && streak_ >= rule(seen).confirm && !(event_.open && event_.type == seen)) {
    close(out);
    if (event_.type == seen && event_.nr != 0 && candidateSinceMs_ - event_.tEndMs <= EVENT_MERGE_MS) {
      event_.open = true;  // to samo zdarzenie po krótkiej przerwie – bez ponownego dźwięku
      if (score > event_.confidence) event_.confidence = score;
    } else {
      event_ = DetectedEvent();
      event_.nr = nextNr_++;
      event_.type = seen;
      event_.tStartMs = candidateSinceMs_;
      event_.confidence = score;
      event_.open = true;
    }
    lastSeenMs_ = t;
    misses_ = 0;
    if (rule(seen).sound && !event_.signalled) {
      event_.signalled = true;
      lastSoundMs_ = tEndMs;
      out.sound = seen;
    }
    out.changed[out.count++] = event_;
  } else if (event_.open && seen == event_.type && rule(seen).sound && rule(seen).repeatMs > 0 &&
             event_.signalled && tEndMs - lastSoundMs_ >= rule(seen).repeatMs) {
    lastSoundMs_ = tEndMs;
    out.sound = seen;
  }
  return out;
}
