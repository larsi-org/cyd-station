// SPI.h: the display's SPI bus, unused on the desktop.
#pragma once
#define HSPI 2
class SPIClass { public: SPIClass(int) {} void begin(int, int, int, int) {} };
