// Test logiki bez ESP32: składanie ramek radiowych, powtórzenia, luki, cechy modelu, zdarzenia, log.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include "EventManager.h"
#include "EventRules.h"
#include "FeatureExtractor.h"
#include "PacketReader.h"
#include "GapFiller.h"
#include "LogFormat.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { failures++; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

static Proto::WireSample makeSample(uint32_t seq) {
  Proto::WireSample s{};
  s.seq = seq;
  s.t_ms = (seq + 1) * 50;
  s.status = 0x7F;
  s.load_raw = 84213 + static_cast<int32_t>(445.16017f * 100);
  s.az = 981;
  s.gx = -160;
  s.pressure_pa = 98000.5f;
  return s;
}

static void testPacket() {
  Link::PacketHeader h{};
  h.magic = Link::DATA_MAGIC; h.version = Link::VERSION; h.network = Link::NETWORK;
  h.session = 7; h.sampleCount = 3; h.calTms = 12;
  h.status.endedSamples = 99; h.cal.calId = 5;
  std::vector<uint8_t> d(sizeof(h) + 3 * sizeof(Proto::WireSample));
  auto put = [&] { memcpy(d.data(), &h, sizeof(h)); };
  put();
  for (int i = 0; i < 3; i++) { Proto::WireSample s = makeSample(40 + i); memcpy(d.data() + sizeof(h) + i * sizeof(s), &s, sizeof(s)); }
  CHECK(PacketReader::valid(d.data(), d.size()));
  CHECK(!PacketReader::valid(d.data(), d.size() - 1) && !PacketReader::valid(d.data(), 3));
  PacketReader r;
  RadioMessage m;
  CHECK(!r.next(m));
  r.load(d.data());
  CHECK(r.next(m) && m.type == RadioMessage::Status && m.session == 7 && m.status.endedSamples == 99);
  CHECK(r.next(m) && m.type == RadioMessage::Cal && m.calTms == 12 && m.cal.calId == 5);
  for (uint32_t i = 0; i < 3; i++) CHECK(r.next(m) && m.type == RadioMessage::Sample && m.sample.seq == 40 + i);
  CHECK(!r.next(m));
  h.version = 2; put();
  CHECK(!PacketReader::valid(d.data(), d.size()));
  h.version = Link::VERSION; h.sampleCount = 200; put();
  CHECK(!PacketReader::valid(d.data(), d.size()));
}

static void testFeatures() {
  FeatureExtractor fx;
  float x[8], n;
  Proto::WireSample s = makeSample(0);
  CHECK(!fx.convert(s, x));  // bez kalibracji model nie dostaje danych
  Link::CalPayload c{};
  c.flags = Link::CalFlags::LOAD | Link::CalFlags::SCALE | Link::CalFlags::PRESSURE;
  c.loadTareRaw = 84213;
  c.loadCountsPerN = 445.16017f;
  c.p0Pa = 98000.5f;
  fx.setCalibration(c);
  CHECK(fx.convert(s, x));
  CHECK(fx.forceNewtons(s, n) && std::fabs(n - 100.0f) < 0.01f);
  CHECK(std::fabs(x[6] - 100.0f * 445.16017f / 500.0f) < 0.01f);  // jednostki danych treningowych
  CHECK(std::fabs(x[2] - 9.81f) < 1e-4f && std::fabs(x[3] + 10.0f) < 1e-4f && std::fabs(x[7]) < 1e-3f);
  s.status &= ~Proto::StatusBits::LOAD_OK;
  CHECK(!fx.convert(s, x));
}

static void testGaps() {
  GapFiller g(50, 3);
  std::vector<float> out;
  int breaks = 0;
  auto add = [&](uint32_t t, float v) {
    float x[8] = {v};
    g.add(t, x, [&](const float* y) { out.push_back(y[0]); }, [&] { breaks++; });
  };
  add(50, 1); add(103, 2); add(148, 3);  // wahania taktu to nie luka
  CHECK(out.size() == 3 && breaks == 0);
  add(300, 6);  // brakuje dwóch próbek
  CHECK(out.size() == 6 && breaks == 0 && std::fabs(out[3] - 4) < 1e-5f && std::fabs(out[4] - 5) < 1e-5f);
  add(600, 9);  // brakuje pięciu
  CHECK(out.size() == 7 && breaks == 1);
  CHECK(g.filled() == 2);
}

