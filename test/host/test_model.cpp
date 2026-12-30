// Prawdziwy model na nagraniach z src/test_data.h i ta sama logika zdarzeń co w urządzeniu.
// Pokazuje, ile zdarzeń jest wykrytych i ile alarmów jest fałszywych przy progach z EventRules.h.
// Użycie: model            – podsumowanie
//         model --scores   – wyniki okien jako CSV (do strojenia progów)
#include <cstdio>
#include <cstring>
#include <set>
#include "edge-impulse-sdk/classifier/ei_run_classifier.h"
#include "EventDetector.h"
#include "EventManager.h"
#include "EventRules.h"
#include "test_data.h"

static constexpr int WINDOW = EventDetector::WINDOW, AXES = 8, STEP = 5;
static float window[WINDOW * AXES];
static int getData(size_t o, size_t n, float* out) { memcpy(out, window + o, n * sizeof(float)); return 0; }

int main(int argc, char** argv) {
  const bool csv = argc > 1 && !strcmp(argv[1], "--scores");
  int total[EVENT_CLASSES] = {}, hit[EVENT_CLASSES] = {}, good[EVENT_CLASSES] = {}, bad[EVENT_CLASSES] = {}, sounds[EVENT_CLASSES] = {};
  double minutes = 0;
  for (uint32_t f = 0; f < TEST_FILE_COUNT; f++) {
    const TestFile& file = TEST_FILES[f];
    minutes += file.samples * 0.05 / 60;
    EventManager manager;
    std::set<uint32_t> hits;
    auto finish = [&](const EventUpdate& u) {
      if (u.sound != ClimbingEvent::Unknown) sounds[static_cast<int>(u.sound)]++;
      for (int k = 0; k < u.count; k++) {
        const DetectedEvent& e = u.changed[k];
        if (e.open) continue;
        const int type = static_cast<int>(e.type);
        bool ok = false;
        for (uint32_t s = 0; s < file.segmentCount; s++) {
          const Segment& seg = file.segments[s];
          // Tolerancja 0,5 s: etykiety były oznaczane ręcznie
          if (!strcmp(seg.label, eventLabel(e.type)) && e.tStartMs <= seg.end * 50 + 500 && e.tEndMs + 500 >= seg.start * 50) {
            ok = true;
            hits.insert(s);
          }
        }
        (ok ? good : bad)[type]++;
      }
    };
    for (uint32_t s = 0; s + WINDOW <= file.samples; s += STEP) {
      memcpy(window, file.data + s * AXES, sizeof(window));
      signal_t signal;
      signal.total_length = WINDOW * AXES;
      signal.get_data = getData;
      ei_impulse_result_t r = {};
      if (run_classifier(&signal, &r, false) != EI_IMPULSE_OK) return 1;
      float p[EVENT_CLASSES];
      for (int i = 0; i < EVENT_CLASSES; i++) p[i] = r.classification[i].value;
      const uint32_t tEnd = (s + WINDOW - 1) * 50;
      if (csv) printf("%u,%u,%.4f,%.4f,%.4f,%.4f,%.4f\n", f, tEnd, p[0], p[1], p[2], p[3], p[4]);
      finish(manager.process(p, tEnd));
    }
    finish(manager.interrupt());
    for (uint32_t s = 0; s < file.segmentCount; s++)
      for (int c = 0; c < EVENT_CLASSES; c++)
        if (!strcmp(file.segments[s].label, eventLabel(static_cast<ClimbingEvent>(c)))) {
          total[c]++;
          if (hits.count(s)) hit[c]++;
        }
  }
  if (csv) return 0;
  printf("Nagrania: %.1f min\n%-10s %10s %8s %10s %8s\n", minutes, "klasa", "wykryte", "trafne", "falszywe", "dzwieki");
  for (int c = 0; c < EVENT_CLASSES; c++) {
    if (c == static_cast<int>(ClimbingEvent::Climbing)) continue;
    printf("%-10s %6d/%-3d %8d %10d %8d\n", eventLabel(static_cast<ClimbingEvent>(c)), hit[c], total[c], good[c], bad[c], sounds[c]);
  }
  return 0;
}
