#pragma once
#include "ClimbingEvent.h"
class EventManager{
public:
 void reset();
 // true tylko przy zmianie stabilnego rozpoznania lub ponownym potwierdzeniu po czasie
 bool process(ClimbingEvent candidate,float confidence,uint32_t nowMs);
 ClimbingEvent current()const{return current_;}
 float confidence()const{return confidence_;}
private:
 ClimbingEvent current_=ClimbingEvent::Unknown,previous_=ClimbingEvent::Unknown;
 float confidence_=0;
 uint8_t streak_=0;
 uint32_t lastAlarmMs_=0;
};
