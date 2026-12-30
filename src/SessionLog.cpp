#include "SessionLog.h"
#include <LittleFS.h>
#include <esp_random.h>
#include <algorithm>
#include "Config.h"

static constexpr const char* DIR_PATH = "/s";

String SessionLog::path(uint32_t fileNo, char kind) {
  char p[24];
  snprintf(p, sizeof(p), "%s/%06lu.%c", DIR_PATH, static_cast<unsigned long>(fileNo), kind);
  return String(p);
}

bool SessionLog::begin() {
  bootId_ = esp_random();
  ok_ = LittleFS.begin(true);  // pierwsze uruchomienie formatuje partycję (kilka sekund)
  if (!ok_) {
    Serial.println("[LOG] brak partycji LittleFS – sesje nie będą zapisywane w urządzeniu");
    return false;
  }
  if (!LittleFS.exists(DIR_PATH)) LittleFS.mkdir(DIR_PATH);

  fs::File dir = LittleFS.open(DIR_PATH);
  std::vector<uint32_t> orphans;
  for (fs::File f = dir.openNextFile(); f; f = dir.openNextFile()) {
    const String name = f.name();
    const uint32_t no = name.toInt();
    if (no >= nextNo_) nextNo_ = no + 1;
    if (!name.endsWith(".m")) continue;
    SessionMeta m;
    if (f.read(reinterpret_cast<uint8_t*>(&m), sizeof(m)) == sizeof(m) && m.magic == SessionMeta::MAGIC) {
      m.fileNo = no;
      sessions_.push_back(m);
    } else {
      orphans.push_back(no);
    }
  }
  dir.close();
  for (uint32_t no : orphans) {
    LittleFS.remove(path(no, 'm'));
    LittleFS.remove(path(no, 'd'));
  }
  std::sort(sessions_.begin(), sessions_.end(), [](const SessionMeta& a, const SessionMeta& b) { return a.fileNo < b.fileNo; });
  for (SessionMeta& m : sessions_)
    if (!(m.flags & SessionMeta::ENDED)) recover(m);
  Serial.printf("[LOG] sesje: %u, wolne: %lu KB\n", static_cast<unsigned>(sessions_.size()),
                static_cast<unsigned long>((LittleFS.totalBytes() - LittleFS.usedBytes()) / 1024));
  return true;
}

// Urządzenie zostało wyłączone w trakcie sesji: liczby odtwarzamy z pliku
void SessionLog::recover(SessionMeta& m) {
  fs::File f = openData(m);
  LogFormat::Parser parser;
  LogFormat::Record rec;
  uint8_t buf[256];
  m.samples = 0;
  m.events = 0;
  uint32_t lastSeq = 0;
  while (f && !parser.corrupted()) {
    int n = f.read(buf, sizeof(buf));
    if (n <= 0) break;
    size_t pos = 0;
    while (pos < static_cast<size_t>(n)) {
      bool ready;
      pos += parser.feed(buf + pos, n - pos, rec, ready);
      if (!ready) continue;
      if (rec.type == LogFormat::REC_SAMPLE) {
        Proto::WireSample s = rec.as<Proto::WireSample>();
        m.samples++;
        lastSeq = s.seq;
        m.durationMs = s.t_ms;
      } else if (rec.type == LogFormat::REC_EVENT) {
        m.events++;
      }
    }
  }
  if (f) f.close();
  m.sentSamples = m.samples > 0 ? lastSeq + 1 : 0;
  m.flags |= SessionMeta::ENDED | SessionMeta::INTERRUPTED;
  writeMeta(m);
}

void SessionLog::setUnixTime(int64_t unixMs) {
  if (unixMs < 1600000000000LL) return;
  unixOffsetMs_ = unixMs - static_cast<int64_t>(millis());
  if (active_ && meta_.startUnixMs == 0) {
    meta_.startUnixMs = unixOffsetMs_ + meta_.startMillis;
    writeMeta(meta_);
  }
  for (SessionMeta& m : sessions_) {
    if (m.startUnixMs == 0 && m.bootId == bootId_) {
      m.startUnixMs = unixOffsetMs_ + m.startMillis;
      writeMeta(m);
    }
  }
}

void SessionLog::writeMeta(const SessionMeta& m) {
  if (!ok_) return;
  fs::File f = LittleFS.open(path(m.fileNo, 'm'), "w");
  if (!f) return;
  f.write(reinterpret_cast<const uint8_t*>(&m), sizeof(m));
  f.close();
}

void SessionLog::removeSession(size_t index) {
  LittleFS.remove(path(sessions_[index].fileNo, 'd'));
  LittleFS.remove(path(sessions_[index].fileNo, 'm'));
  sessions_.erase(sessions_.begin() + index);
}

// Miejsce robimy, usuwając najstarsze sesje, które telefon już pobrał. Niepobranych nie ruszamy.
bool SessionLog::ensureSpace(size_t bytes) {
  while (LittleFS.totalBytes() - LittleFS.usedBytes() < bytes) {
    size_t i = 0;
    while (i < sessions_.size() && !(sessions_[i].flags & SessionMeta::DOWNLOADED)) i++;
    if (i == sessions_.size()) return false;
    Serial.printf("[LOG] usuwam pobraną sesję %08lx\n", static_cast<unsigned long>(sessions_[i].uid));
    removeSession(i);
  }
  return true;
}

