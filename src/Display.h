#pragma once
#include "Protocol.h"
#include "ClimbingEvent.h"
class Display{
public:
 void begin();
 void showWaiting();
 void showRadioError();
 void showCalibrationMissing();
 void showEvent(ClimbingEvent event,float confidence,const Proto::WireSample& sample);
};
