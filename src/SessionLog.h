#pragma once
// Log sesji w pamięci flash (LittleFS): /s/<nr>.d = rekordy, /s/<nr>.m = opis sesji.
#include <Arduino.h>
#include <FS.h>
#include <vector>
#include "EventManager.h"
#include "LogFormat.h"
#include "SessionStats.h"

struct SessionMeta {
  // "RSL2": opis sesji z podsumowaniem (pliki "RSL1" ze starszego firmware są przy starcie usuwane)
  static constexpr uint32_t MAGIC = 0x324C5352;
  // RAW = sesja ma surowe próbki i wyniki modelu (tryb deweloperski)
  static constexpr uint8_t ENDED = 1, DOWNLOADED = 2, INTERRUPTED = 4, NO_SPACE = 8, RAW = 16;
  uint32_t magic = MAGIC;
  uint32_t uid = 0;  // losowy numer, po którym telefon rozpoznaje sesję
  uint32_t fileNo = 0;
  uint32_t bootId = 0;
  uint32_t startMillis = 0;
  int64_t startUnixMs = 0;  // 0 = data nieznana
  uint32_t durationMs = 0;
  uint32_t sentSamples = 0;  // ile próbek nadał wspinacz
  uint32_t samples = 0;      // ile jest w pliku
  uint16_t events = 0;
  uint16_t overruns = 0;
  uint8_t tag = 0;
  uint8_t rateHz = 20;
  uint8_t flags = 0;
  char firmware[21] = {0};
  uint32_t receivedSamples = 0;  // ile próbek doszło od wspinacza (straty = sentSamples - receivedSamples)
  Stats::Summary summary;        // wysokość, siła, liczba zdarzeń według typu
};

class SessionLog {
 public:
  bool begin();
  bool available() const { return ok_; }
  // Zegar z telefonu; uzupełnia też daty sesji zaczętych od włączenia urządzenia
  void setUnixTime(int64_t unixMs);

  // raw = zapisuj też surowe próbki i wyniki modelu (tryb deweloperski)
  bool start(uint8_t tag, uint8_t rateHz, const char* firmware, bool raw);
  bool active() const { return active_; }
  SessionMeta& current() { return meta_; }  // opis trwającej (lub ostatniej) sesji
  void sample(const Proto::WireSample& s);
  void cal(uint32_t tMs, const Link::CalPayload& c);
  void prediction(const Proto::Prediction& p);
  void eventParams(const Stats::EventParams& e);
  void profile(uint16_t second, int16_t heightCm);
  void setSummary(const Stats::Summary& s) { meta_.summary = s; }
  void end(uint32_t sentSamples, uint16_t overruns, bool interrupted);
  void maintain();  // okresowy zapis i pilnowanie miejsca – wołać w loop()

  const std::vector<SessionMeta>& sessions() const { return sessions_; }
  const SessionMeta* find(uint32_t uid) const;
  void markDownloaded(uint32_t uid);
  bool remove(uint32_t uid);  // sesja odrzucona przez użytkownika (DEL); trwającej nie usuwa
  fs::File openData(const SessionMeta& m);
  bool full() const { return active_ && (meta_.flags & SessionMeta::NO_SPACE); }

 private:
  void append(uint8_t type, const void* body, size_t len);
  void flushBuffer();
  void writeMeta(const SessionMeta& m);
  void removeSession(size_t index);
  bool ensureSpace(size_t bytes);
  void recover(SessionMeta& m);
  static String path(uint32_t fileNo, char kind);

  bool ok_ = false, active_ = false;
  int64_t unixOffsetMs_ = 0;  // unix = millis() + offset; 0 = nieznany
  uint32_t bootId_ = 0, nextNo_ = 1, nextSyncMs_ = 0;
  SessionMeta meta_;
  fs::File file_;
  std::vector<SessionMeta> sessions_;
  uint8_t buffer_[2048];
  size_t buffered_ = 0;
};
