// RopeSync – firmware asekurującego: ESP-NOW (wspinacz) -> model -> buzzer i ekran,
// log w pamięci flash oraz BLE do aplikacji. Opis protokołów: include/LinkPacket.h, include/Protocol.h.
// Stan sesji trzyma wspinacz (przycisk albo komenda stąd); tutaj sesja zaczyna się i kończy
// na podstawie jego pakietów, więc start przyciskiem i z aplikacji idzie tą samą drogą.
#include <Arduino.h>
#include <Preferences.h>
#include "BleLink.h"
#include "Buzzer.h"
#include "ClimbingEvent.h"
#include "Config.h"
#include "Display.h"
#include "Downloader.h"
#include "EventDetector.h"
#include "EventManager.h"
#include "FeatureExtractor.h"
#include "GapFiller.h"
#include "Messages.h"
#if BELAYER_DEMO
#include "DemoClimber.h"
#else
#include "RadioReceiver.h"
#endif
#include "SessionLog.h"
#include "SessionStats.h"
#include "StatusLed.h"

#if BELAYER_DEMO
static DemoClimber radio;
#else
static RadioReceiver radio;
#endif
static BleLink ble;
static Display display;
static StatusLed blueLed;
static Buzzer buzzer;
static FeatureExtractor features;
static EventDetector detector;
static EventManager manager;
static GapFiller gaps(Config::SAMPLE_INTERVAL_MS, Config::MAX_GAP_SAMPLES);
static SessionLog sessionLog;
static Downloader downloader(sessionLog, ble);
static Stats::SessionStats stats;
static Preferences prefs;

// Tryb pracy ustawiany przez aplikację (MODE:DEV / MODE:USER) i pamiętany po wyłączeniu.
// Zwykły: urządzenie liczy parametry zdarzeń, zapisuje podsumowanie, zdarzenia i profil; bez danych na żywo.
// Deweloperski: dodatkowo surowe próbki i wyniki modelu (log + podgląd na żywo w aplikacji).
static bool devMode = false;

// --- Stan strumienia ze wspinacza ---
static bool hasStatus = false;
static Link::StatusPayload climber{};
static uint8_t streamTag = 0;       // znacznik bieżącej numeracji próbek
static bool hasSeq = false;
static uint32_t lastSeq = 0;
static bool hasCal = false;
static Link::CalPayload cal{};
static uint32_t calTms = 0;
static uint8_t calTag = 0;
static Proto::WireSample latest{};

// --- Sesja ---
static bool sessionActive = false;
static uint8_t sessionTag = 0;
static bool ignoreTag = false;      // sesja zamknięta tutaj, zanim wspinacz dostał STOP
static uint8_t ignoredTag = 0;
static ClimbingEvent lastEvent = ClimbingEvent::Unknown;

// --- Komendy z telefonu czekające na wspinacza ---
static bool startRequested = false, stopRequested = false, tareRequested = false;
static uint32_t requestMs = 0;

// --- BLE ---
static bool phone = false, linkShown = false;
static uint8_t liveFrame[Proto::frameSize(Proto::MAX_SAMPLES_PER_FRAME)];
static uint8_t liveCount = 0, liveTag = 0;
static uint32_t inferenceMs = 0;

// ---------------------------------------------------------------------------

static String firmwareText() {
  char fw[sizeof(climber.firmware) + 1] = {0};
  if (hasStatus) memcpy(fw, climber.firmware, sizeof(climber.firmware));
  // Wersja wspinacza na początku: po przedrostku "sim-" aplikacja rozpoznaje symulator
  return String(hasStatus ? fw : "?") + "/a" + Config::FIRMWARE_VERSION;
}

static void sendLink() {
  ble.sendText("LINK:" + String(radio.connected() ? 1 : 0) + ":" + String(gaps.filled()));
}

static void sendAckStart() {
  ble.sendText("ACK:START:" + String(sessionTag) + ":" + String(sessionLog.current().rateHz) + ":" + firmwareText());
}

static void flushLive() {
  if (liveCount == 0) return;
  Proto::FrameHeader h = {Proto::FRAME_LIVE, Proto::VERSION, liveCount, liveTag};
  memcpy(liveFrame, &h, sizeof(h));
  ble.sendFrame(liveFrame, Proto::frameSize(liveCount));
  liveCount = 0;
}

static void forwardSample(uint8_t tag, const Proto::WireSample& s) {
  if (!devMode || !phone || downloader.active()) { liveCount = 0; return; }
  if (liveCount > 0 && liveTag != tag) flushLive();
  liveTag = tag;
  memcpy(liveFrame + Proto::HEADER_SIZE + liveCount * Proto::SAMPLE_SIZE, &s, Proto::SAMPLE_SIZE);
  if (++liveCount >= Config::LIVE_SAMPLES_PER_FRAME) flushLive();
}

