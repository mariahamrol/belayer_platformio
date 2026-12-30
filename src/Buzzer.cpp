#include "Buzzer.h"
#include "Config.h"
#include <Arduino.h>
void Buzzer::begin(){
 if(!Config::BUZZER_ENABLED)return;
 ledcAttach(Config::BUZZER_PIN,4096,8);stop();
}
void Buzzer::output(uint16_t frequency){
 if(!Config::BUZZER_ENABLED)return;
 if(!frequency){ledcWrite(Config::BUZZER_PIN,0);return;}
 ledcChangeFrequency(Config::BUZZER_PIN,frequency,8);
 ledcWrite(Config::BUZZER_PIN,128);
}
void Buzzer::stop(){
 count_=index_=0;playing_=active_=false;output(0);
}
void Buzzer::playEvent(ClimbingEvent ev){
 if(!Config::BUZZER_ENABLED)return;
 // Wpinka nie może przerwać sygnału odpadnięcia
 if(playing_&&priority(ev)<priority(current_))return;
 stop();current_=ev;
 // inny rytm + wysokosc dla kazdego zdarzenia; nieblokujacy millis
 switch(ev){
 case ClimbingEvent::Clip: sequence_[0]={4000,100,0};count_=1;break;
 case ClimbingEvent::ShortRope:
  sequence_[0]={3500,100,100};sequence_[1]={3500,100,100};sequence_[2]={3500,100,0};count_=3;break;
 case ClimbingEvent::Fall:
  sequence_[0]={4200,600,120};sequence_[1]={3600,600,0};count_=2;break;
 default:return;
 }
 index_=0;playing_=true;active_=true;output(sequence_[0].frequency);
 nextChange_=millis()+sequence_[0].onMs;
}
uint8_t Buzzer::priority(ClimbingEvent ev){
 return ev==ClimbingEvent::Fall?3:ev==ClimbingEvent::ShortRope?2:1;
}
void Buzzer::update(){
 if(!playing_ || !Config::BUZZER_ENABLED)return;
 uint32_t now=millis();if(int32_t(now-nextChange_)<0)return;
 if(active_){output(0);active_=false;nextChange_=now+sequence_[index_].offMs;}
 else{
  ++index_;if(index_>=count_){stop();return;}
  output(sequence_[index_].frequency);active_=true;nextChange_=now+sequence_[index_].onMs;
 }
}