bool SessionLog::start(uint8_t tag, uint8_t rateHz, const char* firmware) {
  if (active_) end(meta_.sentSamples, 0, true);
  meta_ = SessionMeta();
  do meta_.uid = esp_random(); while (meta_.uid == 0 || find(meta_.uid));
  meta_.fileNo = nextNo_++;
  meta_.bootId = bootId_;
  meta_.startMillis = millis();
  if (unixOffsetMs_ != 0) meta_.startUnixMs = unixOffsetMs_ + meta_.startMillis;
  meta_.tag = tag;
  meta_.rateHz = rateHz;
  strlcpy(meta_.firmware, firmware, sizeof(meta_.firmware));
  buffered_ = 0;
  active_ = true;
  if (!ok_) return false;
  // Ok. 0,8 KB/s: próbujemy zapewnić miejsce na 10 minut
  if (!ensureSpace(500 * 1024) && !ensureSpace(Config::LOG_RESERVE_BYTES)) meta_.flags |= SessionMeta::NO_SPACE;
  writeMeta(meta_);
  file_ = LittleFS.open(path(meta_.fileNo, 'd'), "w");
  nextSyncMs_ = millis() + Config::LOG_SYNC_MS;
  return static_cast<bool>(file_);
}

void SessionLog::flushBuffer() {
  if (buffered_ > 0 && file_ && file_.write(buffer_, buffered_) != buffered_) meta_.flags |= SessionMeta::NO_SPACE;
  buffered_ = 0;
}

void SessionLog::append(uint8_t type, const void* body, size_t len) {
  if (!active_ || !file_) return;
  if (buffered_ + 1 + len > sizeof(buffer_)) flushBuffer();
  buffer_[buffered_++] = type;
  memcpy(buffer_ + buffered_, body, len);
  buffered_ += len;
}

void SessionLog::sample(const Proto::WireSample& s) {
  if (!active_) return;
  meta_.sentSamples = s.seq + 1;
  meta_.durationMs = s.t_ms;
  if (!file_ || (meta_.flags & SessionMeta::NO_SPACE)) return;
  append(LogFormat::REC_SAMPLE, &s, sizeof(s));
  meta_.samples++;
}

void SessionLog::cal(uint32_t tMs, const Link::CalPayload& c) {
  LogFormat::CalRecord r = {tMs, c};
  append(LogFormat::REC_CAL, &r, sizeof(r));
}

void SessionLog::prediction(const Proto::Prediction& p) { append(LogFormat::REC_PREDICTION, &p, sizeof(p)); }

void SessionLog::event(const DetectedEvent& e) {
  if (!active_) return;
  LogFormat::EventRecord r = {e.nr, static_cast<uint8_t>(e.type), e.tStartMs, e.tEndMs,
                              static_cast<uint8_t>(e.confidence * 100 + 0.5f), static_cast<uint8_t>(e.signalled)};
  append(LogFormat::REC_EVENT, &r, sizeof(r));
  // Zdarzenie po krótkiej przerwie jest zapisywane ponownie z tym samym numerem
  if (e.nr > meta_.events) meta_.events = e.nr;
}

void SessionLog::maintain() {
  if (!active_ || !ok_ || static_cast<int32_t>(millis() - nextSyncMs_) < 0) return;
  nextSyncMs_ = millis() + Config::LOG_SYNC_MS;
  flushBuffer();
  if (file_) file_.flush();
  if (!(meta_.flags & SessionMeta::NO_SPACE) && !ensureSpace(Config::LOG_RESERVE_BYTES)) {
    meta_.flags |= SessionMeta::NO_SPACE;
    Serial.println("[LOG] pamięć pełna – dalej zapisuję tylko zdarzenia i wyniki modelu");
  }
}

void SessionLog::end(uint32_t sentSamples, uint16_t overruns, bool interrupted) {
  if (!active_) return;
  flushBuffer();
  if (file_) file_.close();
  active_ = false;
  if (sentSamples > meta_.sentSamples) meta_.sentSamples = sentSamples;
  meta_.overruns = overruns;
  meta_.flags |= SessionMeta::ENDED | (interrupted ? SessionMeta::INTERRUPTED : 0);
  if (!ok_) return;
  writeMeta(meta_);
  sessions_.push_back(meta_);
}

const SessionMeta* SessionLog::find(uint32_t uid) const {
  for (const SessionMeta& m : sessions_)
    if (m.uid == uid) return &m;
  return nullptr;
}

void SessionLog::markDownloaded(uint32_t uid) {
  for (SessionMeta& m : sessions_) {
    if (m.uid != uid || (m.flags & SessionMeta::DOWNLOADED)) continue;
    m.flags |= SessionMeta::DOWNLOADED;
    writeMeta(m);
  }
}

fs::File SessionLog::openData(const SessionMeta& m) { return LittleFS.open(path(m.fileNo, 'd'), "r"); }
