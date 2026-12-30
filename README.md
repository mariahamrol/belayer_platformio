# RopeSync – firmware asekurującego

ESP-NOW (dane wspinacza z `IOT-climber`) → model Edge Impulse → buzzer i ekran, a równolegle log w pamięci flash i BLE do aplikacji RopeSync.

## Tryby pracy (od 2.1)

Urządzenie działa bez telefonu. W trakcie sesji samo liczy parametry przejścia (`src/SessionStats.h`): dla każdego zdarzenia wysokość tuż przed nim, czas trwania, siłę szczytową i – przy odpadnięciu – spadek wysokości, a dla całej sesji maksymalną wysokość (stanowisko, długość drogi), maksymalną siłę i profil wysokości co 1 s. Te same reguły ma aplikacja (`lib/recording/heightline.ts`).

| tryb | co zapisuje w pamięci | podgląd na żywo w aplikacji |
|---|---|---|
| zwykły (domyślny) | zdarzenia z parametrami, profil 1 Hz, podsumowanie (kilka KB na sesję) | nie (tylko zdarzenia i stan) |
| deweloperski | to samo + surowe próbki 20 Hz i wyniki modelu (dane do uczenia) | tak |

Tryb ustawia aplikacja (`MODE:DEV` / `MODE:USER`, zależnie od konta) i urządzenie pamięta go po wyłączeniu. Telefon pobiera przejście komendą `GETSUM:<uid>` (podsumowanie, zdarzenia, profil), po zapisaniu przejścia wysyła `DONE:<uid>`, a po odrzuceniu `DEL:<uid>`. Opis komunikatów: `include/Protocol.h`. Sesje zapisane przez firmware 2.0 (format „RSL1”) są przy pierwszym starcie 2.1 usuwane.


## Scenariusze w `belayer-demo`

Goły devkit ESP32 udaje wspinacza, odtwarzając oznaczone fragmenty nagrań z `src/test_data.h`, z ciągłą wysokością od 0 m. W Serial Monitorze (`pio device monitor`, echo i koniec linii ustawione w `platformio.ini`): `s` + Enter – lista, `s 2` + Enter – wybór scenariusza. Wybór niczego nie uruchamia: obowiązuje od następnej sesji, którą zaczyna aplikacja albo przycisk BOOT; scenariusz kończy ją sam. Wybór trwa do restartu ESP (potem znowu 0).

| nr | scenariusz | czego się spodziewać (wg etykiet nagrań) |
|---|---|---|
| 0 | pętla | wszystkie nagrania po kolei, bez końca (domyślny) |
| 1 | czyste | 7 wpinek, bez odpadnięć i bloków, ok. 2 min, ok. 9 m |
| 2 | odpadnięcia | 2 odpadnięcia, 3 wpinki, ok. 2 min |
| 3 | blok | 2 bloki, 2 wpinki, ok. 80 s |
| 4 | krótka lina | 2 krótkie liny, 5 wpinek, ok. 80 s |
| 5 | utrata łączności | jak „czyste” + 8 s bez zasięgu w 40. sekundzie: 3 s próbek ginie, 5 s dochodzi z opóźnieniem |
| 6 | mieszane | odpadnięcie, blok, krótka lina, 5 wpinek, ok. 2:45 |

Model może się pomylić względem etykiet – różnice są informacją o modelu, nie błędem demo. Komendy z telefonu (`MODE`, `GETSUM`, `DONE`, `DEL`) widać w logu jako `[TRYB]` / `[TEL]`.
## Wgrywanie (PlatformIO)

`pio run -e belayer -t upload`. Pierwsze wgranie zmienia podział pamięci (`partitions.csv`: program 1,94 MB, log 2 MB), a pierwsze uruchomienie formatuje pamięć logów i trwa kilka sekund dłużej.

