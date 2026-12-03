// CydStation.h
// MIT License
// https://opensource.org/licenses/MIT
// Copyright (c) 2026, Lars Schumann, larsi.org@gmail.com
//
#pragma once

// Cheap Yellow Display (ESP32-2432S028R) status station: one station's latest values and history
// graphs on the CYD's built-in 2.8" ILI9341 screen. No touch, no audio, just a display client.
//
// The library owns everything a station firmware shares: the screen (value list pages, the
// graphs page, the header and footer), Wi-Fi with the setup portal and the always-on config page
// (CydPortal.h), NTP time, and the refresh timers. Where the data comes from is a CydSource
// (CydSource.h), which a sketch brings in its own folder (examples/SensorsStation):
//
//   #include <CydStation.h>
//   #include "CydSensorsSource.h"
//
//   CydSensorsSource source;
//   void setup() { CydStation::begin(source); }
//   void loop() { CydStation::loop(); }
//
// Wi-Fi and the station are set at runtime, not compiled in: on first boot, or whenever none of
// the up to 3 saved networks connects, the board opens an access point
// ("CYD-Station-Setup-<MAC tail>") with a Wi-Fi form; once connected, the config page for the
// station and the display is at the board's LAN IP, shown at the bottom of the screen.
//
// Requires Adafruit GFX Library, Adafruit ILI9341 and ArduinoJson (7.x).

#include "CydSource.h"

namespace CydStation {

// Sets up the screen, loads the settings, connects to Wi-Fi (or runs the setup portal, which
// never returns) and starts the config page. Call from setup(). source must outlive the sketch
// (a global).
void begin(CydSource &source);

// Serves the config page, keeps Wi-Fi and time up, refreshes the data and cycles the pages. Call
// from loop().
void loop();

}  // namespace CydStation
