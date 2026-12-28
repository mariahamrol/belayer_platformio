#include "StatusLed.h"
#include "Config.h"
#include <Arduino.h>
void StatusLed::begin(){pinMode(Config::BLUE_LED_PIN,OUTPUT);setConnected(false);}
void StatusLed::setConnected(bool connected){digitalWrite(Config::BLUE_LED_PIN,(connected==Config::BLUE_LED_ACTIVE_HIGH)?HIGH:LOW);}
