// Adafruit_ILI9341.h
// The CYD's screen as a 240 x 320 in-memory canvas, same drawing calls as the panel.
#pragma once
#include <Adafruit_GFX.h>
#include <SPI.h>
class Adafruit_ILI9341 : public GFXcanvas16 {
 public:
  Adafruit_ILI9341(SPIClass *, int, int, int) : GFXcanvas16(240, 320) {}
  void begin() {}
};
