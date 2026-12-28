#include "Display.h"
#include "Config.h"
#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
namespace{Adafruit_ST7735 tft(Config::TFT_CS,Config::TFT_DC,Config::TFT_RST);}
void Display::begin(){
 SPI.begin(Config::SPI_SCK,Config::SPI_MISO,Config::SPI_MOSI,Config::TFT_CS);
 tft.initR(INITR_BLACKTAB);tft.setRotation(1);
 tft.fillScreen(ST77XX_BLACK);tft.setTextSize(2);tft.setTextColor(ST77XX_WHITE);
 tft.setCursor(5,5);tft.print("BELAYER");showWaiting();
}
static void message(const char* text,uint16_t c){
 tft.fillRect(0,30,160,98,ST77XX_BLACK);tft.setTextColor(c);tft.setTextSize(1);
 tft.setCursor(5,56);tft.print(text);
}
void Display::showWaiting(){message("BRAK DANYCH nRF24",ST77XX_RED);}
void Display::showRadioError(){message("BLAD MODULU nRF24",ST77XX_RED);}
void Display::showCalibrationMissing(){message("USTAW KALIBRACJE CAL",ST77XX_YELLOW);}
void Display::showEvent(ClimbingEvent ev,float conf,const Proto::WireSample& p){
 tft.fillRect(0,30,160,98,ST77XX_BLACK);
 uint16_t color=ST77XX_WHITE;
 if(ev==ClimbingEvent::Climbing)color=ST77XX_GREEN;
 else if(ev==ClimbingEvent::Fall)color=ST77XX_RED;
 else if(ev==ClimbingEvent::ShortRope||ev==ClimbingEvent::Block)color=ST77XX_YELLOW;
 else if(ev==ClimbingEvent::Clip)color=ST77XX_CYAN;
 tft.setTextSize(2);tft.setTextColor(color);tft.setCursor(3,37);tft.print(eventName(ev));
 tft.setTextSize(1);tft.setTextColor(ST77XX_WHITE);
 tft.setCursor(5,72);tft.print("Model: ");tft.print(conf*100,0);tft.print("%");
 tft.setCursor(5,87);tft.print("RAW: ");tft.print(p.load_raw);
 tft.setCursor(5,102);tft.print("SEQ: ");tft.print(p.seq);
 tft.setCursor(5,115);tft.setTextColor(ST77XX_GREEN);tft.print("nRF24 OK");
}
