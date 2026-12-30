#pragma once
// Rozkłada pakiet wspinacza na komunikaty: stan, odniesienie, próbki od najstarszej.
// Bez zależności od Arduino.
#include <string.h>
#include "LinkPacket.h"

struct RadioMessage {
  enum Type : uint8_t { Status, Cal, Sample } type = Status;
  uint8_t session = 0;
  Link::StatusPayload status{};
  uint32_t calTms = 0;
  Link::CalPayload cal{};
  Proto::WireSample sample{};
};

class PacketReader {
 public:
  static bool valid(const uint8_t* data, size_t len) {
    Link::PacketHeader h;
    if (len < sizeof(h)) return false;
    memcpy(&h, data, sizeof(h));
    return h.magic == Link::DATA_MAGIC && h.version == Link::VERSION && h.network == Link::NETWORK &&
           h.sampleCount <= Link::MAX_SAMPLES && len == sizeof(h) + h.sampleCount * sizeof(Proto::WireSample);
  }
  void load(const uint8_t* data) {
    memcpy(&header_, data, sizeof(header_));
    memcpy(samples_, data + sizeof(header_), header_.sampleCount * sizeof(samples_[0]));
    step_ = 0;
  }
  bool next(RadioMessage& out) {
    if (step_ >= header_.sampleCount + 2) return false;
    out.session = header_.session;
    if (step_ == 0) { out.type = RadioMessage::Status; out.status = header_.status; }
    else if (step_ == 1) { out.type = RadioMessage::Cal; out.cal = header_.cal; out.calTms = header_.calTms; }
    else { out.type = RadioMessage::Sample; out.sample = samples_[step_ - 2]; }
    step_++;
    return true;
  }

 private:
  Link::PacketHeader header_{};
  Proto::WireSample samples_[Link::MAX_SAMPLES];
  uint8_t step_ = 255;
};
