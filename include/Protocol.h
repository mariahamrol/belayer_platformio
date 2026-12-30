#pragma once
// RopeSync – format próbki i protokół BLE v2 (urządzenie asekurującego -> aplikacja).
// TEN PLIK MUSI BYĆ IDENTYCZNY w IOT-climber/include i belayer_platformio/include
// i zgadzać się z lib/ble/protocol.ts w aplikacji. Nie zależy od Arduino (test/host).
//
// Wspinacz używa stąd tylko WireSample (przesyłanej przez ESP-NOW, patrz LinkPacket.h).
// Asekurujący przekazuje próbki do telefonu bez zmian.
//
// Jedna charakterystyka BLE: ESP wysyła NOTIFY, telefon pisze komendy tekstowe.
//
// RAMKA BINARNA (pierwszy bajt < 0x20), little-endian:
//   [0] typ: 0x01 próbki na żywo, 0x02 próbki z pamięci (GET), 0x03 wyniki modelu
//   [1] wersja protokołu (2)
//   [2] liczba rekordów w ramce
//   [3] znacznik sesji (zmienia się przy START/STOP)
//   [4..] próbki po 37 B (WireSample) albo wyniki modelu po 10 B (Prediction)
//
// PRÓBKA (37 B) – 20 razy na sekundę. Szybsze czujniki są uśredniane w oknie 50 ms,
// wolniejsze (HX711 10 SPS) powtarzają ostatnią wartość z wyzerowanym bitem *_FRESH.
//   uint32 seq          numer próbki od startu sesji (luka = zgubiona próbka)
//   uint32 t_ms         czas ESP od startu sesji [ms] (koniec okna uśredniania)
//   uint8  status       bity StatusBits
//   int32  load_raw     surowy odczyt HX711 (BEZ tary; tara i skala w komunikacie CAL)
//   int16  ax, ay, az   przyspieszenie z grawitacją, układ czujnika      [0.01 m/s^2]
//   int16  gx, gy, gz   prędkość kątowa, układ czujnika                  [1/16 deg/s]
//   int16  qw,qx,qy,qz  orientacja WZGLĘDEM odniesienia z CAL (jednostk.) [1/16384]
//   float  pressure_pa  ciśnienie [Pa]; wysokość względna = f(pressure, p0 z CAL)
//
// WYNIK MODELU (10 B) – 4 razy na sekundę w trakcie sesji:
//   uint32 t_ms         koniec okna modelu, oś czasu próbek
//   uint8  p[5]         prawdopodobieństwa 0..255: block, climbing, clip, fall, shortRope
//   uint8  flags        bit 0: dane spóźnione (tylko sesje ze starszych wersji programu)
//
// KOMUNIKATY TEKSTOWE ESP -> telefon (<uid> = 8 znaków hex, numer sesji w pamięci urządzenia):
//   SESSION:<uid>:<znacznik>:<NEW|RUN>:<start_unix_ms>:<Hz>:<firmware>
//        NEW = sesja właśnie się zaczęła (przycisk albo aplikacja), RUN = trwa (po połączeniu).
//   ACK:START:<znacznik>:<Hz>:<firmware>
//   ACK:STOP:<znacznik>:<wysłane próbki>:<przepełnienia>
//   ACK:RATE:<Hz>      ACK:TARE
//   INFO:<wersja protokołu>:<Hz>:<firmware>           (odpowiedź na INFO)
//   CAL:<znacznik>:<t_ms>:<load_tare_raw>:<load_counts_per_n>:<p0_pa>:<ref_qw>:<ref_qx>:<ref_qy>:<ref_qz>:<temp_c>
//        punkt odniesienia obowiązujący od t_ms; pole puste = nieznane.
//   LINK:<0|1>:<uzupełnione próbki>                   łączność ze wspinaczem
//   EVT:<znacznik>:<nr>:<etykieta>:<t_start>:<t_end>:<pewność 0-100>:<dźwięk 0|1>
//        zdarzenie wykryte przez model; puste t_end = jeszcze trwa, potem ten sam nr z końcem.
//   SES:<uid>:<start_unix_ms>:<czas_ms>:<próbki>:<zdarzenia>:<pobrana 0|1>:<przerwana 0|1>
//       :<maks. wysokość cm>:<wpinki>:<odpadnięcia>:<bloki>:<krótka lina>   SES_END
//   META:<próbki>:<uid>:<znacznik>:<start_unix_ms>:<Hz>:<przerwana 0|1>:<firmware>   END:<uid>
//   ERR:NO_CLIMBER   ERR:BUSY   ERR:NOT_FOUND
//   start_unix_ms = 0: urządzenie nie znało daty (telefon nie był podłączony od włączenia).
//
// PODSUMOWANIE SESJI (asekurujący, firmware 2.1+; odpowiedź na GETSUM) – parametry liczy urządzenie:
//   SUM:<uid>:<start_unix_ms>:<czas_ms>:<maks. wysokość cm>:<czas maks. wysokości ms>:<maks. siła N>
//       :<czas maks. siły ms>:<min. wysokość cm>:<zdarzenia>:<utracone %>:<flagi>:<firmware>
//       flagi: 1 przerwana, 2 surowe dane (tryb deweloperski), 4 symulacja
//   EV:<uid>:<nr>:<etykieta>:<t_start_ms>:<t_end_ms>:<wysokość cm>:<siła maks. N>:<spadek cm>:<pewność>:<dźwięk>
//       wysokość = tuż przed zdarzeniem; spadek tylko dla fall; ten sam nr może przyjść ponownie (bierz ostatni)
//   PRF:<uid>:<pierwsza sekunda>:<cm>,<cm>,...      profil wysokości 1 Hz (kolejne sekundy)
//   END:<uid>:<liczba EV>
//   ACK:DEL:<uid>   ACK:MODE:<DEV|USER>
//   INFO:<wersja>:<Hz>:<firmware>:<DEV|USER>:sum    ("sum" = urządzenie obsługuje GETSUM, DEL, MODE)
//   Puste pole = nieznane (brak barometru / tensometru).
//
// KOMENDY telefon -> ESP: START, STOP, TARE, INFO, TIME:<unix_ms>, LIST, GET:<uid>:<od_seq>,
//   DONE:<uid> (telefon zapisał sesję, urządzenie może ją usunąć, gdy zabraknie miejsca), RATE:<Hz> (zawsze 20),
//   SYNC (najnowsza sesja; zgodność ze starszą aplikacją),
//   GETSUM:<uid> (podsumowanie), DEL:<uid> (usuń sesję odrzuconą w aplikacji),
//   MODE:DEV / MODE:USER (deweloperski: surowe próbki i podgląd na żywo; zwykły: tylko podsumowania)

