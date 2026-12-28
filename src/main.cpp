#include <Arduino.h>
#include "Config.h"
#include "Protocol.h"
#include "RadioReceiver.h"
#include "Display.h"
#include "StatusLed.h"
#include "Buzzer.h"
#include "FeatureExtractor.h"
#include "EventDetector.h"
#include "EventManager.h"
#include "ClimbingEvent.h"
#include "test_data.h"
#include <stdio.h>

RadioReceiver radio;
Display display;
StatusLed blueLed;
Buzzer buzzer;
FeatureExtractor features;
EventDetector detector;
EventManager manager;
Proto::WireSample latest{};
uint8_t currentSession=0;
bool hasPacket=false,previousConnection=false,radioReady=false,streamStarted=false;
uint32_t lastDisplay=0,lastSerial=0,lastSeq=0,lastTms=0;
uint32_t lostSamples=0,inferenceMs=0;

// Pokazywanie komunikatow nawet bez gotowej kalibracji lub radia: Serial: e fall / e clip ...

static void runModelTest(int fileIndex, int startSample) {
    if (fileIndex < 0 || fileIndex >= (int)TEST_FILE_COUNT) {
        Serial.println("Nieprawidlowy numer pliku");
        return;
    }

    const TestFile& file = TEST_FILES[fileIndex];

    if (startSample < 0 ||
        (uint32_t)startSample + EventDetector::WINDOW > file.samples) {
        Serial.println("Nieprawidlowy zakres probek");
        return;
    }

    static EventDetector testDetector;
    testDetector.reset();

    // Wczytujemy 30 kolejnych probek po 8 kanalow.
    for (size_t i = 0; i < EventDetector::WINDOW; ++i) {
        const float* sample =
            &file.data[((size_t)startSample + i) * EventDetector::AXES];

        testDetector.addSample(sample);
    }

    ClimbingEvent event = ClimbingEvent::Unknown;
    float confidence = 0.0f;
    uint32_t durationMs = 0;

    Serial.printf(
        "\nTEST AI: plik=%d, probki=%d..%d\n",
        fileIndex,
        startSample,
        startSample + (int)EventDetector::WINDOW - 1
    );

    if (!testDetector.classify(event, confidence, durationMs)) {
        Serial.println("Blad klasyfikacji");
        return;
    }

    // Etykieta rzeczywista dla srodka okna.
    const uint32_t center =
        startSample + EventDetector::WINDOW / 2;

    const char* expected = "brak etykiety";

    for (uint32_t i = 0; i < file.segmentCount; ++i) {
        const Segment& segment = file.segments[i];

        if (center >= segment.start && center <= segment.end) {
            expected = segment.label;
            break;
        }
    }

    Serial.printf("Oczekiwane: %s\n", expected);
    Serial.printf("Predykcja: %s\n", eventName(event));
    Serial.printf("Pewnosc: %.2f%%\n", confidence * 100.0f);
    Serial.printf("Inferencja: %lu ms\n",
                  (unsigned long)durationMs);

    // Wynik pochodzi z prawdziwego modelu Edge Impulse.
    display.showEvent(event, confidence, latest);

    if (confidence >= Config::AI_THRESHOLD &&
        event != ClimbingEvent::Climbing &&
        event != ClimbingEvent::Unknown) {
        buzzer.playEvent(event);
    }
}

