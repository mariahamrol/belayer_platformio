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

inline String listItem(const SessionMeta& m) {
  return "SES:" + uidText(m.uid) + ":" + i64(m.startUnixMs) + ":" + String(m.durationMs) + ":" + String(m.samples) + ":" +
         String(m.events) + ":" + ((m.flags & SessionMeta::DOWNLOADED) ? "1" : "0") + ":" +
         ((m.flags & SessionMeta::INTERRUPTED) ? "1" : "0");
}

// Liczba próbek = tyle, ile nadał wspinacz; telefon porównuje ją z tym, co ma u siebie
inline String meta(const SessionMeta& m) {
  return "META:" + String(m.sentSamples) + ":" + uidText(m.uid) + ":" + String(m.tag) + ":" + i64(m.startUnixMs) + ":" +
         String(m.rateHz) + ":" + ((m.flags & SessionMeta::INTERRUPTED) ? "1" : "0") + ":" + m.firmware;
}
}  // namespace Messages
