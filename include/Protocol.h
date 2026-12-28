#pragma once
#include <stdint.h>
#include <stddef.h>
// Skopiowane z IOT-climber/include/Protocol.h (WireSample) bez modyfikacji formatu.
namespace Proto {
constexpr uint8_t VERSION = 2;
namespace StatusBits {
constexpr uint8_t LOAD_OK=1u<<0, IMU_OK=1u<<1, BARO_OK=1u<<2;
constexpr uint8_t LOAD_FRESH=1u<<3, IMU_FRESH=1u<<4, BARO_FRESH=1u<<5;
constexpr uint8_t REF_OK=1u<<6, SIMULATED=1u<<7;
}
#pragma pack(push,1)
struct WireSample {
 uint32_t seq;
 uint32_t t_ms;
 uint8_t status;
 int32_t load_raw;
 int16_t ax,ay,az;
 int16_t gx,gy,gz;
 int16_t qw,qx,qy,qz;
 float pressure_pa;
};
#pragma pack(pop)
static_assert(sizeof(WireSample)==37, "WireSample musi miec 37 B");
constexpr float ACCEL_LSB_PER_MS2=100.0f;
constexpr float GYRO_LSB_PER_DPS=16.0f;
constexpr float QUAT_LSB=16384.0f;
}