static void demoCommand(){
 if(!Serial.available())return;
 String s=Serial.readStringUntil('\n');
s.trim();

if(s.startsWith("t ")) {
    int fileIndex = 0;
    int startSample = 0;

    if(sscanf(s.c_str(), "t %d %d",
              &fileIndex, &startSample) == 2) {
        runModelTest(fileIndex, startSample);
    } else {
        Serial.println("Uzycie: t <plik> <pierwsza_probka>");
    }
    return;
}

if(!s.startsWith("e "))return;
 String label=s.substring(2);label.trim();
 ClimbingEvent ev=ClimbingEvent::Unknown;
 if(label=="fall")ev=ClimbingEvent::Fall;
 else if(label=="clip")ev=ClimbingEvent::Clip;
 else if(label=="block")ev=ClimbingEvent::Block;
 else if(label=="shortRope")ev=ClimbingEvent::ShortRope;
 else if(label=="climbing")ev=ClimbingEvent::Climbing;
 if(ev!=ClimbingEvent::Unknown){display.showEvent(ev,1.0f,latest);buzzer.playEvent(ev);Serial.printf("DEMO: %s\n",eventName(ev));}
}
void setup(){
 Serial.begin(115200);Serial.setTimeout(20);
 blueLed.begin();buzzer.begin();display.begin();
 detector.reset();manager.reset();
 radioReady=radio.begin();
 if(!radioReady){display.showRadioError();Serial.println("BLAD: nRF24 nie odpowiada po SPI");}
 else Serial.println("Belayer nRF24 + Edge Impulse 1500ms uruchomiony");
 if(!features.calibrated())Serial.println("AI BLOKADA: Uzupelnij LOAD_TARE_RAW, LOAD_COUNTS_PER_N, PRESSURE_REFERENCE_PA w include/Config.h");
 Serial.println("Test LCD/buzzer przez Serial Monitor: e fall / e clip / e block / e shortRope / e climbing");
}
void loop(){
 demoCommand();buzzer.update();
 if(!radioReady){delay(5);return;}
 Proto::WireSample sample{};uint8_t session=0;
 uint8_t processed=0;
 // Radio obsluz przed uruchomieniem czasochlonnej inferencji.
 while(processed<32 && radio.poll(sample,session)){
  ++processed;
  latest=sample;hasPacket=true;
  if(!streamStarted||session!=currentSession||sample.seq<=lastSeq||sample.seq!=lastSeq+1 ||
    sample.t_ms<=lastTms || (uint32_t(sample.t_ms-lastTms)<35 || uint32_t(sample.t_ms-lastTms)>65)){
    // Reset po nowej sesji, utracie pakietu, duplikacie lub nieregularnym czasie.
    if(streamStarted && session==currentSession && sample.seq>lastSeq+1)lostSamples+=sample.seq-lastSeq-1;
    detector.reset();manager.reset();buzzer.stop();
  }
  streamStarted=true;currentSession=session;lastSeq=sample.seq;lastTms=sample.t_ms;
  float features8[8];
  if(!features.convert(sample,features8)){detector.reset();manager.reset();continue;}
  detector.addSample(features8);
 }
 bool online=radio.connected();blueLed.setConnected(online);
 if(previousConnection&&!online){display.showWaiting();detector.reset();manager.reset();buzzer.stop();streamStarted=false;}
 previousConnection=online;
 if(online&&hasPacket&&features.calibrated()&&detector.shouldClassify()){
  ClimbingEvent ev;float score;uint32_t t;
  if(detector.classify(ev,score,t)){
   inferenceMs=t;
   bool signal=manager.process(ev,score,millis());
   if(signal && manager.current()!=ClimbingEvent::Climbing)buzzer.playEvent(manager.current());
   Serial.printf("EI: %s %.2f inference=%lu ms\n",eventName(ev),score,(unsigned long)t);
  }
 }
 if(online&&hasPacket&&uint32_t(millis()-lastDisplay)>=Config::DISPLAY_INTERVAL_MS){
  lastDisplay=millis();
  if(!features.calibrated())display.showCalibrationMissing();
  else display.showEvent(manager.current(),manager.confidence(),latest);
 }
 if(uint32_t(millis()-lastSerial)>=Config::SERIAL_INTERVAL_MS){
  lastSerial=millis();
  Serial.printf("RX=%lu FRAG=%lu lost=%lu session=%u seq=%lu lastEI=%lu ms status=0x%02X%s\n",
   (unsigned long)radio.receivedCount(),(unsigned long)radio.fragmentsCount(),
   (unsigned long)lostSamples,currentSession,(unsigned long)latest.seq,
   (unsigned long)inferenceMs,latest.status,online?"":" [BRAK POLACZENIA]");
 }
 delay(1);
}
