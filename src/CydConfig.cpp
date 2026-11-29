// CydConfig.cpp
// MIT License
// https://opensource.org/licenses/MIT
// Copyright (c) 2026, Lars Schumann, larsi.org@gmail.com
//
#include "CydConfig.h"

#include <Preferences.h>
#include <WiFi.h>

#include "CydSource.h"

namespace {

const char *kNamespace = "cydstation";

String graphKey(const CydSource &source, uint8_t i) {
  return String(source.id()[0]) + "Graph" + String(i);
}

}  // namespace

bool loadCydConfig(CydConfig &config, CydSource &source) {
  Preferences prefs;
  prefs.begin(kNamespace, true);
  for (uint8_t i = 0; i < CydConfig::kMaxNetworks; i++) {
    config.ssids[i] = prefs.getString(("ssid" + String(i)).c_str(), "");
    config.passwords[i] = prefs.getString(("password" + String(i)).c_str(), "");
  }
  config.inverseDisplay = prefs.getBool("inverseDisplay", false);
  config.fahrenheit = prefs.getBool("fahrenheit", false);
  config.displayMode = prefs.getString("displayMode", "text");

  // The one-sketch firmware's graph channels count only for the source of its section.
  bool legacy = prefs.getString("section", "") == source.id();
  for (uint8_t i = 0; i < CydData::kGraphs; i++) {
    int fallback = legacy ? prefs.getInt(("graphCh" + String(i)).c_str(), i) : i;
    config.graphChannels[i] = prefs.getInt(graphKey(source, i).c_str(), fallback);
  }

  source.loadSettings(prefs);
  prefs.end();
  return config.hasWifi();
}

void saveCydConfig(const CydConfig &config, const CydSource &source) {
  Preferences prefs;
  prefs.begin(kNamespace, false);
  for (uint8_t i = 0; i < CydConfig::kMaxNetworks; i++) {
    prefs.putString(("ssid" + String(i)).c_str(), config.ssids[i]);
    prefs.putString(("password" + String(i)).c_str(), config.passwords[i]);
  }
  prefs.putBool("inverseDisplay", config.inverseDisplay);
  prefs.putBool("fahrenheit", config.fahrenheit);
  prefs.putString("displayMode", config.displayMode);
  for (uint8_t i = 0; i < CydData::kGraphs; i++) {
    prefs.putInt(graphKey(source, i).c_str(), config.graphChannels[i]);
  }
  source.saveSettings(prefs);
  prefs.end();
}

void clearCydConfig() {
  Preferences prefs;
  prefs.begin(kNamespace, false);
  prefs.clear();
  prefs.end();
}

String macSuffix() {
  String mac = WiFi.macAddress();
  mac.replace(":", "");
  return mac.substring(mac.length() - 6);
}
