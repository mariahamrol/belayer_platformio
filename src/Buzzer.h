#pragma once
#include <stdint.h>
#include "ClimbingEvent.h"
class Buzzer{
public:
 void begin();
 void playEvent(ClimbingEvent ev);
 void update();
 void stop();
private:
 struct Tone{uint16_t frequency,onMs,offMs;};
 Tone sequence_[4]{};
 uint8_t count_=0,index_=0;
 bool active_=false,playing_=false;
 uint32_t nextChange_=0;
 void output(uint16_t frequency);
};
