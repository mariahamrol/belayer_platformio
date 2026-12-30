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
constexpr uint32_t FIRST_FILE = 1;    // pętla: odpadnięcie po ok. 15 s
constexpr uint32_t IDLE_FILE = 4;     // poza sesją: samo wspinanie, bez zdarzeń
constexpr uint16_t END = 0xFFFF;      // do końca nagrania

// Fragment nagrania [from, to) - numery plików i etykiety: test_data.h
struct Part { uint8_t file; uint16_t from; uint16_t to; };
struct Scenario {
  const char* name;
  const char* expected;  // co wykrywa model (sprawdzone: make -C test/host scenario)
  const Part* parts;
  uint8_t count;
  uint16_t gapAtS;       // 0 = bez utraty łączności
  uint16_t gapS;
};

// Fragmenty dobrane tak, żeby model wykrywał dokładnie zapowiadane zdarzenia: ok. 3 s zapasu (okno modelu)
// przed i po każdym zdarzeniu, a między nimi wspinanie, w którym model nic nie wykrywa (plik 15).
// Model sam w sobie daje fałszywe zdarzenia na części nagrań (make -C test/host model) - tych miejsc unikamy.
// Zmiana fragmentów: najpierw test/host/test_scenario.cpp, potem tutaj.
constexpr Part S = {15, 0, END};
constexpr Part CLIP_A = {0, 150, 420}, CLIP_B = {0, 720, 960}, CLIP_7 = {7, 0, END}, CLIP_8 = {8, 470, 680},
               CLIP_16 = {16, 1580, END};
constexpr Part FALL_1 = {1, 230, 325};
constexpr Part BLOCK_11 = {11, 950, 2060};  // lina luźna -> ok. 400 N przez 50 s -> luźna
constexpr Part SR_A = {16, 40, 210}, SR_B = {16, 1110, 1320};

constexpr Part CLEAN[] = {S, CLIP_A, S, CLIP_7, CLIP_B, CLIP_8, CLIP_16};
constexpr Part FALLS[] = {S, CLIP_A, S, FALL_1, S, CLIP_7, S, FALL_1, S};
constexpr Part BLOCKS[] = {S, CLIP_A, S, BLOCK_11, S, CLIP_7};
constexpr Part SHORT_ROPE[] = {SR_A, S, SR_B, S};
constexpr Part MIXED[] = {SR_A, CLIP_B, S, FALL_1, S, BLOCK_11, S, CLIP_7};

constexpr Scenario SCENARIOS[] = {
  {"petla", "wszystkie nagrania po kolei, bez konca (model wykrywa tez falszywe zdarzenia)", nullptr, 0, 0, 0},
  {"czyste", "5 wpinek, ok. 1:40, ok. 5,5 m", CLEAN, 7, 0, 0},
  {"odpadniecia", "2 wpinki, 2 odpadniecia, ok. 2:05, ok. 6 m", FALLS, 9, 0, 0},
  {"blok", "2 wpinki, 1 blok (50 s) + 2 krotkie liny przy napinaniu/luzowaniu, ok. 2:15", BLOCKS, 6, 0, 0},
  {"krotka lina", "4 wpinki, 2 krotkie liny, ok. 55 s", SHORT_ROPE, 4, 0, 0},
  {"utrata lacznosci", "jak czyste + 8 s bez zasiegu w 40 s (3 s utracone, 5 s dochodzi pozniej)", CLEAN, 7, 40, 8},
  {"mieszane", "4 wpinki, odpadniecie, blok, 3 krotkie liny, ok. 2:25", MIXED, 8, 0, 0},
};
constexpr uint8_t SCENARIO_COUNT = sizeof(SCENARIOS) / sizeof(SCENARIOS[0]);
}  // namespace

bool DemoClimber::begin() {
  pinMode(DEMO_BUTTON_PIN, INPUT_PULLUP);
  restart(false);
  Serial.println("!!! TRYB DEMO: wspinacz jest udawany (nagrania z test_data.h), radio wylaczone !!!");
  Serial.println("Start/stop: aplikacja albo krotkie wcisniecie BOOT. Scenariusz: \"s\" (lista), \"s <nr>\" (wybor)");
  printScenarios();
  return true;
}

void DemoClimber::printScenarios() const {
  for (uint8_t i = 0; i < SCENARIO_COUNT; i++)
    Serial.printf("  %c %u %-17s %s\n", i == scenario_ ? '*' : ' ', i, SCENARIOS[i].name, SCENARIOS[i].expected);
}

void DemoClimber::serialCommand(const String& command) {
  int n = -1;
  if (sscanf(command.c_str(), "s %d", &n) == 1) {
    if (n < 0 || n >= SCENARIO_COUNT) {
      Serial.println("[DEMO] nie ma takiego scenariusza");
    } else {
      scenario_ = n;
      Serial.printf("[DEMO] scenariusz %u (%s)%s\n", n, SCENARIOS[n].name, session_ ? " - od nastepnej sesji" : "");
    }
    return;
  }
  printScenarios();
}