struct Feed {
  EventManager m;
  uint32_t t = 1450;
  int sounds = 0;
  std::vector<DetectedEvent> closed, opened;
  void take(const EventUpdate& u) {
    if (u.sound != ClimbingEvent::Unknown) sounds++;
    for (int i = 0; i < u.count; i++) (u.changed[i].open ? opened : closed).push_back(u.changed[i]);
  }
  void windows(ClimbingEvent e, int n, float p = 0.95f) {
    for (int k = 0; k < n; k++, t += 250) {
      float s[EVENT_CLASSES];
      for (float& v : s) v = (1 - p) / 4;
      s[static_cast<int>(e)] = p;
      take(m.process(s, t));
    }
  }
};

static void testEvents() {
  using E = ClimbingEvent;
  { Feed f;  // odpadnięcie: dźwięk od pierwszego okna, jedno zdarzenie
    f.windows(E::Climbing, 8); f.windows(E::Fall, 4); f.windows(E::Climbing, 4);
    CHECK(f.sounds == 1 && f.opened.size() == 1 && f.closed.size() == 1);
    CHECK(f.closed[0].type == E::Fall && f.closed[0].signalled && f.closed[0].tEndMs > f.closed[0].tStartMs); }
  { Feed f;  // pojedyncze okno wpinki to za mało
    f.windows(E::Climbing, 4); f.windows(E::Clip, 1); f.windows(E::Climbing, 4);
    CHECK(f.opened.empty() && f.sounds == 0); }
  { Feed f;  // wpinka z krótką przerwą = jedno zdarzenie i jeden dźwięk
    f.windows(E::Clip, 4); f.windows(E::Climbing, 3); f.windows(E::Clip, 4); f.windows(E::Climbing, 9); f.windows(E::Clip, 3);
    f.take(f.m.interrupt());
    CHECK(f.sounds == 2 && f.m.eventCount() == 2);
    CHECK(f.closed.back().nr == 2); }
  { Feed f;  // blok tylko na ekranie
    f.windows(E::Block, 6); f.take(f.m.interrupt());
    CHECK(f.sounds == 0 && f.closed.size() == 1 && !f.closed[0].signalled); }
  { Feed f;  // poniżej progu
    f.windows(E::Fall, 5, 0.65f);
    CHECK(f.opened.empty()); }
  { Feed f;  // długa krótka lina przypomina o sobie
    f.windows(E::ShortRope, 25);
    CHECK(f.sounds == 3 && f.m.eventCount() == 1); }
  { Feed f;  // odpadnięcie w trakcie wpinki zamyka wpinkę
    f.windows(E::Clip, 3); f.windows(E::Fall, 2); f.take(f.m.interrupt());
    CHECK(f.closed.size() == 2 && f.closed[0].type == E::Clip && f.closed[1].type == E::Fall); }
}

static void testLog() {
  std::vector<uint8_t> file;
  auto put = [&](uint8_t type, const void* p, size_t n) {
    file.push_back(type);
    file.insert(file.end(), static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n);
  };
  LogFormat::CalRecord c{};
  c.tMs = 5;
  put(LogFormat::REC_CAL, &c, sizeof(c));
  for (uint32_t i = 0; i < 500; i++) {
    Proto::WireSample s = makeSample(i);
    put(LogFormat::REC_SAMPLE, &s, sizeof(s));
    if (i % 5 == 4) {
      Proto::Prediction p{};
      p.t_ms = s.t_ms;
      put(LogFormat::REC_PREDICTION, &p, sizeof(p));
    }
  }
  LogFormat::EventRecord e{};
  put(LogFormat::REC_EVENT, &e, sizeof(e));
  for (size_t cut : {size_t(0), size_t(3)}) {
    for (size_t chunk : {1u, 7u, 512u}) {
      LogFormat::Parser parser;
      LogFormat::Record r;
      uint32_t samples = 0, others = 0;
      const size_t size = file.size() - cut;
      for (size_t pos = 0; pos < size;) {
        const size_t end = std::min(size, pos + chunk);
        while (pos < end) {
          bool ready;
          pos += parser.feed(file.data() + pos, end - pos, r, ready);
          if (!ready) continue;
          if (r.type == LogFormat::REC_SAMPLE) CHECK(r.as<Proto::WireSample>().seq == samples++);
          else others++;
        }
      }
      CHECK(!parser.corrupted() && samples == 500 && others == (cut ? 101u : 102u));
    }
  }
}

int main() {
  testPacket();
  testFeatures();
  testGaps();
  testEvents();
  testLog();
  std::printf(failures ? "BLEDY: %d\n" : "logika: OK\n", failures);
  return failures != 0;
}
