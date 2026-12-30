#pragma once
#include <stdint.h>
namespace Config {
// --- Identyfikacja (telefon łączy się tylko z tym urządzeniem) ---
constexpr const char* BLE_NAME = "RopeSync";
constexpr const char* FIRMWARE_VERSION = "2.0.0";

// --- Piny ---
constexpr int TFT_CS = 5, TFT_DC = 2, TFT_RST = 4;
constexpr int SPI_SCK = 18, SPI_MISO = 19, SPI_MOSI = 23;  // ekran
constexpr int NRF_CE = 16, NRF_CSN = 17;  // nieużywany moduł nRF24, trzymany w uśpieniu
constexpr int BLUE_LED_PIN = 27;  // łączność ze wspinaczem
constexpr bool BLUE_LED_ACTIVE_HIGH = true;
constexpr int BUZZER_PIN = 26;
// Pin ESP32 daje najwyżej ok. 40 mA. Buzzer magnetyczny musi mieć tranzystor i diodę;
// buzzer piezo może być podłączony bezpośrednio.
constexpr bool BUZZER_ENABLED = true;

// --- Radio ESP-NOW (kanał i sieć: LinkPacket.h) ---
constexpr uint32_t CONNECTION_TIMEOUT_MS = 1500;     // tyle bez pakietu wspinacza = brak łączności
constexpr uint32_t BEACON_INTERVAL_MS = 250;         // sygnał obecności dla wspinacza
constexpr uint32_t BEACON_COMMAND_INTERVAL_MS = 80;  // częściej, gdy czeka komenda z telefonu

// --- Sesja ---
constexpr uint32_t SAMPLE_INTERVAL_MS = 50;
constexpr uint32_t START_TIMEOUT_MS = 2500;       // telefon czeka na ACK:START 3 s
constexpr uint32_t STOP_OFFLINE_MS = 1500;        // STOP bez łączności: zamykamy sesję po swojej stronie
constexpr uint32_t SESSION_LOST_MS = 120000;      // tyle ciszy ze strony wspinacza kończy sesję

// --- Model ---
// Dane treningowe powstały przy LOAD_COUNTS_PER_N = 500, a tensometr ma teraz skalę 445,16.
// Model musi dostać siłę w "swoich" jednostkach: N * 445,16 / 500. Po ponownym uczeniu na danych
// ze skalą 445,16 ustaw 1.0f. Na telefonie i w logach siła jest w prawdziwych niutonach.
constexpr float MODEL_FORCE_FACTOR = 445.16017f / 500.0f;
constexpr uint8_t AI_STEP_SAMPLES = 5;    // wynik co 250 ms
constexpr uint8_t MAX_GAP_SAMPLES = 3;    // tyle brakujących próbek uzupełniamy interpolacją

// --- Log w pamięci flash ---
constexpr uint32_t LOG_SYNC_MS = 10000;         // po zaniku zasilania tracimy najwyżej tyle
constexpr uint32_t LOG_RESERVE_BYTES = 96 * 1024;  // miejsce tylko na zdarzenia i wyniki modelu

// --- BLE ---
constexpr uint8_t LIVE_SAMPLES_PER_FRAME = 2;
constexpr uint8_t GET_SAMPLES_PER_FRAME = 4;  // ramka 152 B (mieści się w MTU iOS 185)
constexpr uint32_t GET_FRAME_INTERVAL_MS = 8;

constexpr uint32_t DISPLAY_INTERVAL_MS = 200;
constexpr uint32_t SERIAL_INTERVAL_MS = 2000;
}  // namespace Config
