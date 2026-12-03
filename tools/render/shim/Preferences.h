// Preferences.h: the NVS store as a map, so a source reads the station the render script sets.
#pragma once
#include <Arduino.h>
#include <map>
class Preferences {
 public:
  std::map<String, String> kv;
  bool isKey(const char *k) { return kv.count(k) > 0; }
  String getString(const char *k, const String &d) { return kv.count(k) ? kv[k] : d; }
  size_t putString(const char *k, const String &v) { kv[k] = v; return v.length(); }
  int32_t getInt(const char *k, int32_t d) { return kv.count(k) ? kv[k].toInt() : d; }
  bool getBool(const char *k, bool d) { return kv.count(k) ? kv[k] == "1" : d; }
};
