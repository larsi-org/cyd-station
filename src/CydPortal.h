// CydPortal.h
// MIT License
// https://opensource.org/licenses/MIT
// Copyright (c) 2026, Lars Schumann, larsi.org@gmail.com
//
#pragma once

#include <Arduino.h>

class CydSource;

// Blocks forever: brings up an open Wi-Fi access point ("CYD-Station-Setup-<MAC tail>") with a
// captive portal (network picker and password only; the station is set separately, see below),
// saves what is submitted, then restarts the device. Trimmed down from sensor-node's
// SensorNodePortal.h/.cpp: the same network picker, NVS and DNS-hijack mechanics.
void runCydSetupPortal(CydSource &source);

// The station config page, reachable at the device's normal LAN IP once it is on the network: no
// DNS hijack, no blocking. The source's station fields (CydSource::stationFormHtml()), then the
// display mode, the 3 graph channels and the display checkboxes. Call once after a successful
// connect, then handleCydConfigServer() every loop() pass; configServerSaved() turns true once a
// valid form is saved, and the caller restarts the device.
void startCydConfigServer(CydSource &source);
void handleCydConfigServer();
bool configServerSaved();

// A searchable station dropdown for a source's form fields: a search box and a <select> named
// name holding optionsHtml (the <option> elements), with a script that filters the options as
// the user types. No extra request: the list is already in the page.
String cydStationSelect(const String &name, const String &optionsHtml);

// &, <, >, and " as HTML entities, for text and attribute values on the config page.
String cydHtmlEscape(const String &in);