#include <stdint.h>
#include <stddef.h>

namespace Proto {

constexpr uint8_t VERSION = 2;
constexpr uint8_t FRAME_LIVE = 0x01;
constexpr uint8_t FRAME_SYNC = 0x02;
constexpr uint8_t FRAME_PREDICTION = 0x03;
constexpr size_t HEADER_SIZE = 4;
constexpr size_t SAMPLE_SIZE = 37;
// 4 + 6 * 37 = 226 B (MTU >= 229). Domyślnie wysyłamy po 2 (ramka 78 B, MTU >= 81),
// czyli 10 powiadomień/s przy 20 Hz i ok. 100 ms opóźnienia podglądu.
constexpr uint8_t MAX_SAMPLES_PER_FRAME = 6;

// Skale wartości całkowitych (natywne jednostki BNO055)
constexpr float ACCEL_LSB_PER_MS2 = 100.0f;  // 1 LSB = 0.01 m/s^2
constexpr float GYRO_LSB_PER_DPS = 16.0f;    // 1 LSB = 1/16 deg/s
constexpr float QUAT_LSB = 16384.0f;         // 1 LSB = 1/16384

namespace StatusBits {
constexpr uint8_t LOAD_OK = 1u << 0;     // tensometr działa (wartość load_raw ważna)
constexpr uint8_t IMU_OK = 1u << 1;      // BNO055 działa (ax..qz ważne)
constexpr uint8_t BARO_OK = 1u << 2;     // BMP280 działa (pressure_pa ważne)
constexpr uint8_t LOAD_FRESH = 1u << 3;  // w tym oknie przyszedł nowy odczyt HX711 (0 = powtórzony)
constexpr uint8_t IMU_FRESH = 1u << 4;   // nowy odczyt IMU w oknie
constexpr uint8_t BARO_FRESH = 1u << 5;  // nowy odczyt barometru w oknie
constexpr uint8_t REF_OK = 1u << 6;      // kwaternion jest względny (jest odniesienie z CAL)
constexpr uint8_t SIMULATED = 1u << 7;   // dane wygenerowane przez symulator, NIE z czujników
}  // namespace StatusBits

#pragma pack(push, 1)
struct WireSample {
  uint32_t seq;
  uint32_t t_ms;
  uint8_t status;
  int32_t load_raw;
  int16_t ax, ay, az;
  int16_t gx, gy, gz;
  int16_t qw, qx, qy, qz;
  float pressure_pa;
};
struct Prediction {
  uint32_t t_ms;
  uint8_t p[5];
  uint8_t flags;
};
struct FrameHeader {
  uint8_t type;
  uint8_t version;
  uint8_t count;
  uint8_t session;
};
#pragma pack(pop)

static_assert(sizeof(WireSample) == SAMPLE_SIZE, "WireSample musi mieć 37 B – aplikacja parsuje ten układ");
static_assert(sizeof(Prediction) == 10, "Prediction musi mieć 10 B – aplikacja parsuje ten układ");
static_assert(sizeof(FrameHeader) == HEADER_SIZE, "Nagłówek musi mieć 4 B");

constexpr uint8_t PREDICTION_LATE = 1u << 0;

constexpr size_t frameSize(uint8_t count) { return HEADER_SIZE + count * SAMPLE_SIZE; }

// Zaokrąglenie z nasyceniem do int16 (wartość spoza zakresu nie "przewinie się" na przeciwny znak)
inline int16_t toI16(float value, float lsb) {
  float v = value * lsb;
  if (!(v == v)) return 0;  // NaN
  if (v > 32767.0f) return 32767;
  if (v < -32768.0f) return -32768;
  return static_cast<int16_t>(v < 0 ? v - 0.5f : v + 0.5f);
}

}  // namespace Proto
