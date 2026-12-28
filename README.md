# Belayer nRF24 + Edge Impulse (20 Hz, okno 1.5 s)

Projekt na ESP32 DOIT DevKit V1, PlatformIO + Arduino. Powstal na bazie przeslanego projektu `belayer_nrf24_platformio`.

## Instalacja i uruchomienie

1. Zainstaluj Visual Studio Code i rozszerzenie **PlatformIO IDE** (jesli jeszcze ich nie masz).
2. Rozpakuj ZIP, otworz w VS Code katalog z plikiem `platformio.ini`.
3. Podlacz ESP32 Belayer przez USB. `PlatformIO: Build`, a potem `PlatformIO: Upload`.
4. W PlatformIO Serial Monitor ustaw 115200 baud. `lib_deps` automatycznie pobiera RF24, Adafruit GFX i Adafruit ST7735.
5. Biblioteka **Edge Impulse 1500 ms jest juz dolaczona lokalnie** w `lib/ClimbingEvents/src`. Niczego nie trzeba sciagac osobno.
6. W `include/Config.h` ustaw dane kalibracji z **oryginalnego** komunikatu BLE `CAL:<session>:<t_ms>:<load_tare_raw>:<load_counts_per_n>:<p0_pa>:...` wysylanego przez Climber (np. z aplikacji/logow). Bez waznych `LOAD_COUNTS_PER_N` i `PRESSURE_REFERENCE_PA` klasyfikator nie startuje.
7. Sprawdz, czy `force_n` i `alt_rel_m` w twoim preprocessing'u treningowym sa liczone tak samo jak w `src/FeatureExtractor.cpp` (w tym znak sily, wlasciwa tara i barometryczny wzor wysokosci). Jesli nie, dostosuj TYLKO extractor.
8. Twoj nadajnik Climber musi miec nRF24 i wysylac `Proto::WireSample` (37 B) w dwoch fragmentach **identycznych z `include/NrfFrame.h`**. BLE nie jest kompatybilne z nRF24. Obecny Climber BLE nie wystarczy do polaczenia radiowego.
9. Komendy w monitorze szeregowym `e fall`, `e clip`, `e block`, `e shortRope`, `e climbing` pozwalaja od razu przetestowac ekran bez podlaczonego nadajnika. To TEST UI, NIE wynik modelu.

## Piny (bez zmian)

nRF24: GND-GND; VCC-3V3; CE=16; CSN=17; SCK=18; MOSI=23; MISO=19; IRQ niepodlaczone.
LCD: CS=5; DC=2; RST=4; SCK=18; MOSI=23; BL=3V3. LED BLUE GPIO27.
Buzzer GPIO26 **tylko przez tranzystor**, dioda wsteczna na cewce, wspolna masa. Dopiero po poprawnym podlaczeniu ustaw `BUZZER_ENABLED=true`.

## Sygnaly dzwiekowe

`climbing` cisza, `clip` jeden krotki, `block` dwa, `shortRope` trzy, `fall` dwa dlugie z rozna czestotliwoscia. Bez uzycia delay(), tak zeby radio i LCD nadal dzialaly.

## Praca modelu

`EI_CLASSIFIER_FUSION_AXES_STRING` definiuje kolejnosc: `ax_ms2 + ay_ms2 + az_ms2 + gx_dps + gy_dps + gz_dps + force_n + alt_rel_m`.
`EI_CLASSIFIER_INTERVAL_MS=50`, `EI_CLASSIFIER_RAW_SAMPLE_COUNT=30`, `STEP_SAMPLES=5`, `THRESHOLD=0.60`, `CONFIRM=1` wedlug `esp32_ei_test.ino`.
Rozpoznanie jest obliczane po zapelnieniu okna; na ekranie jest nazwa i pewnosc. Luki w pakietach oraz odstepy miedzy probkami spoza 35-65 ms resetuja bufor. Wez pod uwage, ze czas inferencji moze zaklocac odbior radiowy; log `lost=` pokazuje liczbe zauwazonych luk; rozwiazanie produkcyjne wymaga wydzielonego zadania odbioru o wyzszym priorytecie lub buforowania po stronie nadajnika.

## Ograniczenia

- **Nie testowano jeszcze na fizycznym sprzecie ani nie zweryfikowano build PlatformIO w tym srodowisku.**
- Pola kalibracji z Climber nie sa przesylane w radiowych ramkach z tego projektu; trzeba je uzupelnic recznie albo rozbudowac protokol o metadane CAL.
- `Config::LOAD_DIRECTION` ustaw na -1 jezeli obciazenie zmienia RAW na ujemny. Nie uzywaj `abs()` bez wyjasnienia sensu fizycznego.
- Wysokosc `44330*(1-(p/p0)^0.19029495)` jest przyblizeniem. **Musi** zgadzac sie z przetwarzaniem danych trenigowych.
- Zdarzenia sa przewidywaniami statystycznymi, a nie zweryfikowanymi alarmami bezpieczenstwa. Nie opieraj na tym samodzielnie asekuracji.
