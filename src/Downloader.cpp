#include "Downloader.h"
#include "Config.h"
#include "Messages.h"

bool Downloader::open(uint32_t uid) {
  cancel();
  const SessionMeta* m = log_.find(uid);
  if (!m) return false;
  file_ = log_.openData(*m);
  if (!file_) return false;
  uid_ = uid;
  tag_ = m->tag;
  parser_ = LogFormat::Parser();
  chunkLen_ = chunkPos_ = 0;
  samples_.count = predictions_.count = 0;
  hasPending_ = false;
  profileCount_ = 0;
  events_ = 0;
  active_ = true;
  nextSendMs_ = millis() + 30;
  return true;
}

bool Downloader::start(uint32_t uid, uint32_t fromSeq) {
  if (!open(uid)) return false;
  summary_ = false;
  from_ = fromSeq;
  ble_.sendText(Messages::meta(*log_.find(uid)));
  return true;
}

bool Downloader::startSummary(uint32_t uid) {
  if (!open(uid)) return false;
  summary_ = true;
  ble_.sendText(Messages::summary(*log_.find(uid)));
  return true;
}

bool Downloader::flushProfile() {
  if (profileCount_ == 0) return false;
  ble_.sendText(Messages::profileLine(uid_, profileFirst_, profile_, profileCount_));
  profileCount_ = 0;
  return true;
}

// Najwyżej jedno powiadomienie na wywołanie; rekordy surowych danych (sesje deweloperskie) są pomijane
void Downloader::pumpSummary() {
  for (uint16_t scanned = 0; scanned < 400; scanned++) {
    LogFormat::Record rec;
    if (!nextRecord(rec)) {
      nextSendMs_ = millis() + Config::GET_FRAME_INTERVAL_MS;
      if (flushProfile()) return;
      ble_.sendText("END:" + Messages::uidText(uid_) + ":" + String(events_));
      cancel();
      return;
    }
    if (rec.type == LogFormat::REC_EVENT_PARAMS) {
      nextSendMs_ = millis() + Config::GET_FRAME_INTERVAL_MS;
      events_++;
      ble_.sendText(Messages::eventParams(uid_, rec.as<Stats::EventParams>()));
      return;
    }
    if (rec.type == LogFormat::REC_PROFILE) {
      LogFormat::ProfileRecord p = rec.as<LogFormat::ProfileRecord>();
      // Luka w sekundach albo pełna linia - wysyłamy to, co zebrane, i zaczynamy nową
      const bool contiguous = profileCount_ > 0 && p.second == profileFirst_ + profileCount_;
      if (profileCount_ > 0 && (!contiguous || profileCount_ >= PROFILE_PER_LINE)) {
        nextSendMs_ = millis() + Config::GET_FRAME_INTERVAL_MS;
        flushProfile();
        profileFirst_ = p.second;
        profile_[profileCount_++] = p.heightCm;
        return;
      }
      if (profileCount_ == 0) profileFirst_ = p.second;
      profile_[profileCount_++] = p.heightCm;
    }
  }
  nextSendMs_ = millis();
}

void Downloader::cancel() {
  if (file_) file_.close();
  active_ = false;
}

bool Downloader::nextRecord(LogFormat::Record& out) {
  for (;;) {
    if (chunkPos_ >= chunkLen_) {
      int n = parser_.corrupted() ? 0 : file_.read(chunk_, sizeof(chunk_));
      if (n <= 0) return false;
      chunkLen_ = n;
      chunkPos_ = 0;
    }
    bool ready;
    chunkPos_ += parser_.feed(chunk_ + chunkPos_, chunkLen_ - chunkPos_, out, ready);
    if (ready) return true;
  }
}

bool Downloader::addToBatch(Batch& b, const void* body, size_t size, uint8_t limit) {
  memcpy(b.frame + Proto::HEADER_SIZE + b.count * size, body, size);
  return ++b.count >= limit;
}

void Downloader::sendBatch(Batch& b, uint8_t type, size_t size) {
  Proto::FrameHeader h = {type, Proto::VERSION, b.count, tag_};
  memcpy(b.frame, &h, sizeof(h));
  ble_.sendFrame(b.frame, Proto::HEADER_SIZE + b.count * size);
  b.count = 0;
}

void Downloader::pump() {
  if (!active_) return;
  if (!ble_.connected()) { cancel(); return; }
  if (static_cast<int32_t>(millis() - nextSendMs_) < 0) return;
  if (summary_) return pumpSummary();

  constexpr size_t SAMPLE = sizeof(Proto::WireSample), PREDICTION = sizeof(Proto::Prediction);
  // Pomijane próbki (telefon już je ma) czytamy porcjami, żeby nie zatrzymać radia
  for (uint16_t scanned = 0; scanned < 200; scanned++) {
    LogFormat::Record rec;
    if (hasPending_) {
      rec = pending_;
      hasPending_ = false;
    } else if (!nextRecord(rec)) {
      nextSendMs_ = millis() + Config::GET_FRAME_INTERVAL_MS;
      if (samples_.count > 0) return sendBatch(samples_, Proto::FRAME_SYNC, SAMPLE);
      if (predictions_.count > 0) return sendBatch(predictions_, Proto::FRAME_PREDICTION, PREDICTION);
      ble_.sendText("END:" + Messages::uidText(uid_));
      cancel();
      return;
    }

    nextSendMs_ = millis() + Config::GET_FRAME_INTERVAL_MS;
    switch (rec.type) {
      case LogFormat::REC_SAMPLE:
        if (rec.as<Proto::WireSample>().seq < from_) break;
        if (addToBatch(samples_, rec.body, SAMPLE, Config::GET_SAMPLES_PER_FRAME))
          return sendBatch(samples_, Proto::FRAME_SYNC, SAMPLE);
        break;
      case LogFormat::REC_PREDICTION:
        if (addToBatch(predictions_, rec.body, PREDICTION, 12))
          return sendBatch(predictions_, Proto::FRAME_PREDICTION, PREDICTION);
        break;
      case LogFormat::REC_CAL: {
        if (samples_.count > 0) {  // odniesienie musi dojść po próbkach, które je poprzedzają
          pending_ = rec;
          hasPending_ = true;
          return sendBatch(samples_, Proto::FRAME_SYNC, SAMPLE);
        }
        LogFormat::CalRecord c = rec.as<LogFormat::CalRecord>();
        return ble_.sendText(Messages::cal(tag_, c.tMs, c.cal));
      }
      case LogFormat::REC_EVENT:
        return ble_.sendText(Messages::event(tag_, rec.as<LogFormat::EventRecord>(), false));
      case LogFormat::REC_EVENT_PARAMS:
        return ble_.sendText(Messages::eventFromParams(tag_, rec.as<Stats::EventParams>()));
    }
  }
  nextSendMs_ = millis();
}
