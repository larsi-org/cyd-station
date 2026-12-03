// CydSensorsSource.h
// MIT License
// https://opensource.org/licenses/MIT
// Copyright (c) 2026, Lars Schumann, larsi.org@gmail.com
//
#pragma once

#include <CydSource.h>

// larsi.org's sensors API (or any server with the same endpoints) for one location:
//   - <server root>locations          CSV label,prefix,... per location (the config page's list)
//   - <server root>sensors?prefix=X   JSON {"sensors":[{"value":channel,"property","unit"},...]}
//   - <server root>current?prefix=X   CSV channel,value,epoch per channel, no header
//   - <server root>data?prefix=X&sensors=a,b,c&since=T
//                                     CSV header "t,s,v", then epoch,channel,value up to now
// The server root is the section's own address, https://larsi.org/api/sensors/ by default, so the
// firmware knows nothing else about the server's layout.
//
// NVS keys: sensorsUrl (the server root, always ending in "/") and sensorsPrefix. A board that ran
// the one-sketch firmware on its sensors section (section "sensors", serverRoot
// "https://larsi.org/api/", stationPrefix) keeps that location: those keys are read until the
// first save.
class CydSensorsSource : public CydSource {
 public:
  static constexpr const char *kDefaultUrl = "https://larsi.org/api/sensors/";

  const char *id() const override { return "sensors"; }
  String setupTitle() const override { return "CYD Sensors Station"; }

  void loadSettings(Preferences &prefs) override;
  void saveSettings(Preferences &prefs) const override;
  bool hasStation() const override;
  String stationTitle() const override { return prefix_; }

  bool fetchChannels(CydData &data) override;
  bool fetchLatest(CydData &data) override;
  bool fetchHistory(CydData &data, unsigned long since, const int graphChannels[CydData::kGraphs]) override;
  // About 12 readings an hour, so 6 h gives about one per graph column.
  unsigned long graphWindowSeconds() const override { return 6UL * 3600UL; }

  String stationFormHtml(WebServer &server) override;
  std::vector<std::pair<int, String>> graphChannelOptions(WebServer &server) override;
  String applyStationForm(WebServer &server) override;

 private:
  String url_ = kDefaultUrl;
  String prefix_;
};