static void handleEvents(const EventUpdate& u) {
  for (uint8_t i = 0; i < u.count; i++) {
    const DetectedEvent& e = u.changed[i];
    LogFormat::EventRecord r = {e.nr, static_cast<uint8_t>(e.type), e.tStartMs, e.tEndMs,
                                static_cast<uint8_t>(e.confidence * 100 + 0.5f), static_cast<uint8_t>(e.signalled)};
    if (e.open) {
      lastEvent = e.type;
      stats.eventOpened(e);
    } else {
      stats.eventClosed(e);
    }
    ble.sendText(Messages::event(sessionTag, r, e.open));
    Serial.printf("[ZDARZENIE] %u %s %s %.0f%%%s\n", e.nr, eventLabel(e.type), e.open ? "start" : "koniec",
                  e.confidence * 100, e.signalled ? " (dzwiek)" : "");
  }
  if (u.sound != ClimbingEvent::Unknown) buzzer.playEvent(u.sound);
}

// Zdarzenia z policzonymi parametrami i punkty profilu -> log sesji
static void drainStats() {
  Stats::EventParams e;
  while (stats.takeEvent(e)) sessionLog.eventParams(e);
  uint16_t second;
  int16_t heightCm;
  while (stats.takeProfile(second, heightCm)) sessionLog.profile(second, heightCm);
}

static void breakModelWindow() {
  detector.reset();
  handleEvents(manager.interrupt());
}

static void runModel(uint32_t tMs) {
  float scores[EVENT_CLASSES];
  if (!detector.shouldClassify() || !detector.classify(scores, inferenceMs)) return;
  Proto::Prediction p{};
  p.t_ms = tMs;
  for (uint8_t i = 0; i < EVENT_CLASSES; i++) p.p[i] = static_cast<uint8_t>(constrain(scores[i], 0.0f, 1.0f) * 255 + 0.5f);
  sessionLog.prediction(p);  // zapisywane tylko w sesji z surowymi danymi
  if (devMode && phone && !downloader.active()) {
    uint8_t f[Proto::HEADER_SIZE + sizeof(p)];
    Proto::FrameHeader h = {Proto::FRAME_PREDICTION, Proto::VERSION, 1, sessionTag};
    memcpy(f, &h, sizeof(h));
    memcpy(f + sizeof(h), &p, sizeof(p));
    ble.sendFrame(f, sizeof(f));
  }
  handleEvents(manager.process(scores, tMs));
}

// ---------------------------------------------------------------------------

static void beginSession(uint8_t tag) {
  if (downloader.active()) {
    downloader.cancel();
    ble.sendText("ERR:BUSY");
  }
  flushLive();
  sessionActive = true;
  sessionTag = tag;
  startRequested = false;
  ignoreTag = false;
  lastEvent = ClimbingEvent::Unknown;
  detector.reset();
  manager.reset();
  gaps.reset();
  gaps.clearCount();
  stats.reset();
  sessionLog.start(tag, climber.rateHz, firmwareText().c_str(), devMode);
  // Odniesienie z tego samego pakietu przyjdzie zaraz po statusie; poprzedniej numeracji już nie obowiązuje
  if (hasCal && calTag != tag) { hasCal = false; features.clearCalibration(); }
  ble.sendText(Messages::session(sessionLog.current(), true));
  sendAckStart();
  Serial.printf("[SESJA] start %08lx\n", static_cast<unsigned long>(sessionLog.current().uid));
}

static void endSession(uint32_t sent, uint16_t overruns, bool interrupted) {
  if (!sessionActive) return;
  handleEvents(manager.interrupt());
  stats.finish();
  drainStats();
  sessionLog.setSummary(stats.summary());
  flushLive();
  sessionLog.end(sent, overruns, interrupted);
  sessionActive = stopRequested = false;
  detector.reset();
  buzzer.stop();
  ble.sendText("ACK:STOP:" + String(sessionTag) + ":" + String(sessionLog.current().sentSamples) + ":" + String(overruns));
  Serial.printf("[SESJA] koniec, probki %lu, w pliku %lu, zdarzenia %u\n",
                static_cast<unsigned long>(sessionLog.current().sentSamples),
                static_cast<unsigned long>(sessionLog.current().samples), sessionLog.current().events);
}

