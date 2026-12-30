// Test parametrów przejścia (SessionStats) bez ESP32. To samo syntetyczne przejście co test
// w aplikacji (RopeSync/lib/recording/__tests__/heightline.test.ts) – wyniki mają się zgadzać.
#include <cmath>
#include <cstdio>
#include <vector>
#include "LogFormat.h"
#include "SessionStats.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { failures++; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define NEAR(a, b, tol) CHECK(std::fabs((double)(a) - (double)(b)) <= (tol))

struct Point { uint32_t t; float alt; float force; };

// 20 Hz: 0,1 m/s przez 150 s, wpinka 30–31,3 s (150 N), odpadnięcie w 100 s (lot 3 m, 3 kN w 101 s),
// blok 110–125 s (700 N), opuszczanie od 155 s
static std::vector<Point> makeClimb() {
  std::vector<Point> pts;
  for (uint32_t t = 0; t <= 170000; t += 50) {
    float alt = std::min<uint32_t>(t, 150000) / 10000.0f;
    if (t >= 100000 && t < 101000) alt -= (t - 100000) / 1000.0f * 3;
    if (t >= 101000 && t < 150000) alt -= 3 - std::min(3.0f, (t - 101000) / 10000.0f);
    if (t > 155000) alt = std::max(0.0f, 15 - (t - 155000) / 1000.0f);
    float force = 20;
    if (t >= 30000 && t <= 31300) force = 150;
    if (t >= 101000 && t <= 101200) force = 3000;
    if (t >= 110000 && t <= 125000) force = 700;
    pts.push_back({t, alt, force});
  }
  return pts;
}

struct Notice { uint32_t at; bool open; DetectedEvent ev; };

static DetectedEvent ev(uint16_t nr, ClimbingEvent type, uint32_t start, uint32_t end, float conf) {
  DetectedEvent d;
  d.nr = nr; d.type = type; d.tStartMs = start; d.tEndMs = end; d.confidence = conf;
  return d;
}

// Model zgłasza otwarcie ok. 1,8 s po początku zdarzenia, zamknięcie 0,5 s po końcu
static std::vector<Notice> notices() {
  return {
      {31800, true, ev(1, ClimbingEvent::Clip, 30000, 0, 0.91f)},
      {31800, false, ev(1, ClimbingEvent::Clip, 30000, 31300, 0.91f)},
      {101800, true, ev(2, ClimbingEvent::Fall, 100000, 0, 0.88f)},
      {101400, false, ev(2, ClimbingEvent::Fall, 100000, 100900, 0.88f)},
      {111800, true, ev(3, ClimbingEvent::Block, 110000, 0, 0.95f)},
      {125500, false, ev(3, ClimbingEvent::Block, 110000, 125000, 0.95f)},
  };
}

static std::vector<Stats::EventParams> run(bool withBaro, Stats::Summary& summary, std::vector<std::pair<uint16_t, int16_t>>& profile) {
  Stats::SessionStats s;
  std::vector<Notice> ns = notices();
  std::vector<Stats::EventParams> out;
  size_t next = 0;
  for (const Point& p : makeClimb()) {
    s.addSample(p.t, withBaro, p.alt, true, p.force);
    while (next < ns.size() && ns[next].at <= p.t) {
      if (ns[next].open) s.eventOpened(ns[next].ev);
      else s.eventClosed(ns[next].ev);
      next++;
    }
    Stats::EventParams e;
    while (s.takeEvent(e)) out.push_back(e);
    uint16_t sec; int16_t cm;
    while (s.takeProfile(sec, cm)) profile.push_back({sec, cm});
  }
  s.finish();
  Stats::EventParams e;
  while (s.takeEvent(e)) out.push_back(e);
  uint16_t sec; int16_t cm;
  while (s.takeProfile(sec, cm)) profile.push_back({sec, cm});
  summary = s.summary();
  return out;
}

static void testClimb() {
  Stats::Summary sum;
  std::vector<std::pair<uint16_t, int16_t>> profile;
  std::vector<Stats::EventParams> evs = run(true, sum, profile);
  CHECK(evs.size() == 3);
  if (evs.size() != 3) return;
  // wpinka: wysokość tuż przed, czas trwania, siła maks.
  CHECK(evs[0].type == static_cast<uint8_t>(ClimbingEvent::Clip));
  NEAR(evs[0].heightCm, 297, 3);
  CHECK(evs[0].tEndMs - evs[0].tStartMs == 1300);
  CHECK(evs[0].peakForceN == 150);
  CHECK(evs[0].fallDistanceCm == Stats::NO_CM);
  CHECK(evs[0].confidence == 91);
  // odpadnięcie: siła szczytowa po końcu zdarzenia, spadek 2,4–3,2 m
  CHECK(evs[1].type == static_cast<uint8_t>(ClimbingEvent::Fall));
  NEAR(evs[1].heightCm, 997, 3);
  CHECK(evs[1].peakForceN == 3000);
  CHECK(evs[1].fallDistanceCm > 240 && evs[1].fallDistanceCm < 320);
  // blok: czas trwania i siła
  CHECK(evs[2].tEndMs - evs[2].tStartMs == 15000);
  CHECK(evs[2].peakForceN == 700);
  // podsumowanie
  NEAR(sum.maxHeightCm, 1500, 5);
  CHECK(sum.maxHeightTMs > 145000 && sum.maxHeightTMs < 156000);
  CHECK(sum.maxForceN == 3000);
  CHECK(sum.minHeightCm < 50);
  CHECK(sum.counts[static_cast<uint8_t>(ClimbingEvent::Clip)] == 1);
  CHECK(sum.counts[static_cast<uint8_t>(ClimbingEvent::Fall)] == 1);
  CHECK(sum.counts[static_cast<uint8_t>(ClimbingEvent::Block)] == 1);
  CHECK(sum.events == 3);
  // profil 1 Hz: 171 sekund, ~5 m w 50. sekundzie
  CHECK(profile.size() == 171);
  if (profile.size() > 50) {
    CHECK(profile[0].first == 0);
    NEAR(profile[50].second, 500, 10);
  }
}

