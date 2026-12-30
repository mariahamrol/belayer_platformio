#pragma once
// Rekordy pliku sesji: [typ][dane o stałej długości]. Ucięty koniec pliku (zanik zasilania)
// po prostu kończy odczyt. Bez zależności od Arduino.
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "LinkPacket.h"
#include "Protocol.h"
#include "SessionStats.h"

// Rekordy:
//   'S' próbka, 'P' wynik modelu  – tylko w trybie deweloperskim (surowe dane do uczenia modelu)
//   'C' odniesienie (tara, p0)    – zawsze
//   'V' zdarzenie z parametrami   – zawsze (Stats::EventParams)
//   'H' punkt profilu wysokości   – zawsze, 1 na sekundę
//   'E' zdarzenie bez parametrów  – tylko odczyt plików ze starszego firmware
namespace LogFormat {
constexpr uint8_t REC_SAMPLE = 'S', REC_CAL = 'C', REC_PREDICTION = 'P', REC_EVENT = 'E';
constexpr uint8_t REC_EVENT_PARAMS = 'V', REC_PROFILE = 'H';

#pragma pack(push, 1)
struct CalRecord {
  uint32_t tMs;
  Link::CalPayload cal;
};
struct EventRecord {
  uint16_t nr;
  uint8_t type;  // ClimbingEvent
  uint32_t tStartMs, tEndMs;
  uint8_t confidence;  // 0..100
  uint8_t signalled;
};
struct ProfileRecord {
  uint16_t second;  // sekunda od startu sesji
  int16_t heightCm;
};
#pragma pack(pop)

constexpr size_t MAX_BODY = sizeof(Proto::WireSample);

inline size_t bodySize(uint8_t type) {
  switch (type) {
    case REC_SAMPLE: return sizeof(Proto::WireSample);
    case REC_CAL: return sizeof(CalRecord);
    case REC_PREDICTION: return sizeof(Proto::Prediction);
    case REC_EVENT: return sizeof(EventRecord);
    case REC_EVENT_PARAMS: return sizeof(Stats::EventParams);
    case REC_PROFILE: return sizeof(ProfileRecord);
    default: return 0;
  }
}
static_assert(sizeof(CalRecord) <= MAX_BODY && sizeof(EventRecord) <= MAX_BODY, "MAX_BODY");
static_assert(sizeof(Stats::EventParams) == 19 && sizeof(ProfileRecord) == 4, "układ rekordów V i H");

struct Record {
  uint8_t type = 0;
  uint8_t body[MAX_BODY];
  template <typename T>
  T as() const { T v; memcpy(&v, body, sizeof(v)); return v; }
};

// Składa rekordy z porcji bajtów dowolnej długości
class Parser {
 public:
  // Zwraca liczbę zużytych bajtów; ready = kompletny rekord w out
  size_t feed(const uint8_t* data, size_t len, Record& out, bool& ready) {
    ready = false;
    size_t used = 0;
    while (used < len) {
      if (need_ == 0) {
        type_ = data[used++];
        need_ = bodySize(type_);
        have_ = 0;
        if (need_ == 0) corrupted_ = true;
        if (corrupted_) return len;
        continue;
      }
      size_t n = need_ - have_ < len - used ? need_ - have_ : len - used;
      memcpy(body_ + have_, data + used, n);
      have_ += n;
      used += n;
      if (have_ == need_) {
        out.type = type_;
        memcpy(out.body, body_, need_);
        need_ = 0;
        ready = true;
        return used;
      }
    }
    return used;
  }
  bool corrupted() const { return corrupted_; }

 private:
  uint8_t type_ = 0, body_[MAX_BODY]{};
  size_t need_ = 0, have_ = 0;
  bool corrupted_ = false;
};
}  // namespace LogFormat