static void onStatus(uint8_t tag, const Link::StatusPayload& s) {
  const bool active = s.flags & Link::StatusFlags::SESSION;
  climber = s;
  hasStatus = true;
  if (tag != streamTag) { streamTag = tag; hasSeq = false; }
  if (tareRequested && !radio.commandPending()) {
    tareRequested = false;
    ble.sendText("ACK:TARE");
  }
  if (ignoreTag) {
    if (active && tag == ignoredTag) return;  // czekamy, aż wspinacz wykona STOP
    ignoreTag = false;
  }
  if (sessionActive) {
    if (!active || tag != sessionTag) {
      // Wspinacz podaje długość zakończonej sesji; inny znacznik bez tego = jego restart
      const bool ended = (s.flags & Link::StatusFlags::ENDED) && s.endedSession == sessionTag;
      if (ended) endSession(s.endedSamples, s.overruns, false);
      else endSession(sessionLog.current().sentSamples, 0, true);
    }
  }
  if (active && !sessionActive) beginSession(tag);
}

static void onCal(uint8_t tag, uint32_t tMs, const Link::CalPayload& c) {
  if (ignoreTag && tag == ignoredTag) return;
  // Odniesienie jest w każdym pakiecie – interesuje nas tylko nowe odniesienie
  if (hasCal && calTag == tag && cal.calId == c.calId) return;
  cal = c;
  calTag = tag;
  calTms = tMs;
  hasCal = true;
  features.setCalibration(c);
  if (sessionActive && tag == sessionTag) sessionLog.cal(tMs, c);
  if (!downloader.active()) ble.sendText(Messages::cal(tag, tMs, c));
}

static void onSample(uint8_t tag, const Proto::WireSample& s) {
  if (ignoreTag && tag == ignoredTag) return;
  if (tag != streamTag) { streamTag = tag; hasSeq = false; }
  if (hasSeq && s.seq <= lastSeq) return;  // kopia próbki, którą już mamy
  hasSeq = true;
  lastSeq = s.seq;
  latest = s;

  forwardSample(tag, s);
  if (!sessionActive || tag != sessionTag) return;
  sessionLog.sample(s);

  // Wysokość i siła z odniesienia (CAL) - te same wzory co w aplikacji
  float altM = 0, forceN = 0;
  const bool hasAlt = features.altitude(s, altM);
  const bool hasForce = features.forceNewtons(s, forceN);
  stats.addSample(s.t_ms, hasAlt, altM, hasForce, forceN);
  drainStats();

  float x[FeatureExtractor::AXES];
  // Pojedyncza próbka bez czujnika = luka, którą uzupełni GapFiller
  if (!features.convert(s, x)) return;
  gaps.add(s.t_ms, x, [](const float* v) { detector.addSample(v); }, breakModelWindow);
  runModel(s.t_ms);
  drainStats();
}

// ---------------------------------------------------------------------------

static void startDownload(uint32_t uid, uint32_t from) {
  if (sessionActive) ble.sendText("ERR:BUSY");
  else if (!downloader.start(uid, from)) ble.sendText("ERR:NOT_FOUND");
}

