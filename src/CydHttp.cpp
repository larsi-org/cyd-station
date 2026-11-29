// CydHttp.cpp
// MIT License
// https://opensource.org/licenses/MIT
// Copyright (c) 2026, Lars Schumann
//
#include "CydHttp.h"

#include "CertBundle.h"

bool cydSplitUrl(const String &url, String &host, String &path) {
  String rest = url;
  rest.trim();
  int schemeEnd = rest.indexOf("://");
  if (schemeEnd >= 0) rest = rest.substring(schemeEnd + 3);

  int pathStart = rest.indexOf('/');
  String h = pathStart >= 0 ? rest.substring(0, pathStart) : rest;
  String p = pathStart >= 0 ? rest.substring(pathStart) : "/";
  if (h.length() == 0) return false;
  if (!p.endsWith("/")) p += "/";

  host = h;
  path = p;
  return true;
}

int cydHttpsGet(WiFiClientSecure &client, const String &host, const String &path) {
  client.setCACertBundle(kServerCertBundle, kServerCertBundleLen);
  if (!client.connect(host.c_str(), 443)) {
    Serial.println("Connect failed: " + host);
    return 0;
  }
  client.print(String("GET ") + path + " HTTP/1.1\r\n" +
               "Host: " + host + "\r\n" +
               "User-Agent: cyd-station\r\n" +
               "Connection: close\r\n\r\n");

  // "HTTP/1.1 200 OK"
  String statusLine = client.readStringUntil('\n');
  int space = statusLine.indexOf(' ');
  int status = space > 0 ? statusLine.substring(space + 1).toInt() : 0;

  while (client.connected() || client.available()) {
    String line = client.readStringUntil('\n');
    if (line == "\r" || line.length() == 0) break;
  }
  if (status != 200) Serial.println("HTTP " + String(status) + ": " + host + path);
  return status;
}

void cydForEachLine(WiFiClientSecure &client, const std::function<void(const String &)> &onLine) {
  while (client.connected() || client.available()) {
    if (client.available()) {
      String line = client.readStringUntil('\n');
      line.trim();
      if (line.length() > 0) onLine(line);
    }
  }
  client.stop();
}
