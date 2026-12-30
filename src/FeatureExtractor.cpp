#include "FeatureExtractor.h"
#include <math.h>
#include "Config.h"

using namespace Link;

bool FeatureExtractor::calibrated() const {
  constexpr uint8_t needed = CalFlags::LOAD | CalFlags::SCALE | CalFlags::PRESSURE;
  return (cal_.flags & needed) == needed && cal_.loadCountsPerN > 0.0f && cal_.p0Pa > 30000.0f;
}

bool FeatureExtractor::forceNewtons(const Proto::WireSample& s, float& out) const {
  constexpr uint8_t needed = CalFlags::LOAD | CalFlags::SCALE;
  if ((cal_.flags & needed) != needed || !(cal_.loadCountsPerN > 0) || !(s.status & Proto::StatusBits::LOAD_OK)) return false;
  out = static_cast<float>(static_cast<int64_t>(s.load_raw) - cal_.loadTareRaw) / cal_.loadCountsPerN;
  return true;
}

bool FeatureExtractor::altitude(const Proto::WireSample& s, float& out) const {
  if (!(cal_.flags & CalFlags::PRESSURE) || !(cal_.p0Pa > 0) || !(s.status & Proto::StatusBits::BARO_OK) ||
      !(s.pressure_pa > 0))
    return false;
  // Ten sam wzór co w aplikacji (lib/recording/derive.ts), z której pochodzą dane treningowe
  out = 44330.0f * (1.0f - powf(s.pressure_pa / cal_.p0Pa, 1.0f / 5.255f));
  return true;
}

bool FeatureExtractor::convert(const Proto::WireSample& s, float out[AXES]) const {
  if (!calibrated() || !(s.status & Proto::StatusBits::IMU_OK)) return false;
  // Dokładnie 8 kanałów z EI_CLASSIFIER_FUSION_AXES_STRING
  out[0] = s.ax / Proto::ACCEL_LSB_PER_MS2;
  out[1] = s.ay / Proto::ACCEL_LSB_PER_MS2;
  out[2] = s.az / Proto::ACCEL_LSB_PER_MS2;
  out[3] = s.gx / Proto::GYRO_LSB_PER_DPS;
  out[4] = s.gy / Proto::GYRO_LSB_PER_DPS;
  out[5] = s.gz / Proto::GYRO_LSB_PER_DPS;
  if (!forceNewtons(s, out[6]) || !altitude(s, out[7])) return false;
  out[6] *= Config::MODEL_FORCE_FACTOR;
  for (int i = 0; i < AXES; i++)
    if (!isfinite(out[i])) return false;
  return true;
}
