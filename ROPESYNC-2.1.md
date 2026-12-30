# Gałąź `ropesync-2.1` – co się zmieniło i jak z tego korzystać

Dla: Marysi (łączność wspinacz–asekurant) · od: Szymona · stan: 30.12.2026

Gałąź wychodzi z `nrf-link` (commit `d123b9d`, „esp-now only”) i **nie zmienia warstwy radiowej**. Dochodzą rzeczy potrzebne aplikacji RopeSync: urządzenie samo liczy parametry przejścia, zapisuje krótkie podsumowanie sesji i oddaje je telefonowi, a wersja demo ma powtarzalne scenariusze do testów bez wspinacza.

## TL;DR

- Twoje pliki (`RadioReceiver.*`, `include/EspNowRadio.h`, `include/LinkPacket.h`, `src/PacketReader.h`) są **nietknięte** – pracuj na nich dalej na swojej gałęzi.
- Umowa między nami to **interfejs radia** (niżej). Dopóki go nie zmieniasz, połączenie gałęzi będzie proste.
- Wspólne miejsca, w których mogą wyjść konflikty: `src/main.cpp`, `include/Config.h` (wersja), `include/Protocol.h`, `platformio.ini`, `README.md`.

## Co nowego (firmware 2.1.0)

1. **Parametry przejścia liczone na urządzeniu** (`src/SessionStats.h`): dla każdego zdarzenia wysokość tuż przed nim (mediana surowych odczytów z 0,5 s), czas trwania, siła szczytowa, a przy odpadnięciu spadek wysokości; dla sesji maks. wysokość (stanowisko), maks. siła, min. wysokość i profil wysokości co 1 s. Te same reguły ma aplikacja – testy po obu stronach dają te same wyniki.
2. **Nowy format sesji w pamięci** (`SessionLog`, `LogFormat.h`, nagłówek „RSL2”): rekordy zdarzeń z parametrami (`V`), profilu (`H`) i podsumowanie w metadanych. Sesje zapisane przez 2.0 („RSL1”) są przy pierwszym starcie usuwane.
3. **Dwa tryby pracy**, ustawiane przez aplikację (`MODE:USER` / `MODE:DEV`) i pamiętane w NVS:
   - zwykły (domyślny): w pamięci tylko podsumowanie, zdarzenia i profil – kilka KB na sesję, bez podglądu na żywo,
   - deweloperski: dodatkowo surowe próbki 20 Hz i wyniki modelu (dane do uczenia) oraz podgląd na żywo – jak dotąd.
4. **Nowe komendy BLE** (opis w `include/Protocol.h`):
   - `GETSUM:<uid>` → `SUM` (podsumowanie), `EV` (zdarzenia z parametrami), `PRF` (profil), `END:<uid>:<liczba EV>`,
   - `DEL:<uid>` → `ACK:DEL:<uid>` (sesja odrzucona w aplikacji),
   - `MODE:DEV|USER` → `ACK:MODE:…`,
   - `SES` (lista sesji) ma dodatkowo liczbę wpinek, odpadnięć, bloków i krótkich lin oraz maks. wysokość, `INFO` – tryb i znacznik `sum`.
5. **Log w Serial Monitorze**: `[TRYB]` i `[TEL]` pokazują, co zrobiła aplikacja (pobranie podsumowania, zapis, usunięcie, zmiana trybu).
6. **Scenariusze w `belayer-demo`** (goły devkit udaje wspinacza): `s` – lista, `s <nr>` – wybór dla następnej sesji, start z aplikacji albo przyciskiem BOOT, scenariusz sam kończy sesję. Scenariusze: czyste, odpadnięcia, blok, krótka lina, utrata łączności (8 s poza zasięgiem), mieszane – szczegóły w README.
7. **Komendy z Serial Monitora** składane do Entera (wcześniej limit 1 s gubił np. `s 2`); `monitor_echo` i `monitor_eol` w `platformio.ini`.

## Umowa: interfejs radia

`main.cpp` używa obiektu `radio` (w zwykłym buildzie `RadioReceiver`, w demo `DemoClimber`) tylko przez te metody:

```cpp
bool begin();
bool ready() const;
bool poll(RadioMessage& out);      // jeden komunikat na wywołanie: Status, Cal albo Sample
void maintain();
bool connected() const;
uint32_t offlineMs() const;
void sendCommand(uint8_t command); // Link::Command::START / STOP / TARE
void cancelCommand();
bool commandPending() const;
uint8_t pendingCommand() const;
int signalDbm() const;
uint8_t receivedPercent() const;
```

oraz `RadioMessage` z `src/PacketReader.h`. Jeśli zmieniasz transport (nRF24, inny format pakietów), najprościej zostawić te sygnatury i `RadioMessage` – wtedy nic poza Twoimi plikami nie wymaga zmian. Jeśli musisz je zmienić, daj znać: `DemoClimber` udaje ten interfejs 1:1 i trzeba go będzie dopasować.

`include/LinkPacket.h` i `include/Protocol.h` muszą być **identyczne** w tym repo i w firmware wspinacza (`Szymonur/RopeSyncClimber`). `Protocol.h` w tej gałęzi ma już nowy opis komunikatów BLE – ta sama wersja jest w repo wspinacza.

## Jak przetestować

```bash
pio run -e belayer-demo -t upload && pio device monitor   # bez wspinacza, scenariusze: s, s 2 ...
pio run -e belayer -t upload                              # z prawdziwym wspinaczem
make -C test/host logic stats                             # testy na komputerze, bez ESP32
make -C test/host model scenario                          # model Edge Impulse na nagraniach (dłuższa kompilacja)
```

Aplikacja RopeSync (gałąź `dev`) po połączeniu sama ustawia tryb według konta; zwykłe konto pobiera podsumowania, konto deweloperskie – surowe dane.

## Jak potem połączyć

1. Gdy Twoja łączność jest gotowa, wypchnij swoją gałąź.
2. Pull request jednej do drugiej (albo obu do `main`). Konflikty są możliwe tylko w plikach z TL;DR – w `main.cpp` zwykle wystarczy wziąć Twoją inicjalizację i pętlę radia oraz moje części o sesji, BLE i statystykach.
3. Po połączeniu: `make -C test/host logic stats`, build obu środowisk i jedna sesja z prawdziwym wspinaczem.

Uwaga o modelu (dla Dawida): na nagraniach z `src/test_data.h` model daje sporo fałszywych zdarzeń (`make -C test/host model`: wpinki 14/28 przy 21 fałszywych, krótka lina 9 fałszywych, blok 7 fałszywych w 11 min), a przy bloku zgłasza też krótką linę przy napinaniu i luzowaniu liny. Scenariusze demo omijają te miejsca – po nowym modelu `make -C test/host scenario` pokaże, czy nadal pasują.
