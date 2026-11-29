// CydHttp.h
// MIT License
// https://opensource.org/licenses/MIT
// Copyright (c) 2026, Lars Schumann
//
#pragma once

#include <Arduino.h>
#include <WiFiClientSecure.h>

#include <functional>

// The one HTTPS GET every source uses. The certificate is checked against CertBundle.h's roots
// (larsi.org's and aviationweather.gov's both chain to one of them). Requests send the
// User-Agent "cyd-station" and "Connection: close", and the body is read until the server closes
// the connection. Both servers answer with a Content-Length, never chunked, so the body is read
// as is.

// Splits a URL like "https://larsi.org/api/sensors/" into a bare host ("larsi.org") and a path
// that starts and ends with "/" ("/api/sensors/"). The scheme is ignored: requests always go out
// over TLS on port 443. Returns false (host and path untouched) when there is no host.
bool cydSplitUrl(const String &url, String &host, String &path);

// Connects to host, sends GET path, reads the status line and the headers, and leaves client at
// the start of the body. Returns the HTTP status (200, 204, ...), or 0 when the connection or the
// request failed.
int cydHttpsGet(WiFiClientSecure &client, const String &host, const String &path);

// Calls onLine for each non-empty line of the body, trimmed, then closes the connection.
void cydForEachLine(WiFiClientSecure &client, const std::function<void(const String &)> &onLine);
