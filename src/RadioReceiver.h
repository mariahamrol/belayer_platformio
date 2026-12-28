#pragma once
#include <Arduino.h>
#include <RF24.h>
#include "Protocol.h"
#include "NrfFrame.h"
class RadioReceiver {
public:
 bool begin();
 // Jedno kompletne WireSample na wywolanie. Wolaj w petli, az zwroci false.
 bool poll(Proto::WireSample& out,uint8_t& session);
 bool connected() const;
 uint32_t receivedCount()const{return receivedCount_;}
 uint32_t fragmentsCount()const{return fragmentsCount_;}
private:
 RF24 radio_{16,17,4000000};
 uint8_t assembled_[sizeof(Proto::WireSample)]{};
 uint32_t partialSeq_=0,partialSince_=0,lastSampleMs_=0;
 uint8_t partialSession_=0,parts_=0;
 uint32_t receivedCount_=0,fragmentsCount_=0;
};
