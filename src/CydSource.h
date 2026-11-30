// CydSource.h
// MIT License
// https://opensource.org/licenses/MIT
// Copyright (c) 2026, Lars Schumann, larsi.org@gmail.com
//
#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include <WebServer.h>

#include <utility>
#include <vector>

#include "CydData.h"

// Where a station's data comes from. The library (CydStation.h) owns the screen, Wi-Fi, time and
// the config page; a source owns everything about one data service: which station is picked and
// how (its part of the config page and its own NVS keys), and the three fetches that fill
// CydData. Each example sketch picks one source:
//   - CydSensorsSource: larsi.org's api/sensors/ (SensorsStation)
//
// The base calls fetchChannels() on start and once an hour, and fetchLatest() and, when a page
// shows graphs, fetchHistory() every 5 minutes. A fetch returns false on a failed request; the
// screen then keeps what it has.
class CydSource {
 public:
  virtual ~CydSource() {}

  // Short name of the service, e.g. "sensors". Prefixes the NVS keys the base stores per source
  // (the graph channels), so the firmwares keep separate settings on one board. Also the value
  // of the "section" key the one-sketch firmware before the library stored, which a source reads
  // to take over that firmware's settings.
  virtual const char *id() const = 0;
  // Title of the config page, e.g. "CYD Sensors Station".
  virtual String setupTitle() const = 0;

  // --- Settings (NVS) ---
  // Reads the source's own keys. prefs is open read-only on the library's namespace.
  virtual void loadSettings(Preferences &prefs) = 0;
  // Writes the source's own keys. prefs is open read-write.
  virtual void saveSettings(Preferences &prefs) const = 0;
  // Whether a station is picked; until then the screen asks to visit the config page.
  virtual bool hasStation() const = 0;
  // The screen's header line, e.g. the station's prefix.
  virtual String stationTitle() const = 0;

  // --- Data ---
  virtual bool fetchChannels(CydData &data) = 0;
  virtual bool fetchLatest(CydData &data) = 0;
  // Calls data.startHistory(since, graphWindowSeconds(), graphChannels), data.addSample() per
  // sample and data.finishHistory().
  virtual bool fetchHistory(CydData &data, unsigned long since, const int graphChannels[CydData::kGraphs]) = 0;
  virtual unsigned long graphWindowSeconds() const = 0;
  // The value list's text for a channel's latest value, "" for the default (the number with one
  // decimal and the unit). For a value that is a code, not an amount (weather's present weather).
  virtual String formatValue(int channel, float value) const { return ""; }

  // --- Config page ---
  // The station part of the config page (inputs, a station list, any script). The page is
  // reloaded with GET by its Refresh button, carrying every field, so a field's argument, when
  // present, wins over the saved setting: server.hasArg(name) ? server.arg(name) : saved.
  virtual String stationFormHtml(WebServer &server) = 0;
  // {channel, label} for the Graph 1-3 dropdowns, for the station currently chosen in the form
  // (same argument rule as above).
  virtual std::vector<std::pair<int, String>> graphChannelOptions(WebServer &server) = 0;
  // Takes the station fields of a saved form. Returns "" when they are valid, else the error
  // shown to the user (plain text); nothing is saved then.
  virtual String applyStationForm(WebServer &server) = 0;
};
