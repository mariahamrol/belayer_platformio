#pragma once
#include <stdint.h>
enum class ClimbingEvent:uint8_t{Unknown,Climbing,Block,Clip,Fall,ShortRope,NoData,Calibrate};
inline const char* eventName(ClimbingEvent e){
 switch(e){
  case ClimbingEvent::Climbing:return "WSPINACZKA";
  case ClimbingEvent::Block:return "BLOK LINY";
  case ClimbingEvent::Clip:return "WPINKA";
  case ClimbingEvent::Fall:return "ODPADNIECIE";
  case ClimbingEvent::ShortRope:return "KROTKA LINA";
  case ClimbingEvent::NoData:return "BRAK DANYCH";
  case ClimbingEvent::Calibrate:return "BRAK KALIBRACJI";
  default:return "ANALIZA...";
 }
}
