// Metar.h
// MIT License
// https://opensource.org/licenses/MIT
// Copyright (c) 2026, Lars Schumann, larsi.org@gmail.com
//
#pragma once

#include <string>

// Reads a METAR's text into the 7 channels of larsi.org's weather series, the same way
// weather-tools' Metar.kt does (github.com/larsi-org/weather-tools,
// src/main/kotlin/org/larsi/util/Metar.kt), which reads it as NOAA's GHCNh archive does. So a
// WeatherStation's values match larsi.org's for the same METAR.
//
// Plain C++ on std::string, no regular expressions (std::regex costs far too much flash on an
// ESP32) and no Arduino headers, so the parser also builds and is tested on a desktop
// (test/metar_test.cpp).
//
// The channels:
//   0 temperature, 1 dew point (C): the remark's T group in tenths (T00281056 -> 2.8, -5.6), else
//     the body's whole degrees (03/M06).
//   2 relative humidity (%): from those two, Bolton's (1980) saturation vapor pressure over water,
//     rounded half up, at most 100.
//   3 sea level pressure (hPa): the remark's SLP group (SLP338 -> 1033.8, SLP998 -> 999.8); SLPNO
//     or none: no value.
//   4 wind direction (degrees), 5 wind speed (m/s): dddssKT (or MPS), gusts ignored; a variable
//     (VRB) or calm (000) wind has a speed but no direction. Knots are rounded to hundredths of a
//     m/s first, then tenths, as NOAA does (17 kt = 8.745 -> 8.75 -> 8.8).
//   6 clouds: the most covered layer, i.e. the total cover: FEW 2, SCT 4, BKN 6, OVC and VV (sky
//     obscured) 10, CLR/SKC/NCD/NSC/CAVOK 0. No cloud group: no value, not "clear".
// Only the body (before RMK) is read for wind, temperatures and clouds, so remarks such as
// "FEW CB" cannot pass for a layer. A leading report type ("METAR KROC ...", as AWC sends it) is
// read past like the station and the time.
namespace Metar {

const int kChannels = 7;

struct Values {
  bool has[kChannels] = {false, false, false, false, false, false, false};
  // In the channel's unit; tenths where the channel has them (0, 1, 3, 5), whole numbers for
  // 2, 4 and 6. Computed from whole tenths, so a value prints exactly with one decimal.
  float value[kChannels] = {0, 0, 0, 0, 0, 0, 0};
};

Values parse(const std::string &metar);

// Whether the remarks carry the T group (temperature and dew point in tenths). The routine
// hourly METAR does; an extra METAR a few minutes later in the same hour mostly does not (KBLV
// 2025-01-05: 13:55 "... SLP215 P0003 T10361049", 13:57 "... CIG 009V011 SLP215").
bool hasTGroup(const std::string &metar);

// The report type, "METAR" or "SPECI", when the text starts with one; else "".
std::string reportType(const std::string &metar);

// The station id: the token after the report type, else the first token.
std::string station(const std::string &metar);

// The report time, the body's ddhhmmZ token. False when there is none.
bool reportTime(const std::string &metar, int &day, int &hour, int &minute);

}  // namespace Metar
