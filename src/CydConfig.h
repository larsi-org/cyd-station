// CydConfig.h
// MIT License
// https://opensource.org/licenses/MIT
// Copyright (c) 2026, Lars Schumann, larsi.org@gmail.com
//
#pragma once

// The settings every firmware shares, persisted to NVS (namespace "cydstation"): up to
// kMaxNetworks known Wi-Fi networks (most recently added first) and the display preferences. The
// station itself (which service, which station) belongs to the source (CydSource.h), which keeps
// its own keys in the same namespace, so a board flashed with another firmware and back keeps
// each firmware's station. Trimmed down from sensor-node's SensorNodeConfig.h
// (~/Arduino/libraries/sensor-node), minus sensor-node's write path (device name and ID, API
// key, log interval).
//
// Keys: ssid0-2, password0-2, inverseDisplay, fahrenheit, displayMode, and the graph channels
// per source, "<first letter of the source's id>Graph0-2" ("sGraph0"). The one-sketch firmware
// before the library stored its graph channels as graphCh0-2 next to a "section" key; a source
// whose id matches that section takes them over until its own are saved.

#include <Arduino.h>

#include "CydData.h"

class CydSource;

struct CydConfig {
  static const uint8_t kMaxNetworks = 3;
  String ssids[kMaxNetworks];
  String passwords[kMaxNetworks];

  // White background and darker text instead of the default dark background.
  bool inverseDisplay = false;

  // US units: any channel with unit "C" in Fahrenheit, "mm" (rain) in inches, "m/s" (wind) in mph
  // and "km" (visibility) in miles; pressure stays hPa. The servers always send metric units, so it
  // is a display choice only. Stored under the key "fahrenheit", its name when it converted
  // temperature and rain only, so a board keeps its choice.
  bool usUnits = false;

  // "text", "graphs" or "both": which pages the screen cycles through, the value list pages, the
  // one graphs page, or both in turn.
  String displayMode = "text";

  // Which channel each of the graphs page's 3 rows shows. Any channel the station reports can go
  // in any row.
  int graphChannels[CydData::kGraphs] = {0, 1, 2};

  bool hasWifi() const { return ssids[0].length() > 0; }
};

// Reads the shared settings and the source's own (source.loadSettings()). Returns
// config.hasWifi(); whether a station is set is source.hasStation().
bool loadCydConfig(CydConfig &config, CydSource &source);

// Writes the shared settings and the source's own (source.saveSettings()).
void saveCydConfig(const CydConfig &config, const CydSource &source);

// Erases every saved setting, all firmwares' included.
void clearCydConfig();

// Last 6 hex digits of WiFi.macAddress() (the per-device tail, not the vendor OUI), for a unique
// setup access point name.
String macSuffix();
