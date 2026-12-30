#pragma once
// Parametry przejścia liczone na bieżąco z danych wspinacza (wymagania W1–W4,
// dokument „RopeSync-firmware-asekurujacy-wymagania”). W zwykłym trybie urządzenie nie zapisuje
// surowych próbek – zapisuje tylko to, co policzy tutaj: zdarzenia z parametrami, podsumowanie
// sesji i profil wysokości 1 Hz. Te same reguły ma aplikacja (lib/recording/heightline.ts,
// HEIGHTLINE_RULES), więc wynik z urządzenia i z próbek w telefonie jest porównywalny.
// Bez zależności od Arduino (test/host).
//
// Strumienie:
//  - surowe próbki (wysokość z barometru, siła z tensometru) przychodzą na bieżąco,
//  - wysokość wygładzona (średnia krocząca 1 s, wyśrodkowana) powstaje z opóźnieniem 0,5 s,
//  - zdarzenia z modelu przychodzą z opóźnieniem ok. 1,5–2 s (środek okna modelu), dlatego
//    ostatnie ~13 s danych jest trzymane w pierścieniu i przeglądane przy otwarciu zdarzenia.
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "ClimbingEvent.h"
#include "EventManager.h"

namespace Stats {
constexpr int16_t NO_CM = INT16_MIN;     // brak wysokości (np. bez barometru)
constexpr uint16_t NO_FORCE = 0xFFFF;    // brak siły (np. bez tensometru)

constexpr uint32_t SMOOTH_WINDOW_MS = 1000;
constexpr uint32_t HEIGHT_BEFORE_MS = 500;
constexpr uint32_t FALL_FORCE_TAIL_MS = 1000;
constexpr uint32_t FALL_DISTANCE_TAIL_MS = 2000;
constexpr uint32_t PROFILE_STEP_MS = 1000;
// Zdarzenie zamknięte czeka tyle na ewentualne wznowienie (EventManager łączy przerwy < 1,5 s)
constexpr uint32_t FINALIZE_DELAY_MS = 1500;

#pragma pack(push, 1)
// Zdarzenie z parametrami – rekord logu ('V') i źródło komunikatu EV
struct EventParams {
  uint16_t nr;
  uint8_t type;  // ClimbingEvent
  uint32_t tStartMs, tEndMs;
  int16_t heightCm;        // wysokość tuż przed zdarzeniem (mediana surowych odczytów z 0,5 s)
  uint16_t peakForceN;     // maks. siła w zdarzeniu (odpadnięcie: + 1 s)
  int16_t fallDistanceCm;  // tylko fall: wysokość przed - minimum wysokości wygładzonej do końca + 2 s
  uint8_t confidence;      // 0..100
  uint8_t signalled;
};
#pragma pack(pop)

struct Summary {
  int16_t maxHeightCm = NO_CM;  // długość drogi / stanowisko (start = 0 m)
  uint32_t maxHeightTMs = 0;
  int16_t minHeightCm = NO_CM;
  uint16_t maxForceN = NO_FORCE;
  uint32_t maxForceTMs = 0;
  uint16_t counts[EVENT_CLASSES] = {0};  // liczba zdarzeń według typu (ClimbingEvent)
  uint16_t events = 0;
};

inline int16_t toCm(float m) {
  float v = roundf(m * 100.0f);
  if (v > 32767.0f) v = 32767.0f;
  if (v < -32767.0f) v = -32767.0f;
  return static_cast<int16_t>(v);
}
inline uint16_t toNewtons(float n) {
  if (!(n > 0)) return 0;
  return n >= 65534.0f ? 65534 : static_cast<uint16_t>(lroundf(n));
}

class SessionStats {
 public:
  static constexpr int RING = 260;  // 13 s przy 20 Hz
  static constexpr int MAX_PENDING = 4;

  void reset() { *this = SessionStats(); }

