// CydWeatherSource.h
// MIT License
// https://opensource.org/licenses/MIT
// Copyright (c) 2026, Lars Schumann, larsi.org@gmail.com
//
#pragma once

#include <vector>

#include <CydSource.h>
#include "Metar.h"

// One US METAR station, read straight from NOAA's Aviation Weather Center data API
// (https://aviationweather.gov/data/api/), no key needed:
//   - /api/data/metar?ids=KROC&format=raw&hours=73
//       one report per line, newest first ("METAR KROC 291754Z ..." or "SPECI ..."); HTTP 204
//       when the station sent nothing in that time. One request every 5 minutes covers both the
//       latest values and the 72 h graph (about 100 reports, 10 KB, for KROC; AWC answers at most
//       400).
//   - /api/data/metar?ids=@NY&format=raw&hours=1
//       every station of a state that reported in the last hour (the config page's list; Texas,
//       the most, has about 190 stations and 380 reports, under the 400 limit; 2 hours would not
//       be).
//   - /api/data/stationinfo?ids=KROC,KBUF&format=json
//       the stations' names ("site") and states. It does not take @NY (HTTP 204).
// AWC asks for no more than 100 requests a minute, far above what this does.
//
// Which reports count (weather-tools' doc/hourly-metars.md has the measurements; Metar.kt's
// hourly() goes on to keep one per hour, this keeps every routine report):
//   1. METARs only: a SPECI is a special report on a change in the weather, not the routine
//      observation (in KROC's 72 h on 2026-11-29, 30 of 102 reports were SPECIs).
//   2. Within one UTC clock hour where a METAR has a sea level pressure (SLPddd), the ones without
//      it are dropped: the routine METAR of a station that reports it carries it, a special does
//      not, and a special's rain group starts again after the routine METAR (KDEN 2026-09-18:
//      23:53 P0085, 23:59 P0000).
//   3. Within one UTC clock hour, a METAR without a T group is dropped when the hour has one with
//      it: some stations, mostly military fields (KBLV, KCVS, KLRF, ...), send an extra METAR a
//      few minutes after the routine one that has whole degrees only (KBLV 2025-01-05: 13:55
//      T10361049 = -3.6 C, 13:57 without it, -4 C).
// Everything else is drawn, the :15 and :35 METARs of 20-minute stations (KLAM, KPNA and many small
// airports) included where they carry what the hour's :55 does. A report's time is its text's
// ddhhmmZ. The latest values are the newest report's; a value it does not carry (no SLP, a calm
// wind's direction) shows as "no data", not an older report's value, except gust and present
// weather, whose absence means none: they show "None".
//
// The channels are larsi.org's (api/weather/sensors), 0-10 as Metar.h reads them. Present weather
// (9) is a WMO 4677 code: the value list shows its name (Metar::weatherName) with an icon for its
// group (Metar::weatherGroup, the bitmaps in WeatherIcons.h), and it is not offered as a graph,
// like on larsi.org. Clouds (8) show as their name (Clear, Few, Scattered, Broken, Overcast) with
// the sky cover circle of weather maps.
//
// Every value comes from the newest report, so the value list is one page (valueLayout()): present
// weather on top, then temperatures, pressure, wind, and rain, clouds and visibility, with the
// report's age once in the footer.
//
// US stations only for now. Small automated airports (KSDC, KOLE, ...) send whole degrees and no
// SLP; the config page marks them. Stations outside the US send no RMK section (no T group, no
// SLP) and QNH instead; what channel 3 shows for them is still to be decided.
//
// NVS keys: wxStation (ICAO id, uppercase), wxState (two letters), wxName (AWC's "site"). A board
// that ran the one-sketch firmware on larsi.org's weather section (section "weather",
// stationPrefix "kroc") keeps that station: the prefix is read, uppercased, until the first save.
class CydWeatherSource : public CydSource {
 public:
  const char *id() const override { return "weather"; }
  String setupTitle() const override { return "CYD Weather Station"; }

  void loadSettings(Preferences &prefs) override;
  void saveSettings(Preferences &prefs) const override;
  bool hasStation() const override { return station_.length() > 0; }
  String stationTitle() const override { return station_; }

  bool fetchChannels(CydData &data) override;
  bool fetchLatest(CydData &data) override;
  bool fetchHistory(CydData &data, unsigned long since, const int graphChannels[CydData::kGraphs]) override;
  // One to three METARs an hour, so 72 h gives about one per graph column.
  unsigned long graphWindowSeconds() const override { return 72UL * 3600UL; }
  String formatValue(int channel, float value) const override;
  std::vector<int> valueLayout() const override;
  bool drawValueIcon(Adafruit_GFX &gfx, int x, int y, int channel, float value, uint16_t valueColor,
                     bool inverse) const override;

  String stationFormHtml(WebServer &server) override;
  std::vector<std::pair<int, String>> graphChannelOptions(WebServer &server) override;
  String applyStationForm(WebServer &server) override;

 private:
  struct Report {
    unsigned long epoch;
    Metar::Values values;
  };

  // Fetches the last 73 h and keeps the reports that count (above), oldest first. False on a
  // failed request; an empty list (HTTP 204) is a success.
  bool fetchReports();

  String station_;
  String state_;
  String name_;
  std::vector<Report> reports_;
  unsigned long reportsFetchedMs_ = 0;
  bool haveReports_ = false;
};