**Radio:** wbudowane w ESP32 (ESP-NOW, tryb Long Range). Bez kolejki, potwierdzeń i ponawiania: dane z przerwy w łączności przepadają, a po powrocie od razu są bieżące. Po zmianie `LinkPacket.h` wgraj oba urządzenia. Opis: README w `IOT-climber`.

**Bez wspinacza i radia:** `pio run -e belayer-demo -t upload` na dowolnym ESP32. Program odtwarza prawdziwe nagrania zamiast odbierać radio (pierwsze odpadnięcie po ok. 15 s), a sesję zaczyna i kończy aplikacja albo krótkie wciśnięcie BOOT. Sprawdza BLE, model, log i pobieranie. Przed użyciem z prawdziwym wspinaczem trzeba wgrać z powrotem `belayer`.

W `belayer-demo` można też wpisać w Serial Monitorze `t <plik> <próbka>`, żeby uruchomić model na wybranym oknie nagrania. `e fall`, `e clip`, `e shortRope` odtwarzają dźwięki także w zwykłym programie.

## Co sygnalizuje

| zdarzenie | ekran | dźwięk |
|---|---|---|
| odpadnięcie | czerwony | 2 długie, powtarzane co 2,5 s, gdy trwa |
| krótka lina | żółty | 3 krótkie, powtarzane co 2,5 s, gdy trwa |
| wpinka | niebieski | 1 krótki |
| blok | żółty | – |

Progi, liczba potwierdzeń i dźwięk każdej klasy są w `src/EventRules.h`. Model patrzy na okno 3 s, więc sygnał przychodzi po zdarzeniu, a po starcie sesji i po dłuższej przerwie w łączności (ponad 3 zgubione próbki z rzędu) wykrywanie rusza dopiero po 3 s. To pomoc, nie zabezpieczenie.

## Struktura

| plik | rola |
|---|---|
| `include/LinkPacket.h`, `include/EspNowRadio.h`, `include/Protocol.h` | protokoły; **identyczne** w `IOT-climber` |
| `include/Config.h` | piny, radio, czasy, przelicznik siły dla modelu |
| `RadioReceiver`, `PacketReader.h` | odbiór pakietów, sygnał obecności i komendy dla wspinacza |
| `DemoClimber` | udawany wspinacz dla `belayer-demo` |
| `FeatureExtractor`, `GapFiller.h`, `EventDetector` | cechy, uzupełnianie krótkich luk, model |
| `EventManager`, `EventRules.h` | wyniki modelu → zdarzenia z początkiem i końcem |
| `SessionStats.h` | parametry zdarzeń, podsumowanie sesji, profil wysokości 1 Hz |
| `SessionLog`, `LogFormat.h` | sesje w LittleFS: zdarzenia z parametrami, profil, podsumowanie; w trybie deweloperskim też próbki (ok. 40 minut) |
| `BleLink`, `Messages.h`, `Downloader` | aplikacja: podgląd, komendy, pobieranie sesji |
| `Display`, `Buzzer`, `StatusLed` | sygnalizacja |
| `main.cpp` | stan sesji i połączenie całości |

## Testy na komputerze

```bash
make -C test/host logic   # pakiety, luki, zdarzenia, format logu
make -C test/host stats   # parametry przejścia (to samo syntetyczne przejście co test w aplikacji)
make -C test/host model   # prawdziwy model na nagraniach: wykryte zdarzenia i fałszywe alarmy
```

`test/host/` nie jest częścią firmware. 
## Podmiana modelu

Podmień zawartość `lib/ClimbingEvents/src` na eksport z Edge Impulse (biblioteka Arduino). Długość okna i nazwa pliku `*_inferencing_*.h` nie mają znaczenia, kod bierze je z modelu. Klasy, 8 kanałów i 20 Hz muszą zostać te same, inaczej kompilacja albo start programu zgłosi błąd. Potem uruchom `make -C test/host model` i sprawdź, czy progi nadal pasują.
