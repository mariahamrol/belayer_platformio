#pragma once
// Teksty protokołu BLE (opis: include/Protocol.h)
#include <Arduino.h>
#include "ClimbingEvent.h"
#include "EventManager.h"
#include "LogFormat.h"
#include "SessionLog.h"

namespace Messages {
inline String uidText(uint32_t uid) {
  char b[9];
  snprintf(b, sizeof(b), "%08lx", static_cast<unsigned long>(uid));
  return String(b);
}
inline String i64(int64_t v) {
  char b[24];
  snprintf(b, sizeof(b), "%lld", static_cast<long long>(v));
  return String(b);
}

inline String cal(uint8_t tag, uint32_t tMs, const Link::CalPayload& c) {
  using namespace Link;
  const auto opt = [&](uint8_t flag, const String& v) { return (c.flags & flag) ? v : String(); };
  return "CAL:" + String(tag) + ":" + String(tMs) + ":" + opt(CalFlags::LOAD, String(static_cast<long>(c.loadTareRaw))) + ":" +
         opt(CalFlags::SCALE, String(c.loadCountsPerN, 5)) + ":" + opt(CalFlags::PRESSURE, String(c.p0Pa, 2)) + ":" +
         opt(CalFlags::QUAT, String(c.qw / Proto::QUAT_LSB, 6)) + ":" + opt(CalFlags::QUAT, String(c.qx / Proto::QUAT_LSB, 6)) + ":" +
         opt(CalFlags::QUAT, String(c.qy / Proto::QUAT_LSB, 6)) + ":" + opt(CalFlags::QUAT, String(c.qz / Proto::QUAT_LSB, 6)) + ":" +
         opt(CalFlags::TEMP, String(c.tempCentiC / 100.0f, 2));
}

inline String event(uint8_t tag, const LogFormat::EventRecord& e, bool open) {
  return "EVT:" + String(tag) + ":" + String(e.nr) + ":" + eventLabel(static_cast<ClimbingEvent>(e.type)) + ":" +
         String(e.tStartMs) + ":" + (open ? String() : String(e.tEndMs)) + ":" + String(e.confidence) + ":" + String(e.signalled);
}

inline String session(const SessionMeta& m, bool isNew) {
  return "SESSION:" + uidText(m.uid) + ":" + String(m.tag) + (isNew ? ":NEW:" : ":RUN:") + i64(m.startUnixMs) + ":" +
         String(m.rateHz) + ":" + m.firmware;
}

// Wartość albo puste pole, gdy nieznana (brak barometru / tensometru)
inline String cm(int16_t v) { return v == Stats::NO_CM ? String() : String(v); }
inline String newtons(uint16_t v) { return v == Stats::NO_FORCE ? String() : String(v); }

inline uint8_t lostPercent(const SessionMeta& m) {
  if (m.sentSamples == 0 || m.receivedSamples >= m.sentSamples) return 0;
  return static_cast<uint8_t>((m.sentSamples - m.receivedSamples) * 100ULL / m.sentSamples);
}

// SES:<uid>:<start_unix_ms>:<czas_ms>:<próbki>:<zdarzenia>:<pobrana>:<przerwana>
//     :<maks. wysokość cm>:<wpinki>:<odpadnięcia>:<bloki>:<krótka lina>
// Pola od maks. wysokości dodane w wersji 2.1 - lista w aplikacji pokazuje je bez pobierania sesji.
inline String listItem(const SessionMeta& m) {
  const Stats::Summary& s = m.summary;
  return "SES:" + uidText(m.uid) + ":" + i64(m.startUnixMs) + ":" + String(m.durationMs) + ":" + String(m.samples) + ":" +
         String(m.events) + ":" + ((m.flags & SessionMeta::DOWNLOADED) ? "1" : "0") + ":" +
         ((m.flags & SessionMeta::INTERRUPTED) ? "1" : "0") + ":" + cm(s.maxHeightCm) + ":" +
         String(s.counts[static_cast<uint8_t>(ClimbingEvent::Clip)]) + ":" +
         String(s.counts[static_cast<uint8_t>(ClimbingEvent::Fall)]) + ":" +
         String(s.counts[static_cast<uint8_t>(ClimbingEvent::Block)]) + ":" +
         String(s.counts[static_cast<uint8_t>(ClimbingEvent::ShortRope)]);
}

// Podsumowanie sesji (odpowiedź na GETSUM):
// SUM:<uid>:<start_unix_ms>:<czas_ms>:<maks. wysokość cm>:<czas maks. wysokości ms>:<maks. siła N>
//     :<czas maks. siły ms>:<min. wysokość cm>:<zdarzenia>:<utracone %>:<flagi>:<firmware>
// flagi: bit 0 przerwana, bit 1 surowe dane (tryb deweloperski), bit 2 symulacja (firmware "sim-")
inline String summary(const SessionMeta& m) {
  const Stats::Summary& s = m.summary;
  uint8_t flags = 0;
  if (m.flags & SessionMeta::INTERRUPTED) flags |= 1;
  if (m.flags & SessionMeta::RAW) flags |= 2;
  if (strncmp(m.firmware, "sim", 3) == 0) flags |= 4;
  return "SUM:" + uidText(m.uid) + ":" + i64(m.startUnixMs) + ":" + String(m.durationMs) + ":" + cm(s.maxHeightCm) + ":" +
         String(s.maxHeightTMs) + ":" + newtons(s.maxForceN) + ":" + String(s.maxForceTMs) + ":" + cm(s.minHeightCm) + ":" +
         String(s.events) + ":" + String(lostPercent(m)) + ":" + String(flags) + ":" + m.firmware;
}

// Zdarzenie z parametrami:
// EV:<uid>:<nr>:<etykieta>:<t_start_ms>:<t_end_ms>:<wysokość cm>:<siła maks. N>:<spadek cm>:<pewność 0-100>:<dźwięk 0|1>
inline String eventParams(uint32_t uid, const Stats::EventParams& e) {
  return "EV:" + uidText(uid) + ":" + String(e.nr) + ":" + eventLabel(static_cast<ClimbingEvent>(e.type)) + ":" +
         String(e.tStartMs) + ":" + String(e.tEndMs) + ":" + cm(e.heightCm) + ":" + newtons(e.peakForceN) + ":" +
         cm(e.fallDistanceCm) + ":" + String(e.confidence) + ":" + String(e.signalled);
}

// Kolejne sekundy profilu wysokości: PRF:<uid>:<pierwsza sekunda>:<cm>,<cm>,...
inline String profileLine(uint32_t uid, uint16_t firstSecond, const int16_t* values, uint8_t count) {
  String out = "PRF:" + uidText(uid) + ":" + String(firstSecond) + ":";
  for (uint8_t i = 0; i < count; i++) {
    if (i) out += ",";
    out += String(values[i]);
  }
  return out;
}

// Zdarzenie z parametrami w starym formacie EVT (pobieranie surowych danych w trybie deweloperskim)
inline String eventFromParams(uint8_t tag, const Stats::EventParams& e) {
  LogFormat::EventRecord r = {e.nr, e.type, e.tStartMs, e.tEndMs, e.confidence, e.signalled};
  return event(tag, r, false);
}

// Liczba próbek = tyle, ile nadał wspinacz; telefon porównuje ją z tym, co ma u siebie
inline String meta(const SessionMeta& m) {
  return "META:" + String(m.sentSamples) + ":" + uidText(m.uid) + ":" + String(m.tag) + ":" + i64(m.startUnixMs) + ":" +
         String(m.rateHz) + ":" + ((m.flags & SessionMeta::INTERRUPTED) ? "1" : "0") + ":" + m.firmware;
}
}  // namespace Messages
