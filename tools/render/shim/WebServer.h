// WebServer.h: the config page server, with no request; the sources' form code compiles, nothing calls it.
#pragma once
#include <Arduino.h>
class WebServer {
 public:
  bool hasArg(const char *) { return false; }
  bool hasArg(const String &) { return false; }
  String arg(const char *) { return ""; }
  String arg(const String &) { return ""; }
};
