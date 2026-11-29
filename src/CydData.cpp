// CydData.cpp
// MIT License
// https://opensource.org/licenses/MIT
// Copyright (c) 2026, Lars Schumann, larsi.org@gmail.com
//
#include "CydData.h"

bool CydData::addChannel(int id, const String &property, const String &unit) {
  if (channelCount_ >= kMaxChannels) return false;
  channels_[channelCount_].id = id;
  channels_[channelCount_].property = property;
  channels_[channelCount_].unit = unit;
  latest_[channelCount_] = Reading();
  channelCount_++;
  return true;
}

int CydData::indexOf(int id) const {
  for (int i = 0; i < channelCount_; i++) {
    if (channels_[i].id == id) return i;
  }
  return -1;
}

void CydData::clearLatest() {
  for (int i = 0; i < channelCount_; i++) latest_[i] = Reading();
}

void CydData::setLatest(int id, float value, unsigned long epoch) {
  int index = indexOf(id);
  if (index < 0) return;
  Reading &r = latest_[index];
  if (r.valid && r.epoch > epoch) return;
  r.valid = true;
  r.value = value;
  r.epoch = epoch;
}

void CydData::startHistory(unsigned long since, unsigned long windowSeconds,
                           const int graphChannels[kGraphs]) {
  since_ = since;
  windowSeconds_ = windowSeconds > 0 ? windowSeconds : 1;
  for (int g = 0; g < kGraphs; g++) {
    graphChannels_[g] = graphChannels[g];
    graphHasData_[g] = false;
    for (int c = 0; c < kGraphColumns; c++) columns_[g][c] = Column();
  }
}

void CydData::addSample(int id, float value, unsigned long epoch) {
  if (epoch < since_ || epoch - since_ >= windowSeconds_) return;
  int col = (int)((unsigned long long)(epoch - since_) * kGraphColumns / windowSeconds_);
  col = constrain(col, 0, kGraphColumns - 1);

  for (int g = 0; g < kGraphs; g++) {
    if (graphChannels_[g] != id) continue;
    Column &c = columns_[g][col];
    if (!c.has) {
      c.has = true;
      c.vmin = c.vmax = value;
    } else {
      c.vmin = min(c.vmin, value);
      c.vmax = max(c.vmax, value);
    }
    c.sum += value;
    c.count++;
  }
}

void CydData::finishHistory() {
  for (int g = 0; g < kGraphs; g++) {
    bool any = false;
    float mn = 0, mx = 0;
    for (int c = 0; c < kGraphColumns; c++) {
      const Column &col = columns_[g][c];
      if (!col.has) continue;
      if (!any) {
        mn = col.vmin;
        mx = col.vmax;
        any = true;
      } else {
        mn = min(mn, col.vmin);
        mx = max(mx, col.vmax);
      }
    }
    graphHasData_[g] = any;
    graphMin_[g] = mn;
    graphMax_[g] = mx;
  }
}
