// Metar.h
// MIT License
// https://opensource.org/licenses/MIT
// Copyright (c) 2026, Lars Schumann, larsi.org@gmail.com
//
#pragma once

#include <string>

// Reads a METAR's text into the 11 channels of larsi.org's weather series, the same way
// weather-tools' Metar.kt does (github.com/larsi-org/weather-tools,
// src/main/kotlin/org/larsi/util/Metar.kt; doc/metar-values.md has every rule). So a
// WeatherStation's values match larsi.org's for the same METAR.
//
// Plain C++ on std::string, no regular expressions (std::regex costs far too much flash on an
// ESP32) and no Arduino headers, so the parser also builds and is tested on a desktop
// (test/metar_test.cpp).
//
// The channels (a value the METAR does not carry is left out):
//   0 temperature, 1 dew point (C): the remark's T group in tenths (T00281056 -> 2.8, -5.6), else
//     the body's whole degrees (03/M06).
//   2 relative humidity (%): from those two, Bolton's (1980) saturation vapor pressure over water,
//     rounded half up, at most 100.
//   3 sea level pressure (hPa): the remark's SLP group (SLP338 -> 1033.8, SLP998 -> 999.8); SLPNO
//     or none: no value.
//   4 wind direction (degrees), 5 wind speed (m/s): dddssKT (or MPS); a variable (VRB) or calm
//     (000) wind has a speed but no direction. Knots are rounded to hundredths of a m/s first,
//     then tenths, as NOAA does (17 kt = 8.745 -> 8.75 -> 8.8).
//   6 rain (mm): the remark's P group, hundredths of an inch since the last routine METAR, in mm
//     with 3 decimals, which is exact (0.01 in = 0.254 mm: P0001 -> 0.254); P0000 (a trace) is 0.
//     A station with a rain gauge (AO2, AO2A, A02) and no P group had no rain: 0. PNO (gauge
//     out), or no gauge: no value.
//   7 wind gust (m/s, rounded like the speed): the G of the wind group. None: no value, which
//     means no significant gusts. A gust not above the speed, or above 150 kt, is a typo: none.
//   8 clouds: the most covered layer, i.e. the total cover: FEW 2, SCT 4, BKN 6, OVC and VV (sky
//     obscured) 10, CLR/SKC/NCD/NSC/CAVOK 0. No cloud group: no value, not "clear".
//   9 present weather: the body's weather groups as one WMO code table 4677 number, the highest
//     (17, thunderstorm, ranks above 20-49): -RA BR -> 61. None: no value, which means no
//     significant weather. weatherName() gives a short text for a code.
//   10 visibility (km, hundredths): the prevailing visibility in statute miles (10SM -> 16.09,
//     1 1/2SM -> 2.41, M1/4SM and P6SM their bound) or meters (9999 -> 10.00).
// Only the body (before RMK, and before a NOSIG/BECMG/TEMPO trend) is read for wind, visibility,
// weather, temperatures and clouds, so remarks such as "FEW CB" cannot pass for a layer. A leading
// report type ("METAR KROC ...", as AWC sends it) is read past like the station and the time.
// Metar.kt first cuts GHCNh's raw text to one report (firstReport); AWC's reports, the only ones
// read here, are one report each already.
namespace Metar {

const int kChannels = 11;

const int TEMPERATURE = 0;
const int DEW_POINT = 1;
const int RELATIVE_HUMIDITY = 2;
const int PRESSURE = 3;
const int WIND_DIRECTION = 4;
const int WIND_SPEED = 5;
const int RAIN = 6;
const int WIND_GUST = 7;
const int CLOUDS = 8;
const int PRESENT_WEATHER = 9;
const int VISIBILITY = 10;

struct Values {
  bool has[kChannels] = {};
  // In the channel's unit: tenths for 0, 1, 3, 5 and 7, hundredths for 10, thousandths for 6,
  // whole numbers for 2, 4, 8 and 9. Computed from whole numbers of those, so a value prints
  // exactly at its decimals.
  float value[kChannels] = {};
};

Values parse(const std::string &metar);

// A short English name of a WMO 4677 code as parse() gives it ("Light rain", "Thunderstorm"),
// at most 18 characters; "Code nn" for a code parse() never gives.
std::string weatherName(int code);

// What a present weather code shows as an icon. One group per icon and color, so a small screen
// reads the kind of weather at a glance; the name says the rest. NONE for no weather (0) and for a
// code parse() never gives.
enum class WeatherGroup { NONE, RAIN, DRIZZLE, SHOWERS, FREEZING, SNOW, MIXED, HAIL, THUNDER, FOG, DUST, SQUALL, TORNADO };
WeatherGroup weatherGroup(int code);

// The cloud cover's name as parse() gives it in tenths: 0 Clear, 2 Few, 4 Scattered, 6 Broken,
// 10 Overcast (a sky hidden by fog, VV, is 10 too). Another value takes the nearest.
std::string skyCoverName(float tenths);

// The 16-point compass name of a direction in degrees (250 -> "WSW"). A METAR gives tens of
// degrees, finer than the 22.5 degrees between points, so a screen shows both.
std::string compassPoint(int degrees);

// Whether the remarks carry a sea level pressure (SLPddd; SLPNO does not count). A routine METAR
// of a station that reports it does, a special report does not, so in an hour where one report
// has it, the ones without it are specials.
bool hasSeaLevelPressure(const std::string &metar);

bool hasTGroup(const std::string &metar);

// The report type, "METAR" or "SPECI", when the text starts with one; else "".
std::string reportType(const std::string &metar);

// Whether the report is a correction: a COR among the words up to the time group and the report
// modifiers right after it, AUTO and COR in either order ("METAR KEYW 151653Z COR ...",
// "METAR COR KNKT ...", "KBLV 270155Z AUTO COR ..."); a COR in the remarks does not count, and
// without a time group it is not one. Metar.kt's isCorrection.
bool isCorrection(const std::string &metar);

// The station id: the token after the report type, else the first token.
std::string station(const std::string &metar);

// The report time, the body's ddhhmmZ token. False when there is none.
bool reportTime(const std::string &metar, int &day, int &hour, int &minute);

}  // namespace Metar