  // Próbka w czasie rzeczywistym; brak czujnika = has* false
  void addSample(uint32_t tMs, bool hasAlt, float altM, bool hasForce, float forceN) {
    Entry& e = ring_[head_];
    e = Entry();
    e.t = tMs;
    e.hasAlt = hasAlt && isfinite(altM);
    e.alt = altM;
    e.hasForce = hasForce && isfinite(forceN);
    e.force = forceN;
    head_ = (head_ + 1) % RING;
    if (size_ < RING) size_++;
    lastT_ = tMs;
    hasData_ = true;

    if (e.hasForce) {
      if (summary_.maxForceN == NO_FORCE || toNewtons(e.force) > summary_.maxForceN) {
        summary_.maxForceN = toNewtons(e.force);
        summary_.maxForceTMs = tMs;
      }
      for (Pending& p : pending_)
        if (p.used && tMs >= p.ev.tStartMs && (!p.closed || tMs <= p.ev.tEndMs + forceTail(p))) p.addForce(e.force);
    }
    // Wysokość wygładzona dla próbek starszych o pół okna
    emitSmoothed(tMs > SMOOTH_WINDOW_MS / 2 ? tMs - SMOOTH_WINDOW_MS / 2 : 0);
    finalizeReady(false);
  }

  void eventOpened(const DetectedEvent& d) {
    if (!isTracked(d.type)) return;
    Pending* p = find(d.nr);
    if (p) {  // to samo zdarzenie wznowione po krótkiej przerwie
      p->closed = false;
      p->ev.confidence = percent(d.confidence);
      return;
    }
    p = freeSlot();
    p->used = true;
    p->closed = false;
    p->ev = Stats::EventParams();
    p->ev.nr = d.nr;
    p->ev.type = static_cast<uint8_t>(d.type);
    p->ev.tStartMs = d.tStartMs;
    p->ev.confidence = percent(d.confidence);
    p->ev.signalled = d.signalled;
    p->peak = NAN;
    p->lowest = NAN;
    p->height = heightBefore(d.tStartMs);
    // Dane od początku zdarzenia już są w pierścieniu (model zgłasza je z opóźnieniem)
    for (int i = 0; i < size_; i++) {
      const Entry& e = at(i);
      if (e.t < d.tStartMs) continue;
      if (e.hasForce) p->addForce(e.force);
      if (e.hasSmooth) p->addLowest(e.smooth);
    }
  }

  void eventClosed(const DetectedEvent& d) {
    if (!isTracked(d.type)) return;
    Pending* p = find(d.nr);
    if (!p) {  // zamknięcie bez otwarcia (np. po restarcie) – otwieramy wstecznie
      eventOpened(d);
      p = find(d.nr);
      if (!p) return;
    }
    p->closed = true;
    p->ev.tEndMs = d.tEndMs > p->ev.tStartMs ? d.tEndMs : p->ev.tStartMs;
    p->ev.signalled = d.signalled;
    const uint8_t c = percent(d.confidence);
    if (c > p->ev.confidence) p->ev.confidence = c;
  }

  // Koniec sesji: domyka trwające zdarzenia (koniec = ostatnia próbka) i wylicza resztę
  void finish() {
    // Ogon wygładzania: ostatnie pół sekundy
    emitSmoothed(lastT_ + SMOOTH_WINDOW_MS);
    for (Pending& p : pending_) {
      if (!p.used) continue;
      if (!p.closed) {
        p.closed = true;
        p.ev.tEndMs = lastT_ > p.ev.tStartMs ? lastT_ : p.ev.tStartMs;
      }
    }
    finalizeReady(true);
    flushProfile();
  }

  // Gotowe zdarzenia do zapisu (kolejność zakończenia)
  bool takeEvent(EventParams& out) {
    if (readyCount_ == 0) return false;
    out = ready_[0];
    memmove(ready_, ready_ + 1, (readyCount_ - 1) * sizeof(EventParams));
    readyCount_--;
    return true;
  }