static void handleCommand(const BleCommand& c) {
  switch (c.type) {
    case BleCommand::Start:
      if (sessionActive) {  // np. wcześniej wciśnięty przycisk
        ble.sendText(Messages::session(sessionLog.current(), false));
        sendAckStart();
        if (hasCal) ble.sendText(Messages::cal(calTag, calTms, cal));
      } else if (!radio.connected()) {
        ble.sendText("ERR:NO_CLIMBER");
      } else {
        startRequested = true;
        stopRequested = false;
        requestMs = millis();
        radio.sendCommand(Link::Command::START);
      }
      break;
    case BleCommand::Stop:
      if (!sessionActive) {
        ble.sendText("ACK:STOP:" + String(sessionTag) + ":" + String(sessionLog.current().sentSamples) + ":0");
        break;
      }
      stopRequested = true;
      startRequested = false;
      requestMs = millis();
      radio.sendCommand(Link::Command::STOP);
      break;
    case BleCommand::Tare:
      if (!radio.connected()) { ble.sendText("ERR:NO_CLIMBER"); break; }
      if (radio.commandPending()) break;  // nie nadpisuj START/STOP w drodze
      tareRequested = true;
      radio.sendCommand(Link::Command::TARE);
      break;
    case BleCommand::Info:
      // Pola po firmware: tryb pracy i "sum" = urządzenie przysyła podsumowania (GETSUM, DEL, MODE)
      ble.sendText("INFO:" + String(Proto::VERSION) + ":20:" + firmwareText() + ":" + (devMode ? "DEV" : "USER") + ":sum");
      sendLink();
      if (sessionActive) ble.sendText(Messages::session(sessionLog.current(), false));
      if (hasCal) ble.sendText(Messages::cal(calTag, calTms, cal));
      break;
    case BleCommand::Time: sessionLog.setUnixTime(c.unixMs); break;
    case BleCommand::List:
      for (const SessionMeta& m : sessionLog.sessions()) {
        ble.sendText(Messages::listItem(m));
        delay(4);
      }
      ble.sendText("SES_END");
      break;
    case BleCommand::Get: startDownload(c.uid, c.from); break;
    case BleCommand::Sync:
      if (sessionLog.sessions().empty()) { ble.sendText("META:0"); ble.sendText("END"); }
      else startDownload(sessionLog.sessions().back().uid, 0);
      break;
    case BleCommand::Done:
      Serial.printf("[TEL] sesja %s zapisana w telefonie\n", Messages::uidText(c.uid).c_str());
      sessionLog.markDownloaded(c.uid);
      break;
    case BleCommand::GetSummary:
      Serial.printf("[TEL] pobranie podsumowania %s\n", Messages::uidText(c.uid).c_str());
      if (sessionActive && sessionLog.current().uid == c.uid) ble.sendText("ERR:BUSY");
      else if (!downloader.startSummary(c.uid)) ble.sendText("ERR:NOT_FOUND");
      break;
    case BleCommand::Delete:
      Serial.printf("[TEL] usuniecie sesji %s\n", Messages::uidText(c.uid).c_str());
      if (sessionActive && sessionLog.current().uid == c.uid) ble.sendText("ERR:BUSY");
      else if (sessionLog.remove(c.uid)) ble.sendText("ACK:DEL:" + Messages::uidText(c.uid));
      else ble.sendText("ERR:NOT_FOUND");
      break;
    case BleCommand::Mode:
      if (c.dev != devMode) {
        devMode = c.dev;
        prefs.putBool("dev", devMode);
        liveCount = 0;
      }
      Serial.printf("[TRYB] %s (ustawiony przez telefon)\n", devMode ? "deweloperski" : "zwykly");
      ble.sendText(String("ACK:MODE:") + (devMode ? "DEV" : "USER"));
      break;
    case BleCommand::Rate: ble.sendText("ACK:RATE:20"); break;  // model wymaga 20 Hz
    case BleCommand::None: break;
  }
}

static void checkTimeouts() {
  const uint32_t now = millis();
  if (startRequested && now - requestMs > Config::START_TIMEOUT_MS) {
    startRequested = false;
    if (radio.pendingCommand() == Link::Command::START) radio.cancelCommand();
    ble.sendText("ERR:NO_CLIMBER");
  }
  if (!sessionActive) return;
  if (stopRequested && !radio.connected() && now - requestMs > Config::STOP_OFFLINE_MS) {
    // Wspinacz poza zasięgiem: zamykamy po swojej stronie, a STOP czeka na jego powrót
    ignoreTag = true;
    ignoredTag = sessionTag;
    endSession(sessionLog.current().sentSamples, 0, true);
  } else if (!radio.connected() && radio.offlineMs() > Config::SESSION_LOST_MS) {
    endSession(sessionLog.current().sentSamples, 0, true);
  }
}

static void updateDisplay() {
  static uint32_t next = 0;
  if (static_cast<int32_t>(millis() - next) < 0) return;
  next = millis() + Config::DISPLAY_INTERVAL_MS;
  DisplayState s;
  s.phone = phone;
  s.link = radio.connected();
  if (!radio.ready()) s.screen = DisplayState::RadioError;
  else if (sessionActive) s.screen = DisplayState::Session;
  else if (downloader.active()) s.screen = DisplayState::Downloading;
  else if (!s.link) s.screen = DisplayState::NoLink;
  else if (climber.flags & Link::StatusFlags::TARING) s.screen = DisplayState::Taring;
  else s.screen = DisplayState::Ready;
  if (sessionActive) {
    float v;
    // Model potrzebuje odniesienia i wszystkich czujników
    s.calibrated = features.calibrated() && features.forceNewtons(latest, v) && features.altitude(latest, v) &&
                   (latest.status & Proto::StatusBits::IMU_OK);
    s.logFull = sessionLog.full();
    s.event = manager.current();
    s.lastEvent = lastEvent;
    s.eventCount = manager.eventCount();
    s.seconds = latest.t_ms / 1000;
    s.hasForce = features.forceNewtons(latest, v);
    if (s.hasForce) s.forceN = static_cast<int16_t>(constrain(v, -30000.0f, 30000.0f) / 10) * 10;
    s.hasAltitude = features.altitude(latest, v);
    if (s.hasAltitude) s.altitudeDm = static_cast<int16_t>(lroundf(constrain(v, -3000.0f, 3000.0f) * 10));
  }
  display.show(s);
}

