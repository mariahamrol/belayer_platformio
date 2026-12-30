#pragma once
// Próbka radiowa -> 8 cech modelu. Odniesienie (tara, skala, p0) przychodzi ze wspinacza w CAL.
#include "LinkPacket.h"
#include "Protocol.h"

class FeatureExtractor {
 public:
  static constexpr int AXES = 8;
  void setCalibration(const Link::CalPayload& cal) { cal_ = cal; }
  void clearCalibration() { cal_ = Link::CalPayload(); }
  bool calibrated() const;
  bool convert(const Proto::WireSample& sample, float out[AXES]) const;
  // Prawdziwe niutony (ekran); false bez kalibracji
  bool forceNewtons(const Proto::WireSample& sample, float& out) const;
  bool altitude(const Proto::WireSample& sample, float& out) const;

 private:
  Link::CalPayload cal_{};
};
