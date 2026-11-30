// CydData.h
// MIT License
// https://opensource.org/licenses/MIT
// Copyright (c) 2026, Lars Schumann, larsi.org@gmail.com
//
#pragma once

#include <Arduino.h>

// What the screen shows, filled by a data source (CydSource.h) and drawn by CydStation.cpp: the
// station's channel list, the latest reading of each channel, and the samples of up to kGraphs
// channels over the graph window, binned into kGraphColumns columns. A source only ever adds
// values; it never draws, and the screen never fetches.
class CydData {
 public:
  // Weather has 11 channels (0-10); a sensors location can have up to 256, far fewer in practice.
  // More than fit on one screen is fine: the value list pages (CydStation.cpp's ROWS_PER_PAGE).
  static const int kMaxChannels = 64;
  static const int kGraphs = 3;
  // 72 columns of exactly 3 px across the 216 px plot area (CydStation.cpp's drawGraphs()). A
  // source picks its window (CydSource::graphWindowSeconds()) so that one column holds about one
  // sample: 6 h for sensors (about 12 an hour), 72 h for weather (one to three an hour).
  static const int kGraphColumns = 72;

  struct Channel {
    int id = -1;
    String property;  // e.g. "Temperature"
    String unit;      // e.g. "C"; "C", "mm", "m/s" and "km" are what the US units option converts
  };

  struct Reading {
    bool valid = false;
    float value = 0;
    unsigned long epoch = 0;
  };

  // One column of a graph: sum/count give the column's average, vmin/vmax the min-max ribbon
  // when a column holds more than one sample.
  struct Column {
    bool has = false;
    int count = 0;
    float sum = 0;
    float vmin = 0;
    float vmax = 0;
  };

  // --- Channels ---
  void clearChannels() { channelCount_ = 0; }
  // Returns false once kMaxChannels are listed.
  bool addChannel(int id, const String &property, const String &unit);
  int channelCount() const { return channelCount_; }
  const Channel &channel(int index) const { return channels_[index]; }
  // The index of channel id in the list, -1 if the station has no such channel.
  int indexOf(int id) const;

  // --- Latest values ---
  void clearLatest();
  // Keeps the newest value per channel, so a source may pass several readings of a channel in
  // any order. A channel not in the list is ignored.
  void setLatest(int id, float value, unsigned long epoch);
  const Reading &latest(int index) const { return latest_[index]; }

  // --- Graphs ---
  // Clears the graphs for the window [since, since + windowSeconds) and the given channels, one
  // per graph (the same channel may be in more than one graph).
  void startHistory(unsigned long since, unsigned long windowSeconds, const int graphChannels[kGraphs]);
  // Bins one sample into every graph showing that channel. Samples outside the window are
  // dropped (a reading newer than the device's clock would otherwise land past the right edge).
  void addSample(int id, float value, unsigned long epoch);
  // Computes each graph's min and max for its y axis. Call after the last addSample().
  void finishHistory();
  int graphChannel(int graph) const { return graphChannels_[graph]; }
  bool graphHasData(int graph) const { return graphHasData_[graph]; }
  float graphMin(int graph) const { return graphMin_[graph]; }
  float graphMax(int graph) const { return graphMax_[graph]; }
  const Column &column(int graph, int col) const { return columns_[graph][col]; }

 private:
  Channel channels_[kMaxChannels];
  Reading latest_[kMaxChannels];
  int channelCount_ = 0;

  Column columns_[kGraphs][kGraphColumns];
  int graphChannels_[kGraphs] = {0, 1, 2};
  bool graphHasData_[kGraphs] = {false, false, false};
  float graphMin_[kGraphs] = {0, 0, 0};
  float graphMax_[kGraphs] = {0, 0, 0};
  unsigned long since_ = 0;
  unsigned long windowSeconds_ = 1;
};
