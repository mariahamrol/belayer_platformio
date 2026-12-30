#include "Display.h"
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <Arduino.h>
#include <SPI.h>
#include "Config.h"

// ST7735 160x128, obrót 1
namespace {
Adafruit_ST7735 tft(Config::TFT_CS, Config::TFT_DC, Config::TFT_RST);

uint16_t eventColor(ClimbingEvent e) {
  switch (e) {
    case ClimbingEvent::Climbing: return ST77XX_GREEN;
    case ClimbingEvent::Fall: return ST77XX_RED;
    case ClimbingEvent::ShortRope:
    case ClimbingEvent::Block: return ST77XX_YELLOW;
    case ClimbingEvent::Clip: return ST77XX_CYAN;
    default: return ST77XX_WHITE;
  }
}
}  // namespace

void Display::begin() {
  SPI.begin(Config::SPI_SCK, Config::SPI_MISO, Config::SPI_MOSI, Config::TFT_CS);
  tft.initR(INITR_BLACKTAB);
  tft.setRotation(1);
  tft.setTextWrap(false);
  tft.fillScreen(ST77XX_BLACK);
}

void Display::field(uint8_t i, int16_t x, int16_t y, int16_t w, int16_t h, uint8_t size, uint16_t color, const char* text) {
  if (strncmp(shown_[i], text, sizeof(shown_[i])) == 0 && shownColor_[i] == color) return;
  tft.fillRect(x, y, w, h, ST77XX_BLACK);
  tft.setTextSize(size);
  tft.setTextColor(color);
  tft.setCursor(x, y);
  tft.print(text);
  strlcpy(shown_[i], text, sizeof(shown_[i]));
  shownColor_[i] = color;
}

void Display::show(const DisplayState& s) {
  char t[28];
  // Górny pasek: połączenia
  field(0, 4, 4, 76, 10, 1, s.link ? ST77XX_GREEN : ST77XX_RED, s.link ? "WSPINACZ OK" : "BRAK WSPIN.");
  field(1, 92, 4, 64, 10, 1, s.phone ? ST77XX_CYAN : ST77XX_WHITE, s.phone ? "TELEFON OK" : "bez tel.");

  const char* title = "";
  uint16_t color = ST77XX_WHITE;
  char line1[28] = "", line2[28] = "", line3[28] = "";
  switch (s.screen) {
    case DisplayState::RadioError:
      title = "BLAD RADIA"; color = ST77XX_RED;
      strlcpy(line1, "sprawdz modul i zasilanie", sizeof(line1));
      break;
    case DisplayState::NoLink:
      title = "CZEKAM..."; color = ST77XX_YELLOW;
      strlcpy(line1, "wlacz urzadz. wspinacza", sizeof(line1));
      break;
    case DisplayState::Ready:
      title = "GOTOWE"; color = ST77XX_GREEN;
      strlcpy(line1, "start: przycisk 5s lub tel", sizeof(line1));
      break;
    case DisplayState::Taring:
      title = "TAROWANIE"; color = ST77XX_YELLOW;
      strlcpy(line1, "nie obciazaj liny", sizeof(line1));
      break;
    case DisplayState::Downloading:
      title = "WYSYLANIE"; color = ST77XX_CYAN;
      strlcpy(line1, "sesja -> telefon", sizeof(line1));
      break;
    case DisplayState::Session:
      if (!s.link) { title = "BRAK LACZN."; color = ST77XX_RED; }
      else if (!s.calibrated) { title = "BEZ MODELU"; color = ST77XX_YELLOW; }
      else { title = eventName(s.event); color = eventColor(s.event); }
      if (s.link && !s.calibrated) strlcpy(line1, "brak kalibracji/czujnika", sizeof(line1));
      else snprintf(line1, sizeof(line1), "%lu:%02lu  zdarzenia: %u", static_cast<unsigned long>(s.seconds / 60),
                    static_cast<unsigned long>(s.seconds % 60), s.eventCount);
      if (s.lastEvent != ClimbingEvent::Unknown) snprintf(line2, sizeof(line2), "ostatnie: %s", eventName(s.lastEvent));
      if (s.logFull) strlcpy(line3, "PAMIEC PELNA", sizeof(line3));
      else if (s.hasForce && s.hasAltitude)
        snprintf(line3, sizeof(line3), "%d N   %s%d.%d m", s.forceN, s.altitudeDm < 0 ? "-" : "", abs(s.altitudeDm) / 10, abs(s.altitudeDm) % 10);
      break;
  }
  strlcpy(t, title, sizeof(t));
  field(2, 4, 34, 156, 18, 2, color, t);
  field(3, 4, 68, 156, 10, 1, ST77XX_WHITE, line1);
  field(4, 4, 86, 156, 10, 1, ST77XX_WHITE, line2);
  field(5, 4, 108, 156, 10, 1, s.logFull ? ST77XX_YELLOW : ST77XX_WHITE, line3);
}
