// Arduino.h
// Desktop stand-in for the ESP32 Arduino core: just what cyd-station's drawing and fetch code use.
#pragma once
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <algorithm>
#include "pgmspace.h"
#include "stdlib_noniso.h"
#include "WString.h"
#include "Print.h"
#include "Stream.h"
using std::min;
using std::max;
typedef bool boolean;
typedef uint8_t byte;
#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define INPUT 0
unsigned long millis();
void delay(unsigned long);
inline void pinMode(int, int) {}
inline void digitalWrite(int, int) {}
inline void yield() {}
class HostSerial : public Print {
 public:
  void begin(unsigned long) {}
  size_t write(uint8_t c) override { fputc(c, stderr); return 1; }
};
extern HostSerial Serial;
struct HostEsp { void restart() { exit(1); } };
extern HostEsp ESP;
#ifndef PI
#define PI 3.1415926535897932384626433832795
#endif
#define DEG_TO_RAD 0.017453292519943295769236907684886
#define radians(deg) ((deg) * DEG_TO_RAD)
#define constrain(amt, low, high) ((amt) < (low) ? (low) : ((amt) > (high) ? (high) : (amt)))
#define _swap_int16_t(a, b) { int16_t t = a; a = b; b = t; }
