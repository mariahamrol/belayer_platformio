#pragma once
#include <stdint.h>
namespace Config {
constexpr int TFT_CS=5, TFT_DC=2, TFT_RST=4;
constexpr int SPI_SCK=18, SPI_MISO=19, SPI_MOSI=23;
constexpr int NRF_CE=16, NRF_CSN=17;
constexpr uint8_t NRF_CHANNEL=76;
constexpr uint8_t NRF_ADDRESS[5]={'C','L','M','B','1'};
constexpr int BLUE_LED_PIN=27;
constexpr bool BLUE_LED_ACTIVE_HIGH=true;
constexpr int BUZZER_PIN=26;
// Wlacz TYLKO z tranzystorem sterujacym buzzerem oraz dioda zabezpieczajaca.
constexpr bool BUZZER_ENABLED=false;
// KALIBRACJA: przepisz z komunikatu Climber BLE CAL:<sesja>:<ms>:<tare>:<counts_per_n>:<p0_pa>:...
// Zera oznaczaja NIEZNANE; wtedy AI zostanie zablokowane (nie wolno zgadywac jednostek).
constexpr int32_t LOAD_TARE_RAW=0;
constexpr float LOAD_COUNTS_PER_N=0.0f;
constexpr float PRESSURE_REFERENCE_PA=0.0f;
// Jezeli naciag daje ujemne delta RAW, zamien na -1.0f.
constexpr float LOAD_DIRECTION=1.0f;
constexpr uint32_t CONNECTION_TIMEOUT_MS=1500;
constexpr uint32_t PART_TIMEOUT_MS=300;
constexpr uint32_t DISPLAY_INTERVAL_MS=200;
constexpr uint32_t SERIAL_INTERVAL_MS=1000;
constexpr uint32_t SAMPLE_INTERVAL_MS=50;
constexpr float AI_THRESHOLD=0.60f;
constexpr uint8_t AI_CONFIRM=1;
constexpr uint8_t AI_STEP_SAMPLES=5;
constexpr uint32_t EVENT_RETRIGGER_MS=2500;
}
