#include "EventManager.h"
#include "Config.h"
void EventManager::reset(){current_=previous_=ClimbingEvent::Unknown;confidence_=0;streak_=0;lastAlarmMs_=0;}
bool EventManager::process(ClimbingEvent candidate,float confidence,uint32_t nowMs){
 if(confidence<Config::AI_THRESHOLD||candidate==ClimbingEvent::Unknown){
  previous_=ClimbingEvent::Unknown;streak_=0;current_=ClimbingEvent::Unknown;confidence_=0;return false;
 }
 if(candidate==previous_){if(streak_<255)++streak_;}
 else{previous_=candidate;streak_=1;}
 if(streak_<Config::AI_CONFIRM)return false;
 bool changed=(candidate!=current_);
 current_=candidate;confidence_=confidence;
 if(candidate==ClimbingEvent::Climbing)return changed;
 if(changed||uint32_t(nowMs-lastAlarmMs_)>=Config::EVENT_RETRIGGER_MS){
  lastAlarmMs_=nowMs;return true;
 }
 return false;
}
