#if BELAYER_DEMO
#include "DemoClimber.h"
#include <math.h>
#include "EventDetector.h"
#include "test_data.h"

namespace {
constexpr int DEMO_BUTTON_PIN = 0;           // przycisk BOOT na devkicie = start/stop
constexpr float P0_PA = 100000.0f;
constexpr float COUNTS_PER_N = 445.16017f;
constexpr float TRAINING_COUNTS = 500.0f;  // skala, przy której powstały nagrania
constexpr uint32_t FIRST_FILE = 1;    // odpadnięcie po ok. 15 s
}  // namespace

bool DemoClimber::begin() {
  pinMode(DEMO_BUTTON_PIN, INPUT_PULLUP);
  restart(false);
  Serial.println("!!! TRYB DEMO: wspinacz jest udawany (nagrania z test_data.h), radio wylaczone !!!");
  Serial.println("Start/stop: aplikacja albo krotkie wcisniecie BOOT");
  return true;
}

void DemoClimber::restart(bool session) {
  tag_++;
  calId_++;
  session_ = session;
  seq_ = 0;
  startMs_ = millis();
  nextSampleMs_ = startMs_ + 50;
  file_ = FIRST_FILE;
  pos_ = 0;
  statusDue_ = calDue_ = true;
}

void DemoClimber::sendCommand(uint8_t command) {
  using namespace Link;
  if (command == Command::START && !session_) {
    restart(true);
  } else if (command == Command::STOP && session_) {
    endedTag_ = tag_;
    endedSamples_ = seq_;
    hasEnded_ = true;
    restart(false);
  } else if (command == Command::TARE) {
    calId_++;
    calDue_ = statusDue_ = true;
  }
}

void DemoClimber::fillSample(RadioMessage& out) {
  const float* v = &TEST_FILES[file_].data[pos_ * 8];
  if (++pos_ >= TEST_FILES[file_].samples) {
    pos_ = 0;
    file_ = (file_ + 1) % TEST_FILE_COUNT;
  }
  out = RadioMessage();
  out.type = RadioMessage::Sample;
  out.session = tag_;
  Proto::WireSample& s = out.sample;
  s.seq = seq_++;
  s.t_ms = millis() - startMs_;
  s.status = 0x7F | Proto::StatusBits::SIMULATED;
  s.ax = Proto::toI16(v[0], Proto::ACCEL_LSB_PER_MS2);
  s.ay = Proto::toI16(v[1], Proto::ACCEL_LSB_PER_MS2);
  s.az = Proto::toI16(v[2], Proto::ACCEL_LSB_PER_MS2);
  s.gx = Proto::toI16(v[3], Proto::GYRO_LSB_PER_DPS);
  s.gy = Proto::toI16(v[4], Proto::GYRO_LSB_PER_DPS);
  s.gz = Proto::toI16(v[5], Proto::GYRO_LSB_PER_DPS);
  s.load_raw = static_cast<int32_t>(lroundf(v[6] * TRAINING_COUNTS));
  s.qw = 16384;
  s.pressure_pa = P0_PA * powf(1.0f - v[7] / 44330.0f, 5.255f);
}

bool DemoClimber::poll(RadioMessage& out) {
  const uint32_t now = millis();
  const bool down = digitalRead(DEMO_BUTTON_PIN) == LOW;
  if (down != buttonDown_ && now - buttonMs_ > 50) {
    buttonDown_ = down;
    buttonMs_ = now;
    if (down) sendCommand(session_ ? Link::Command::STOP : Link::Command::START);
  }

  if (statusDue_ || static_cast<int32_t>(now - nextStatusMs_) >= 0) {
    statusDue_ = false;
    nextStatusMs_ = now + (session_ ? 1000 : 100);
    using namespace Link;
    out = RadioMessage();
    out.type = RadioMessage::Status;
    out.session = tag_;
    out.status.flags = StatusFlags::SIMULATED | (session_ ? StatusFlags::SESSION : 0) | (hasEnded_ ? StatusFlags::ENDED : 0);
    out.status.rateHz = 20;
    out.status.endedSession = endedTag_;
    out.status.endedSamples = endedSamples_;
    memcpy(out.status.firmware, "sim-demo", 8);
    return true;
  }
  if (calDue_) {
    using namespace Link;
    calDue_ = false;
    out = RadioMessage();
    out.type = RadioMessage::Cal;
    out.session = tag_;
    out.calTms = now - startMs_;
    out.cal.flags = CalFlags::LOAD | CalFlags::SCALE | CalFlags::PRESSURE | CalFlags::QUAT | CalFlags::TEMP;
    out.cal.calId = calId_;
    out.cal.loadCountsPerN = COUNTS_PER_N;
    out.cal.p0Pa = P0_PA;
    out.cal.qw = 16384;
    out.cal.tempCentiC = 2000;
    return true;
  }
  if (static_cast<int32_t>(now - nextSampleMs_) < 0) return false;
  nextSampleMs_ += 50;
  fillSample(out);
  return true;
}

void runModelTest(const String& command) {
  int fileIndex = 0, start = 0;
  if (sscanf(command.c_str(), "t %d %d", &fileIndex, &start) != 2) {
    Serial.println("Uzycie: t <plik> <pierwsza_probka>");
    return;
  }
  if (fileIndex < 0 || fileIndex >= static_cast<int>(TEST_FILE_COUNT)) { Serial.println("Nieprawidlowy numer pliku"); return; }
  const TestFile& file = TEST_FILES[fileIndex];
  if (start < 0 || static_cast<uint32_t>(start) + EventDetector::WINDOW > file.samples) {
    Serial.println("Nieprawidlowy zakres probek");
    return;
  }
  static EventDetector detector;
  detector.reset();
  for (size_t i = 0; i < EventDetector::WINDOW; ++i) detector.addSample(&file.data[(start + i) * EventDetector::AXES]);
  float scores[EVENT_CLASSES];
  uint32_t ms = 0;
  if (!detector.classify(scores, ms)) { Serial.println("Blad klasyfikacji"); return; }
  const uint32_t center = start + EventDetector::WINDOW / 2;
  const char* expected = "brak etykiety";
  for (uint32_t i = 0; i < file.segmentCount; ++i)
    if (center >= file.segments[i].start && center <= file.segments[i].end) expected = file.segments[i].label;
  Serial.printf("TEST AI: plik=%d probka=%d oczekiwane=%s, inferencja %lu ms\n", fileIndex, start, expected, static_cast<unsigned long>(ms));
  for (uint8_t i = 0; i < EVENT_CLASSES; i++) Serial.printf("  %-10s %.3f\n", eventLabel(static_cast<ClimbingEvent>(i)), scores[i]);
}
#endif
