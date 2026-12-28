#include "RadioReceiver.h"
#include "Config.h"
#include <SPI.h>
#include <string.h>
bool RadioReceiver::begin(){
 pinMode(Config::TFT_CS,OUTPUT);digitalWrite(Config::TFT_CS,HIGH);
 if(!radio_.begin(&SPI) || !radio_.isChipConnected())return false;
 radio_.setChannel(Config::NRF_CHANNEL);
 radio_.setDataRate(RF24_250KBPS);
 radio_.setPALevel(RF24_PA_LOW);
 radio_.setCRCLength(RF24_CRC_16);
 radio_.setAutoAck(true);
 radio_.setPayloadSize(sizeof(NrfProto::Frame));
 radio_.openReadingPipe(1,Config::NRF_ADDRESS);
 radio_.startListening();return true;
}
bool RadioReceiver::poll(Proto::WireSample& out,uint8_t& session){
 // Jesli jest wiecej fragmentow, sklejaj je po kolei; bez odrzucania starszych probek.
 while(radio_.available()){
  NrfProto::Frame frame{};radio_.read(&frame,sizeof(frame));++fragmentsCount_;
  if(frame.magic!=NrfProto::MAGIC||frame.version!=NrfProto::VERSION||frame.part>1)continue;
  uint32_t now=millis();
  if(parts_==0||frame.seq!=partialSeq_||frame.session!=partialSession_||
   uint32_t(now-partialSince_)>Config::PART_TIMEOUT_MS){
   parts_=0;partialSeq_=frame.seq;partialSession_=frame.session;partialSince_=now;
  }
  if(frame.part==0){memcpy(assembled_,frame.payload,24);parts_|=1;}
  else{memcpy(assembled_+24,frame.payload,sizeof(Proto::WireSample)-24);parts_|=2;}
  if(parts_!=3)continue;
  Proto::WireSample sample{};memcpy(&sample,assembled_,sizeof(sample));parts_=0;
  if(sample.seq!=frame.seq)continue;
  out=sample;session=frame.session;lastSampleMs_=now;++receivedCount_;return true;
 }
 return false;
}
bool RadioReceiver::connected()const{
 return lastSampleMs_!=0 && uint32_t(millis()-lastSampleMs_)<Config::CONNECTION_TIMEOUT_MS;
}