static void testNoBaro() {
  Stats::Summary sum;
  std::vector<std::pair<uint16_t, int16_t>> profile;
  std::vector<Stats::EventParams> evs = run(false, sum, profile);
  CHECK(evs.size() == 3);
  CHECK(sum.maxHeightCm == Stats::NO_CM && profile.empty());
  if (evs.size() == 3) {
    CHECK(evs[1].heightCm == Stats::NO_CM && evs[1].fallDistanceCm == Stats::NO_CM);
    CHECK(evs[1].peakForceN == 3000);
  }
}

// Zdarzenie wznowione po krótkiej przerwie (ten sam numer) = jeden rekord
static void testReopen() {
  Stats::SessionStats s;
  for (uint32_t t = 0; t <= 20000; t += 50) {
    s.addSample(t, true, t / 10000.0f, true, t >= 5000 && t <= 9000 ? 600.0f : 20.0f);
    if (t == 6000) s.eventOpened(ev(1, ClimbingEvent::Block, 5000, 0, 0.8f));
    if (t == 6500) s.eventClosed(ev(1, ClimbingEvent::Block, 5000, 6000, 0.8f));
    if (t == 7000) s.eventOpened(ev(1, ClimbingEvent::Block, 5000, 0, 0.9f));
    if (t == 9500) s.eventClosed(ev(1, ClimbingEvent::Block, 5000, 9000, 0.9f));
  }
  s.finish();
  Stats::EventParams e;
  int n = 0;
  while (s.takeEvent(e)) { n++; CHECK(e.tEndMs == 9000 && e.confidence == 90); }
  CHECK(n == 1);
  CHECK(s.summary().events == 1);
}

// Zdarzenie trwające do końca sesji kończy się z ostatnią próbką
static void testOpenAtEnd() {
  Stats::SessionStats s;
  for (uint32_t t = 0; t <= 10000; t += 50) {
    s.addSample(t, true, 5.0f, true, 650.0f);
    if (t == 8000) s.eventOpened(ev(1, ClimbingEvent::Block, 6500, 0, 0.7f));
  }
  s.finish();
  Stats::EventParams e;
  CHECK(s.takeEvent(e) && e.tEndMs == 10000 && e.heightCm == 500);
}

// Rekordy V (zdarzenie z parametrami) i H (profil) w logu, czytane porcjami po 3 bajty
static void testLogRecords() {
  std::vector<uint8_t> file;
  Stats::EventParams e{};
  e.nr = 7; e.type = static_cast<uint8_t>(ClimbingEvent::Fall); e.tStartMs = 1000; e.tEndMs = 2500;
  e.heightCm = 820; e.peakForceN = 3120; e.fallDistanceCm = 340; e.confidence = 88; e.signalled = 1;
  LogFormat::ProfileRecord pr = {12, 455};
  file.push_back(LogFormat::REC_PROFILE);
  file.insert(file.end(), reinterpret_cast<uint8_t*>(&pr), reinterpret_cast<uint8_t*>(&pr) + sizeof(pr));
  file.push_back(LogFormat::REC_EVENT_PARAMS);
  file.insert(file.end(), reinterpret_cast<uint8_t*>(&e), reinterpret_cast<uint8_t*>(&e) + sizeof(e));
  LogFormat::Parser parser;
  LogFormat::Record rec;
  std::vector<LogFormat::Record> got;
  for (size_t pos = 0; pos < file.size(); pos += 3) {
    size_t len = std::min<size_t>(3, file.size() - pos), used = 0;
    while (used < len) {
      bool ready;
      used += parser.feed(file.data() + pos + used, len - used, rec, ready);
      if (ready) got.push_back(rec);
    }
  }
  CHECK(!parser.corrupted() && got.size() == 2);
  if (got.size() != 2) return;
  LogFormat::ProfileRecord p2 = got[0].as<LogFormat::ProfileRecord>();
  CHECK(got[0].type == LogFormat::REC_PROFILE && p2.second == 12 && p2.heightCm == 455);
  Stats::EventParams e2 = got[1].as<Stats::EventParams>();
  CHECK(got[1].type == LogFormat::REC_EVENT_PARAMS && e2.nr == 7 && e2.peakForceN == 3120 && e2.fallDistanceCm == 340);
}

int main() {
  testLogRecords();
  testClimb();
  testNoBaro();
  testReopen();
  testOpenAtEnd();
  std::printf(failures ? "parametry przejscia: %d BLEDOW\n" : "parametry przejscia: OK\n", failures);
  return failures ? 1 : 0;
}
