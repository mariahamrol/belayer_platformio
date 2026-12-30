#pragma once
// RopeSync – łączność ESP-NOW wspinacz <-> asekurujący (radio wbudowane w ESP32).
// TEN PLIK MUSI BYĆ IDENTYCZNY w IOT-climber/include i belayer_platformio/include.
//
// Liczy się czas, nie komplet danych: wspinacz co 50 ms wysyła jeden pakiet i o nim zapomina.
// Nie ma kolejki, potwierdzeń ani ponawiania. Pakiet zawiera wszystko, czego potrzeba do dalszej
// pracy (stan sesji, odniesienie, bieżąca próbka i kopie kilku poprzednich), więc po przerwie
// w łączności wystarczy odebrać jeden.
//
// Asekurujący kilka razy na sekundę, niezależnie od pakietów, nadaje sygnał obecności (Beacon).
// Po nim wspinacz poznaje, że jest łączność; w nim też idą komendy z aplikacji.
#include <stddef.h>
#include <stdint.h>
#include "Protocol.h"

namespace Link {
constexpr uint8_t DATA_MAGIC = 0x53, BEACON_MAGIC = 0x42, VERSION = 3;
constexpr uint8_t CHANNEL = 6;        // Wi-Fi 1..13, ten sam po obu stronach
constexpr uint16_t NETWORK = 0xC1B1;  // inna wartość = drugi, niezależny zestaw urządzeń
constexpr uint8_t MAX_SAMPLES = 5;    // bieżąca + najwyżej 4 kopie

#pragma pack(push, 1)
// Układ CalPayload jest też zapisywany w logu sesji (LogFormat.h) – nie zmieniać
struct CalPayload {
  uint8_t flags;  // CalFlags
  uint8_t calId;  // zmienia się przy każdym nowym odniesieniu
  int32_t loadTareRaw;
  float loadCountsPerN;
  float p0Pa;
  int16_t qw, qx, qy, qz;  // [1/16384]
  int16_t tempCentiC;      // [0.01 st. C]
};

struct StatusPayload {
  uint8_t flags;      // StatusFlags
  uint8_t lastCmdId;  // numer ostatniej wykonanej komendy
  uint8_t rateHz;
  uint8_t sensors;  // StatusBits ostatniej próbki
  uint16_t overruns;
  // Ostatnio zakończona sesja (ważne z flagą ENDED): asekurujący pozna długość także po przerwie
  uint8_t endedSession;
  uint32_t endedSamples;
  char firmware[10];  // bez zera na końcu, jeśli zajmuje całość
};

struct PacketHeader {
  uint8_t magic, version;
  uint16_t network;
  uint16_t packet;      // rośnie o 1; z luk asekurujący liczy straty
  uint8_t session;      // znacznik numeracji próbek, zmienia się przy START i STOP
  uint8_t sampleCount;  // za nagłówkiem: WireSample od najstarszej do bieżącej
  uint32_t calTms;      // od kiedy obowiązuje cal
  StatusPayload status;
  CalPayload cal;
};

struct Beacon {
  uint8_t magic, version;
  uint16_t network;
  uint8_t cmdId;  // 0 = brak komendy; ta sama jest powtarzana, aż wspinacz odeśle jej numer
  uint8_t command;
  int8_t rssi;              // z jaką siłą asekurujący słyszy wspinacza [dBm]
  uint8_t receivedPercent;  // ile pakietów ostatnio doszło
};
#pragma pack(pop)

namespace CalFlags {
constexpr uint8_t LOAD = 1u << 0, SCALE = 1u << 1, PRESSURE = 1u << 2, QUAT = 1u << 3, TEMP = 1u << 4;
}
namespace StatusFlags {
constexpr uint8_t SESSION = 1u << 0;    // trwa sesja
constexpr uint8_t SIMULATED = 1u << 1;  // dane z symulatora
constexpr uint8_t TARING = 1u << 2;     // zaraz tara i start
constexpr uint8_t ENDED = 1u << 3;      // pola ended* są ważne
}
namespace Command {
constexpr uint8_t START = 1, STOP = 2, TARE = 3;
}

constexpr size_t MAX_PACKET = sizeof(PacketHeader) + MAX_SAMPLES * sizeof(Proto::WireSample);
static_assert(MAX_PACKET <= 250, "ESP-NOW: maksymalnie 250 bajtow");
static_assert(sizeof(CalPayload) == 24, "CalPayload jest w plikach sesji");
}  // namespace Link