// Komendy z Serial Monitora. Monitor wysyła znaki od razu po wpisaniu, więc linię składamy
// sami aż do Entera (readStringUntil kończył po 1 s i dostawał np. samo "s").
static void serialCommands() {
  static String line;
  bool complete = false;
  while (Serial.available() && !complete) {
    const char c = static_cast<char>(Serial.read());
    if (c == '\n' || c == '\r') complete = line.length() > 0;
    else if (line.length() < 48) line += c;
  }
  if (!complete) return;
  String s = line;
  line = "";
  s.trim();
#if BELAYER_DEMO
  if (s.startsWith("t ")) { runModelTest(s); return; }
  if (s == "s" || s.startsWith("s ")) { radio.serialCommand(s); return; }
#endif
  if (!s.startsWith("e ")) return;
  // Próba dźwięku: e fall / e clip / e shortRope
  for (uint8_t i = 0; i < EVENT_CLASSES; i++) {
    ClimbingEvent e = static_cast<ClimbingEvent>(i);
    if (s.substring(2) == eventLabel(e)) { buzzer.playEvent(e); Serial.printf("DEMO: %s\n", eventName(e)); }
  }
}

static void debugPrint() {
  static uint32_t next = 0;
  if (static_cast<int32_t>(millis() - next) < 0) return;
  next = millis() + Config::SERIAL_INTERVAL_MS;
  Serial.printf("[ASEK] radio:%s wspinacz:%s dochodzi:%u%% sygnal:%d dBm tel:%s sesja:%s seq:%lu uzupelnione:%lu model:%s %lu ms, RAM %lu\n",
                radio.ready() ? "ok" : "BRAK", radio.connected() ? "tak" : "nie", radio.receivedPercent(), radio.signalDbm(),
                phone ? "tak" : "nie", sessionActive ? "tak" : "nie", static_cast<unsigned long>(lastSeq),
                static_cast<unsigned long>(gaps.filled()), features.calibrated() ? "ok" : "BEZ KALIBRACJI",
                static_cast<unsigned long>(inferenceMs), static_cast<unsigned long>(ESP.getFreeHeap()));
}

// ---------------------------------------------------------------------------

// Model, LittleFS i teksty BLE w jednym wątku – domyślne 8 KB to za mało zapasu
SET_LOOP_TASK_STACK_SIZE(12 * 1024);

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(20);
  Serial.printf("\nRopeSync asekurujacy, firmware %s\n", Config::FIRMWARE_VERSION);
  // Ekran i ewentualny moduł nRF24 na wspólnym SPI muszą być odznaczone przed startem
  pinMode(Config::NRF_CSN, OUTPUT);
  digitalWrite(Config::NRF_CSN, HIGH);
  pinMode(Config::TFT_CS, OUTPUT);
  digitalWrite(Config::TFT_CS, HIGH);

  blueLed.begin();
  buzzer.begin();
  display.begin();
  if (!EventDetector::labelsMatch()) Serial.println("BLAD: kolejnosc etykiet modelu inna niz w ClimbingEvent.h");
  sessionLog.begin();
  prefs.begin("ropesync", false);
  devMode = prefs.getBool("dev", false);
  Serial.printf("[TRYB] %s\n", devMode ? "deweloperski (surowe dane)" : "zwykly (podsumowania)");
  ble.begin(Config::BLE_NAME);
  if (!radio.begin()) Serial.println("BLAD: radio nie odpowiada");
}

void loop() {
  RadioMessage m;
  // Radio najpierw: liczą się bieżące dane
  for (uint8_t i = 0; i < 24 && radio.poll(m); i++) {
    if (m.type == RadioMessage::Status) onStatus(m.session, m.status);
    else if (m.type == RadioMessage::Cal) onCal(m.session, m.calTms, m.cal);
    else onSample(m.session, m.sample);
  }
  radio.maintain();

  if (ble.connected() != phone) {
    phone = ble.connected();
    liveCount = 0;
    if (!phone) downloader.cancel();
  }
  BleCommand c;
  while (ble.take(c)) handleCommand(c);
  ble.maintain();
  downloader.pump();

  const bool link = radio.connected();
  if (link != linkShown) {
    linkShown = link;
    blueLed.setConnected(link);
    sendLink();
  }
  checkTimeouts();
  sessionLog.maintain();
  buzzer.update();
  updateDisplay();
  serialCommands();
  debugPrint();
  delay(1);
}
