// Scenariusze z belayer-demo przez prawdziwy model Edge Impulse i tę samą logikę zdarzeń co w urządzeniu.
// Sprawdza, że sklejone fragmenty nagrań (wysokość ciągła, jak w DemoClimber) dają dokładnie
// zapowiadane zdarzenia - opisy scenariuszy w demo mówią, co wykryje model, a nie co jest w etykietach.
// Model sam w sobie daje fałszywe zdarzenia (patrz "make model"), więc fragmenty są dobrane:
// zapas ok. 3 s (okno modelu) przed i po każdym zdarzeniu, między nimi wspinanie bez wykryć.
// Użycie: scenario [-v]   (-v: zdarzenia z miejscem w scenariuszu)
// Po zmianie fragmentów albo modelu: uruchom i przepisz wynik do SCENARIOS w src/DemoClimber.cpp.
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>
#include "edge-impulse-sdk/classifier/ei_run_classifier.h"
#include "EventDetector.h"
#include "EventManager.h"
#include "test_data.h"

static constexpr int WINDOW = EventDetector::WINDOW, AXES = 8, STEP = 5;
static constexpr uint16_t END = 0xFFFF;
struct Part { uint8_t file; uint16_t from, to; float loadN = 0; };  // loadN: korekta tary tensometru [N]
struct Counts { int clip, fall, block, shortRope; };
struct Scenario { const char* name; std::vector<Part> parts; Counts expected; };

static float window[WINDOW * AXES];
static bool verbose = false;
static std::vector<uint32_t> bounds;  // początki fragmentów (próbki) - do wypisania zdarzeń
static int getData(size_t o, size_t n, float* out) { memcpy(out, window + o, n * sizeof(float)); return 0; }

static std::vector<float> build(const Scenario& sc, bool continuous) {
  std::vector<float> out;
  bounds.clear();
  float last = 0;
  for (const Part& p : sc.parts) {
    const TestFile& f = TEST_FILES[p.file];
    const uint32_t to = p.to == END ? f.samples : p.to;
    bounds.push_back(out.size() / AXES);
    const float offset = continuous ? last - f.data[p.from * AXES + 7] : 0;
    for (uint32_t i = p.from; i < to; i++) {
      for (int a = 0; a < AXES; a++) out.push_back(f.data[i * AXES + a] + (a == 7 ? offset : a == 6 ? p.loadN : 0));
      last = out.back();
    }
  }
  return out;
}

static bool run(const char* name, const std::vector<float>& data, const Counts& expected) {
  const uint32_t n = data.size() / AXES;
  EventManager manager;
  int count[EVENT_CLASSES] = {};
  std::map<uint16_t, int> byNr;
  std::map<uint16_t, DetectedEvent> lastEvent;  // wznowione zdarzenie (ten sam numer) liczy się raz, jak w urządzeniu
  auto take = [&](const EventUpdate& u) {
    for (int k = 0; k < u.count; k++)
      if (!u.changed[k].open) {
        byNr[u.changed[k].nr] = static_cast<int>(u.changed[k].type);
        lastEvent[u.changed[k].nr] = u.changed[k];
      }
  };
  for (uint32_t s = 0; s + WINDOW <= n; s += STEP) {
    memcpy(window, data.data() + s * AXES, sizeof(window));
    signal_t signal;
    signal.total_length = WINDOW * AXES;
    signal.get_data = getData;
    ei_impulse_result_t r = {};
    if (run_classifier(&signal, &r, false) != EI_IMPULSE_OK) return false;
    float p[EVENT_CLASSES];
    for (int i = 0; i < EVENT_CLASSES; i++) p[i] = r.classification[i].value;
    take(manager.process(p, (s + WINDOW - 1) * 50));
  }
  take(manager.interrupt());
  for (const auto& e : byNr) count[e.second]++;
  if (verbose) {
    for (const auto& e : lastEvent) {
      uint32_t part = 0;
      while (part + 1 < bounds.size() && bounds[part + 1] <= e.second.tStartMs / 50) part++;
      printf("    %-9s %4u-%4u (fragment %u, od %u)\n", eventLabel(e.second.type), e.second.tStartMs / 50,
             e.second.tEndMs / 50, part, e.second.tStartMs / 50 - bounds[part]);
    }
  }
  const bool ok = count[2] == expected.clip && count[3] == expected.fall && count[0] == expected.block &&
                  count[4] == expected.shortRope;
  printf("%-5s %-14s %5.0f s  clip %d  fall %d  block %d  shortRope %d\n", ok ? "OK" : "BLAD", name, n * 0.05, count[2],
         count[3], count[0], count[4]);
  return ok;
}

int main(int argc, char** argv) {
  verbose = argc > 1 && !strcmp(argv[1], "-v");
  // Te same fragmenty co SCENARIOS w src/DemoClimber.cpp (dobrane tak, żeby model wykrywał zamierzone zdarzenia)
  const Part S = {15, 0, END};       // samo wspinanie, model nic nie wykrywa
  const Part CLIP_A = {0, 150, 420}, CLIP_B = {0, 720, 960}, CLIP_7 = {7, 0, END}, CLIP_8 = {8, 470, 680}, CLIP_16 = {16, 1580, END};
  const Part FALL_1 = {1, 230, 325};
  const Part SR_A = {16, 40, 210}, SR_B = {16, 1110, 1320};
  const Part BLOCK_11 = {11, 950, 2060};  // pełny blok: lina luźna -> ok. 400 N przez 50 s -> luźna
  const std::vector<Scenario> scenarios = {
    {"1 czyste", {S, CLIP_A, S, CLIP_7, CLIP_B, CLIP_8, CLIP_16}, {5, 0, 0, 0}},
    {"2 odpadniecia", {S, CLIP_A, S, FALL_1, S, CLIP_7, S, FALL_1, S}, {2, 2, 0, 0}},
    {"3 blok", {S, CLIP_A, S, BLOCK_11, S, CLIP_7}, {2, 0, 1, 2}},
    {"4 krotka lina", {SR_A, S, SR_B, S}, {4, 0, 0, 2}},
    {"6 mieszane", {SR_A, CLIP_B, S, FALL_1, S, BLOCK_11, S, CLIP_7}, {4, 1, 1, 3}},
  };






  bool all = true;
  for (const Scenario& sc : scenarios) all = run(sc.name, build(sc, true), sc.expected) && all;
  printf(all ? "scenariusze demo: OK\n" : "scenariusze demo: BLAD - popraw fragmenty albo opisy w DemoClimber.cpp\n");
  return all ? 0 : 1;
}
