#pragma once
// Kiedy wynik modelu staje się zdarzeniem i kiedy włącza dźwięk – osobno dla każdej klasy.
// Wyniki modelu (4/s) są w logu sesji, więc progi można dobrać na nagraniach (test/host).
#include "ClimbingEvent.h"

struct EventRule {
  float threshold;      // minimalne prawdopodobieństwo okna
  uint8_t confirm;      // tyle okien z rzędu otwiera zdarzenie (okno co 250 ms)
  bool sound;           // sygnał buzzera
  uint16_t repeatMs;    // powtarzanie sygnału, gdy zdarzenie trwa; 0 = tylko raz
};

// Dobrane na 11 minutach z src/test_data.h (make -C test/host model). Odpadnięcie nie czeka na
// potwierdzenie drugim oknem, bo pominięcie jest gorsze niż fałszywy alarm.
constexpr EventRule EVENT_RULES[EVENT_CLASSES] = {
    /* block     */ {0.80f, 3, false, 0},
    /* climbing  */ {0.60f, 1, false, 0},
    /* clip      */ {0.60f, 2, true, 0},
    /* fall      */ {0.70f, 1, true, 2500},
    /* shortRope */ {0.80f, 2, true, 2500},
};
constexpr uint8_t EVENT_RELEASE_WINDOWS = 2;   // tyle innych okien z rzędu kończy zdarzenie
constexpr uint32_t EVENT_MERGE_MS = 1500;      // krótsza przerwa = dalej to samo zdarzenie