  // Kolejny punkt profilu 1 Hz: sekunda od startu i wysokość [cm]
  bool takeProfile(uint16_t& second, int16_t& heightCm) {
    if (profileCount_ == 0) return false;
    second = profile_[0].second;
    heightCm = profile_[0].cm;
    memmove(profile_, profile_ + 1, (profileCount_ - 1) * sizeof(ProfilePoint));
    profileCount_--;
    return true;
  }

  const Summary& summary() const { return summary_; }

 private:
  struct Entry {
    uint32_t t = 0;
    float alt = 0, force = 0, smooth = 0;
    bool hasAlt = false, hasForce = false, hasSmooth = false, smoothDone = false;
  };
  struct Pending {
    bool used = false, closed = false;
    EventParams ev{};
    float height = NAN, peak = NAN, lowest = NAN;
    void addForce(float f) { if (!(peak >= f)) peak = f; }
    void addLowest(float h) { if (!(lowest <= h)) lowest = h; }
  };
  struct ProfilePoint {
    uint16_t second;
    int16_t cm;
  };

  static bool isTracked(ClimbingEvent t) { return t != ClimbingEvent::Climbing && t != ClimbingEvent::Unknown; }
  static uint8_t percent(float c) { return static_cast<uint8_t>(c <= 0 ? 0 : c >= 1 ? 100 : c * 100 + 0.5f); }
  static uint32_t forceTail(const Pending& p) {
    return p.ev.type == static_cast<uint8_t>(ClimbingEvent::Fall) ? FALL_FORCE_TAIL_MS : 0;
  }

  // i = 0 najstarszy
  const Entry& at(int i) const { return ring_[(head_ - size_ + i + RING) % RING]; }
  Entry& atMut(int i) { return ring_[(head_ - size_ + i + RING) % RING]; }

  Pending* find(uint16_t nr) {
    for (Pending& p : pending_)
      if (p.used && p.ev.nr == nr) return &p;
    return nullptr;
  }
  Pending* freeSlot() {
    for (Pending& p : pending_)
      if (!p.used) return &p;
    // Brak miejsca (nie powinno się zdarzyć): domykamy najstarsze
    Pending* oldest = &pending_[0];
    for (Pending& p : pending_)
      if (p.ev.tStartMs < oldest->ev.tStartMs) oldest = &p;
    if (!oldest->closed) {
      oldest->closed = true;
      oldest->ev.tEndMs = lastT_;
    }
    finalize(*oldest);
    return oldest;
  }

  // Mediana surowych odczytów z HEIGHT_BEFORE_MS przed startem; inaczej ostatnia znana wysokość
  float heightBefore(uint32_t tStart) const {
    float values[RING];
    int n = 0;
    float lastKnown = NAN;
    for (int i = 0; i < size_; i++) {
      const Entry& e = at(i);
      if (e.t >= tStart) break;
      if (!e.hasAlt) continue;
      lastKnown = e.hasSmooth ? e.smooth : e.alt;
      if (e.t + HEIGHT_BEFORE_MS >= tStart) values[n++] = e.alt;
    }
    if (n == 0) return lastKnown;
    // sortowanie przez wstawianie – najwyżej ~10 wartości
    for (int i = 1; i < n; i++)
      for (int j = i; j > 0 && values[j - 1] > values[j]; j--) {
        float t = values[j]; values[j] = values[j - 1]; values[j - 1] = t;
      }
    return n % 2 ? values[n / 2] : (values[n / 2 - 1] + values[n / 2]) / 2;
  }

  // Wyśrodkowana średnia krocząca dla próbek z t <= upTo, jeszcze niepoliczonych
  void emitSmoothed(uint32_t upTo) {
    for (int i = 0; i < size_; i++) {
      Entry& e = atMut(i);
      if (e.smoothDone) continue;
      if (e.t > upTo) break;
      e.smoothDone = true;
      if (!e.hasAlt) continue;
      float sum = 0;
      int count = 0;
      for (int k = 0; k < size_; k++) {
        const Entry& o = at(k);
        if (o.t + SMOOTH_WINDOW_MS / 2 < e.t) continue;
        if (o.t > e.t + SMOOTH_WINDOW_MS / 2) break;
        if (o.hasAlt) { sum += o.alt; count++; }
      }
      e.smooth = sum / count;
      e.hasSmooth = true;
      onSmoothed(e.t, e.smooth);
    }
  }

