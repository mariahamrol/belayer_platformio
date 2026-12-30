#pragma once
// Wysyła zapisaną sesję do telefonu porcjami, bez wstrzymywania pętli (radio dalej działa).
#include "BleLink.h"
#include "SessionLog.h"

class Downloader {
 public:
  Downloader(SessionLog& log, BleLink& ble) : log_(log), ble_(ble) {}
  bool active() const { return active_; }
  bool start(uint32_t uid, uint32_t fromSeq);
  void cancel();
  void pump();  // najwyżej jedno powiadomienie na wywołanie

 private:
  bool nextRecord(LogFormat::Record& out);
  struct Batch {
    uint8_t count = 0;
    uint8_t frame[Proto::frameSize(Proto::MAX_SAMPLES_PER_FRAME)];
  };
  bool addToBatch(Batch& b, const void* body, size_t size, uint8_t limit);  // true = pełna
  void sendBatch(Batch& b, uint8_t type, size_t size);

  SessionLog& log_;
  BleLink& ble_;
  bool active_ = false, hasPending_ = false;
  uint32_t uid_ = 0, from_ = 0, nextSendMs_ = 0;
  uint8_t tag_ = 0;
  fs::File file_;
  LogFormat::Parser parser_;
  LogFormat::Record pending_;
  uint8_t chunk_[512];
  size_t chunkLen_ = 0, chunkPos_ = 0;
  Batch samples_, predictions_;
};