void DemoClimber::restart(bool session) {
  tag_++;
  calId_++;
  session_ = session;
  seq_ = 0;
  startMs_ = millis();
  nextSampleMs_ = startMs_ + 50;
  statusDue_ = calDue_ = true;
  stopDue_ = false;
  inGap_ = gapDone_ = false;
  bufCount_ = bufHead_ = 0;
  lostInGap_ = 0;
  activeScenario_ = session ? scenario_ : 0;
  part_ = 0;
  if (session && activeScenario_ != 0) {
    Serial.printf("[DEMO] scenariusz %s: %s\n", SCENARIOS[activeScenario_].name, SCENARIOS[activeScenario_].expected);
    altOffset_ = 0;
    lastAlt_ = 0;
    beginPart();
  } else {
    file_ = session ? FIRST_FILE : IDLE_FILE;
    pos_ = 0;
  }
}

// Początek fragmentu: wysokość ciągła z poprzednim (pierwszy fragment zaczyna od 0 m)
void DemoClimber::beginPart() {
  const Part& p = SCENARIOS[activeScenario_].parts[part_];
  file_ = p.file;
  pos_ = p.from;
  partEnd_ = p.to == END ? TEST_FILES[file_].samples : p.to;
  altOffset_ = lastAlt_ - TEST_FILES[file_].data[pos_ * 8 + 7];
}

void DemoClimber::finishScenario() {
  Serial.printf("[DEMO] koniec scenariusza %s - wspinacz konczy sesje\n", SCENARIOS[activeScenario_].name);
  stopDue_ = true;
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

// Następna próbka nagrania; false = koniec scenariusza
bool DemoClimber::nextFrame(const float*& v) {
  if (activeScenario_ == 0) {
    v = &TEST_FILES[file_].data[pos_ * 8];
    if (++pos_ >= TEST_FILES[file_].samples) {
      pos_ = 0;
      // Poza sesją w kółko jedno spokojne nagranie, w sesji wszystkie po kolei
      if (session_) file_ = (file_ + 1) % TEST_FILE_COUNT;
    }
    return true;
  }
  if (pos_ >= partEnd_) {
    if (++part_ >= SCENARIOS[activeScenario_].count) return false;
    beginPart();
  }
  v = &TEST_FILES[file_].data[pos_ * 8];
  pos_++;
  return true;
}

void DemoClimber::fillSample(RadioMessage& out) {
  const float* v = nullptr;
  if (!nextFrame(v)) return;
  float alt = v[7];
  if (activeScenario_ != 0) {
    alt += altOffset_;
    lastAlt_ = alt;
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
  s.pressure_pa = P0_PA * powf(1.0f - alt / 44330.0f, 5.255f);
}

bool DemoClimber::poll(RadioMessage& out) {
  const uint32_t now = millis();
  const bool down = digitalRead(DEMO_BUTTON_PIN) == LOW;
  if (down != buttonDown_ && now - buttonMs_ > 50) {
    buttonDown_ = down;
    buttonMs_ = now;
    if (down) sendCommand(session_ ? Link::Command::STOP : Link::Command::START);
  }
  // Koniec scenariusza = wspinacz kończy sesję (jak przytrzymany przycisk)
  if (stopDue_ && !inGap_ && bufCount_ == 0) sendCommand(Link::Command::STOP);

  // Utrata łączności w scenariuszu: wspinacz nic nie wysyła, ale dalej mierzy
  const Scenario& sc = SCENARIOS[activeScenario_];
  if (session_ && sc.gapAtS && !gapDone_) {
    const uint32_t t = now - startMs_;
    if (!inGap_ && t >= sc.gapAtS * 1000UL) {
      inGap_ = true;
      gapStartMs_ = now;
      Serial.printf("[DEMO] wspinacz poza zasiegiem przez %u s\n", sc.gapS);
    } else if (inGap_ && now - gapStartMs_ >= sc.gapS * 1000UL) {
      inGap_ = false;
      gapDone_ = true;
      Serial.printf("[DEMO] wspinacz wrocil: %lu probek utraconych, %u dochodzi z opoznieniem\n",
                    static_cast<unsigned long>(lostInGap_), bufCount_);
      statusDue_ = true;
    }
  }

  if (!inGap_ && (statusDue_ || static_cast<int32_t>(now - nextStatusMs_) >= 0)) {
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
  if (!inGap_ && calDue_) {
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

  // Po powrocie zasięgu: najpierw zaległe próbki z bufora (tak jak wspinacz po zerwanym łączu)
  if (!inGap_ && bufCount_ > 0) {
    out = RadioMessage();
    out.type = RadioMessage::Sample;
    out.session = tag_;
    out.sample = buffered_[(bufHead_ + GAP_BUFFER - bufCount_) % GAP_BUFFER];
    bufCount_--;
    return true;
  }

  if (static_cast<int32_t>(now - nextSampleMs_) < 0 || stopDue_) return false;
  nextSampleMs_ += 50;
  RadioMessage sample;
  fillSample(sample);
  if (sample.type != RadioMessage::Sample) {  // koniec scenariusza
    finishScenario();
    return false;
  }
  if (inGap_) {
    // Bufor wspinacza pełny - najstarsza próbka przepada
    if (bufCount_ == GAP_BUFFER) lostInGap_++;
    else bufCount_++;
    buffered_[bufHead_] = sample.sample;
    bufHead_ = (bufHead_ + 1) % GAP_BUFFER;
    return false;
  }
  out = sample;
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