  void onSmoothed(uint32_t t, float h) {
    const int16_t cm = toCm(h);
    if (summary_.maxHeightCm == NO_CM || cm > summary_.maxHeightCm) {
      summary_.maxHeightCm = cm;
      summary_.maxHeightTMs = t;
    }
    if (summary_.minHeightCm == NO_CM || cm < summary_.minHeightCm) summary_.minHeightCm = cm;
    for (Pending& p : pending_)
      if (p.used && t >= p.ev.tStartMs && (!p.closed || t <= p.ev.tEndMs + FALL_DISTANCE_TAIL_MS)) p.addLowest(h);
    lastSmoothT_ = t;
    hasSmooth_ = true;

    // Profil 1 Hz: średnia wygładzonej wysokości w każdej sekundzie
    const uint32_t bucket = t / PROFILE_STEP_MS;
    if (bucketCount_ > 0 && bucket != bucket_) flushProfile();
    bucket_ = bucket;
    bucketSum_ += h;
    bucketCount_++;
  }

  void flushProfile() {
    if (bucketCount_ == 0) return;
    if (profileCount_ < static_cast<int>(sizeof(profile_) / sizeof(profile_[0]))) {
      profile_[profileCount_++] = {static_cast<uint16_t>(bucket_ > 65535 ? 65535 : bucket_), toCm(bucketSum_ / bucketCount_)};
    }
    bucketSum_ = 0;
    bucketCount_ = 0;
  }

  void finalizeReady(bool force) {
    for (Pending& p : pending_) {
      if (!p.used || !p.closed) continue;
      const bool fall = p.ev.type == static_cast<uint8_t>(ClimbingEvent::Fall);
      uint32_t wait = FINALIZE_DELAY_MS;
      if (fall && FALL_DISTANCE_TAIL_MS > wait) wait = FALL_DISTANCE_TAIL_MS;
      const bool rawDone = lastT_ >= p.ev.tEndMs + wait;
      const bool smoothDone = !fall || (hasSmooth_ && lastSmoothT_ >= p.ev.tEndMs + FALL_DISTANCE_TAIL_MS) || rawDone;
      if (force || (rawDone && smoothDone)) finalize(p);
    }
  }

  void finalize(Pending& p) {
    EventParams ev = p.ev;
    ev.heightCm = isnan(p.height) ? NO_CM : toCm(p.height);
    ev.peakForceN = isnan(p.peak) ? NO_FORCE : toNewtons(p.peak);
    ev.fallDistanceCm = NO_CM;
    if (ev.type == static_cast<uint8_t>(ClimbingEvent::Fall) && !isnan(p.height) && !isnan(p.lowest)) {
      ev.fallDistanceCm = toCm(p.height > p.lowest ? p.height - p.lowest : 0);
    }
    if (readyCount_ < MAX_PENDING * 2) ready_[readyCount_++] = ev;
    // Liczniki: każde zdarzenie (numer) raz
    if (ev.nr > lastCountedNr_) {
      lastCountedNr_ = ev.nr;
      if (ev.type < EVENT_CLASSES) summary_.counts[ev.type]++;
      summary_.events++;
    }
    p.used = false;
  }

  Entry ring_[RING];
  int head_ = 0, size_ = 0;
  uint32_t lastT_ = 0, lastSmoothT_ = 0;
  bool hasData_ = false, hasSmooth_ = false;
  Pending pending_[MAX_PENDING];
  EventParams ready_[MAX_PENDING * 2];
  int readyCount_ = 0;
  ProfilePoint profile_[8];
  int profileCount_ = 0;
  uint32_t bucket_ = 0;
  float bucketSum_ = 0;
  int bucketCount_ = 0;
  uint16_t lastCountedNr_ = 0;
  Summary summary_;
};
}  // namespace Stats
