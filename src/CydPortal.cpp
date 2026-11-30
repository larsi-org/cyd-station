// CydPortal.cpp
// MIT License
// https://opensource.org/licenses/MIT
// Copyright (c) 2026, Lars Schumann, larsi.org@gmail.com
//
#include "CydPortal.h"

#include <DNSServer.h>
#include <WebServer.h>
#include <WiFi.h>

#include <algorithm>
#include <utility>
#include <vector>

#include "CydConfig.h"
#include "CydSource.h"

namespace {

const byte kDnsPort = 53;
DNSServer dnsServer;
WebServer server(80);
bool saved = false;
CydSource *source = nullptr;

// larsi.org's real favicon.ico (318 bytes), base64-inlined as a data URI -- avoids a separate
// /favicon.ico route and the flash cost of a PROGMEM byte array, and the browser never makes a
// second request for it, so it also sidesteps the AP-mode portal's auto-favicon-fetch otherwise
// bouncing off handleNotFound()'s redirect back to "/". Re-derive with
// `base64 -w0 favicon.ico` if the site's icon ever changes.
const char *kFaviconLink =
    "<link rel=\"icon\" type=\"image/x-icon\" href=\"data:image/x-icon;base64,"
    "AAABAAEAEBAQAAAABAAoAQAAFgAAACgAAAAQAAAAIAAAAAEABAAAAAAAgAAAAAAAAAAAAAAAEAAA"
    "ABAAAAD///8A//8AAP8A/wD/AAAAAP//AAD/AAAAAP8AgICAAMDAwACAgAAAgACAAIAAAAAAgIAA"
    "AIAAAAAAgAAAAAAA//////////////////////////////////d3d3//////9///d//////3//"
    "9///////f//3/3////9///f/9////3d3d//3////9///f/f/////////9//////3///3/////"
    "/93d3//////////////////////////////////8AHwAAf88AAH/XAABgWwAAbx0AAG9eAABvT"
    "gAAb1YAAGBWAAB3lgAAABYAAL3mAADeBgAA7/oAAPf8AAD4AAAA\">";

}  // namespace

String cydStationSelect(const String &name, const String &optionsHtml) {
  String html;
  html += "<input type=\"text\" id=\"stationFilter\" placeholder=\"Search stations...\" "
          "autocomplete=\"off\" oninput=\"filterStations()\">";
  html += "<select id=\"stationSelect\" name=\"" + name + "\">" + optionsHtml + "</select>";
  // Options are moved (not cloned) between allOptions and the <select>, so each keeps its value
  // and selected state when it comes back into view.
  html += "<script>";
  html += "var allOptions=null;";
  html += "function filterStations(){";
  html += "var sel=document.getElementById('stationSelect');";
  html += "if(!allOptions)allOptions=Array.prototype.slice.call(sel.options);";
  html += "var q=document.getElementById('stationFilter').value.toLowerCase();";
  html += "var current=sel.value;";
  html += "while(sel.options.length)sel.remove(0);";
  html += "var matched=allOptions.filter(function(o){return o.text.toLowerCase().indexOf(q)!==-1;});";
  html += "if(matched.length===0){var opt=document.createElement('option');"
          "opt.value='';opt.text='No matching stations';sel.add(opt);}"
          "else{matched.forEach(function(o){sel.add(o);});}";
  html += "for(var i=0;i<sel.options.length;i++){if(sel.options[i].value===current){sel.selectedIndex=i;break;}}";
  html += "}";
  html += "</script>";
  return html;
}

String cydHtmlEscape(const String &in) {
  String out;
  out.reserve(in.length());
  for (size_t i = 0; i < in.length(); i++) {
    char c = in[i];
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      default: out += c;
    }
  }
  return out;
}

namespace {

// Any unrecognized path bounces back to the form -- during the AP-mode portal, this is what
// makes phones/laptops auto-pop the captive portal page on connect; on the LAN-mode config
// server it's just a friendly catch-all.
void handleNotFound() {
  server.sendHeader("Location", "/", true);
  server.send(302, "text/plain", "");
}

// --- AP-mode Wi-Fi-only portal ---------------------------------------------------------------
// Just network + password -- station/server setup happens separately, on the always-on config
// page below, once the device is actually on the network and can fetch a real station list.

// Adds a new network at the front of config's known-network list (most-recently-added first),
// shifting the rest down and dropping the oldest if full. If ssid already matches an existing
// slot, just updates that slot's password in place. A blank incoming password on an
// already-known SSID leaves the saved one alone (the password field is never pre-filled), so
// resubmitting the form just to change networks doesn't silently wipe another slot's password.
void addOrUpdateNetwork(CydConfig &config, const String &ssid, const String &password) {
  for (uint8_t i = 0; i < CydConfig::kMaxNetworks; i++) {
    if (config.ssids[i] == ssid) {
      if (password.length() > 0) config.passwords[i] = password;
      return;
    }
  }
  for (uint8_t i = CydConfig::kMaxNetworks - 1; i > 0; i--) {
    config.ssids[i] = config.ssids[i - 1];
    config.passwords[i] = config.passwords[i - 1];
  }
  config.ssids[0] = ssid;
  config.passwords[0] = password;
}

// Scanned networks, strongest signal first, de-duplicated by SSID.
std::vector<String> scanNetworkNames() {
  int count = WiFi.scanNetworks();
  std::vector<std::pair<int32_t, String>> found;
  for (int i = 0; i < count; i++) {
    String ssid = WiFi.SSID(i);
    if (ssid.length() == 0) continue;
    bool duplicate = false;
    for (auto &entry : found) {
      if (entry.second == ssid) {
        duplicate = true;
        break;
      }
    }
    if (!duplicate) found.push_back({WiFi.RSSI(i), ssid});
  }
  std::sort(found.begin(), found.end(),
            [](const std::pair<int32_t, String> &a, const std::pair<int32_t, String> &b) {
              return a.first > b.first;
            });

  std::vector<String> names;
  names.reserve(found.size());
  for (auto &entry : found) names.push_back(entry.second);
  return names;
}

String buildWifiFormPage() {
  CydConfig existing;
  loadCydConfig(existing, *source);

  std::vector<String> networks = scanNetworkNames();

  String options;
  if (networks.empty()) {
    options = "<option value=\"\">No networks found -- move closer and reset</option>";
  } else {
    for (auto &ssid : networks) {
      String escaped = cydHtmlEscape(ssid);
      options += "<option value=\"" + escaped + "\">" + escaped + "</option>";
    }
  }

  String page;
  page += "<!DOCTYPE html><html><head><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">";
  page += "<title>CYD Wi-Fi Setup</title>";
  page += kFaviconLink;
  page += "<style>body{font-family:sans-serif;max-width:420px;margin:2em auto;padding:0 1em}";
  page += "label{display:block;margin-top:1em;font-weight:bold}";
  page += "input,select{width:100%;padding:.4em;box-sizing:border-box;font-size:1em}";
  page += "button{margin-top:1.5em;padding:.6em 1.2em;font-size:1em}</style></head><body>";
  page += "<h1>CYD Wi-Fi Setup</h1>";
  if (existing.ssids[0].length() > 0) {
    page += "<p>Pick a new Wi-Fi network below. Up to " + String(CydConfig::kMaxNetworks) +
            " networks are remembered (oldest is replaced), so moving back later should "
            "reconnect automatically. Station and server settings aren't touched here -- once "
            "connected, visit the device's own IP to change those.</p>";
  }
  page += "<form method=\"POST\" action=\"/save\">";
  page += "<label>Wi-Fi Network</label><select name=\"ssid\">" + options + "</select>";
  page += "<label>Wi-Fi Password</label><input type=\"password\" name=\"password\" "
          "placeholder=\"Leave blank to keep the saved password for a known network\">";
  page += "<button type=\"submit\">Save &amp; Reboot</button>";
  page += "</form></body></html>";
  return page;
}

void handleWifiRoot() { server.send(200, "text/html", buildWifiFormPage()); }

void handleWifiSave() {
  // Start from the existing config, not a blank one, so station/server settings (set up
  // separately, on the always-on config page) survive.
  CydConfig config;
  loadCydConfig(config, *source);

  String newSsid = server.arg("ssid");
  String newPassword = server.arg("password");

  if (newSsid.length() == 0) {
    server.send(400, "text/html", "<p>Wi-Fi network is required. <a href=\"/\">Back</a></p>");
    return;
  }

  addOrUpdateNetwork(config, newSsid, newPassword);

  saveCydConfig(config, *source);
  server.send(200, "text/html", "<p>Saved. Rebooting...</p>");
  saved = true;
}

// --- Station config page (always-on, reachable at the device's LAN IP) ----------------------
// The source's station fields first (CydSource::stationFormHtml()), then what to show: the
// display mode, the channel of each graph (from CydSource::graphChannelOptions()) and the two
// display checkboxes.

// One <select> per graph row, all built from the same channel list; only which option is
// selected differs.
String buildChannelSelect(const String &name, const std::vector<std::pair<int, String>> &channels,
                          int selected) {
  String options;
  if (channels.empty()) {
    options = "<option value=\"\">No channels found -- pick a station and Refresh first</option>";
  } else {
    for (auto &c : channels) {
      bool isSelected = c.first == selected;
      options += "<option value=\"" + String(c.first) + "\"" + (isSelected ? " selected" : "") +
                 ">" + cydHtmlEscape(c.second) + "</option>";
    }
  }
  return "<select name=\"" + name + "\">" + options + "</select>";
}

String buildStationFormPage() {
  CydConfig existing;
  loadCydConfig(existing, *source);

  // The Refresh button reloads the page with GET, carrying every field and the hidden "reload"
  // field; then the form's values win over the saved ones. A checkbox is sent only when
  // checked, so on a reload a missing one means unchecked, while on the first load (no
  // arguments) the saved value counts.
  bool reload = server.hasArg("reload");
  String displayMode = reload && server.hasArg("displayMode") ? server.arg("displayMode")
                       : existing.displayMode.length() > 0   ? existing.displayMode
                                                             : "text";
  bool inverseDisplay = reload ? server.hasArg("inverseDisplay") : existing.inverseDisplay;
  bool fahrenheit = reload ? server.hasArg("fahrenheit") : existing.fahrenheit;
  int graphChannels[CydData::kGraphs];
  for (uint8_t i = 0; i < CydData::kGraphs; i++) {
    String argName = "graphChannel" + String(i);
    graphChannels[i] = reload && server.hasArg(argName) && server.arg(argName).length() > 0
                           ? server.arg(argName).toInt()
                           : existing.graphChannels[i];
  }

  String stationFields = source->stationFormHtml(server);
  std::vector<std::pair<int, String>> channels = source->graphChannelOptions(server);

  String title = cydHtmlEscape(source->setupTitle());
  String page;
  page += "<!DOCTYPE html><html><head><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">";
  page += "<title>" + title + "</title>";
  page += kFaviconLink;
  page += "<style>body{font-family:sans-serif;max-width:420px;margin:2em auto;padding:0 1em}";
  page += "label{display:block;margin-top:1em;font-weight:bold}";
  page += "input,select{width:100%;padding:.4em;box-sizing:border-box;font-size:1em}";
  page += "label.checkbox{display:flex;align-items:center;gap:.5em;font-weight:normal}";
  page += "label.checkbox input{width:auto}";
  page += "button{margin-top:1.5em;margin-right:.5em;padding:.6em 1.2em;font-size:1em}";
  page += "</style></head><body>";
  page += "<h1>" + title + "</h1>";
  page += "<form>";
  page += "<input type=\"hidden\" name=\"reload\" value=\"1\">";
  page += stationFields;
  page += "<label>Display</label><select name=\"displayMode\">";
  page += String("<option value=\"text\"") + (displayMode == "text" ? " selected" : "") +
          ">Text Only</option>";
  page += String("<option value=\"graphs\"") + (displayMode == "graphs" ? " selected" : "") +
          ">Graphs Only</option>";
  page += String("<option value=\"both\"") + (displayMode == "both" ? " selected" : "") +
          ">Text &amp; Graphs</option>";
  page += "</select>";
  for (uint8_t i = 0; i < CydData::kGraphs; i++) {
    page += "<label>Graph " + String(i + 1) + "</label>" +
            buildChannelSelect("graphChannel" + String(i), channels, graphChannels[i]);
  }
  // The display checkboxes come last: polish, not setup.
  page += "<label class=\"checkbox\"><input type=\"checkbox\" name=\"fahrenheit\"" +
          String(fahrenheit ? " checked" : "") + "> Fahrenheit and inches (temperature and rain)</label>";
  page += "<label class=\"checkbox\"><input type=\"checkbox\" name=\"inverseDisplay\"" +
          String(inverseDisplay ? " checked" : "") + "> Inverse Display (white background)</label>";
  // Refresh (GET, reloads with the fields as chosen) comes first in the DOM so it is what Enter
  // fires: Enter in a text field should fetch the list again, not save.
  page += "<button formmethod=\"get\" formaction=\"/\">Refresh</button>";
  page += "<button formmethod=\"post\" formaction=\"/save\">Save &amp; Reboot</button>";
  page += "</form></body></html>";
  return page;
}

void handleStationRoot() { server.send(200, "text/html", buildStationFormPage()); }

void handleStationSave() {
  // Start from the saved config, so the Wi-Fi networks (set in the AP-mode portal) survive.
  CydConfig config;
  loadCydConfig(config, *source);

  String displayMode = server.arg("displayMode");
  displayMode.trim();
  if (displayMode != "text" && displayMode != "graphs" && displayMode != "both") {
    server.send(400, "text/html",
                "<p>Display must be Text Only, Graphs Only, or Text &amp; Graphs. "
                "<a href=\"/\">Back</a></p>");
    return;
  }
  String error = source->applyStationForm(server);
  if (error.length() > 0) {
    server.send(400, "text/html", "<p>" + cydHtmlEscape(error) + " <a href=\"/\">Back</a></p>");
    return;
  }

  config.displayMode = displayMode;
  config.inverseDisplay = server.hasArg("inverseDisplay");  // absent when unchecked
  config.fahrenheit = server.hasArg("fahrenheit");
  for (uint8_t i = 0; i < CydData::kGraphs; i++) {
    String argName = "graphChannel" + String(i);
    if (server.hasArg(argName) && server.arg(argName).length() > 0) {
      config.graphChannels[i] = server.arg(argName).toInt();
    }
  }

  saveCydConfig(config, *source);
  server.send(200, "text/html", "<p>Saved. Rebooting...</p>");
  saved = true;
}

}  // namespace

void runCydSetupPortal(CydSource &stationSource) {
  source = &stationSource;
  WiFi.mode(WIFI_AP_STA);
  delay(100);  // the MAC isn't reliably readable immediately after WiFi.mode() -- hit as all
               // zeros on a true first-ever boot (no prior STA activity to have warmed up the
               // radio already, unlike the "known networks all failed" path into this portal)

  String apName = "CYD-Station-Setup-" + macSuffix();
  WiFi.softAP(apName.c_str());
  IPAddress apIP = WiFi.softAPIP();

  Serial.printf("[CydPortal] Setup portal: join Wi-Fi \"%s\", then visit http://%s/\n",
                apName.c_str(), apIP.toString().c_str());

  dnsServer.start(kDnsPort, "*", apIP);

  server.on("/", HTTP_GET, handleWifiRoot);
  server.on("/save", HTTP_POST, handleWifiSave);
  server.onNotFound(handleNotFound);
  server.begin();

  saved = false;
  unsigned long savedAt = 0;
  while (true) {
    dnsServer.processNextRequest();
    server.handleClient();
    if (saved && savedAt == 0) savedAt = millis();
    if (savedAt != 0 && millis() - savedAt > 1000) ESP.restart();
  }
}

void startCydConfigServer(CydSource &stationSource) {
  source = &stationSource;
  saved = false;
  server.on("/", HTTP_GET, handleStationRoot);
  server.on("/save", HTTP_POST, handleStationSave);
  server.onNotFound(handleNotFound);
  server.begin();
}

void handleCydConfigServer() {
  server.handleClient();
}

bool configServerSaved() {
  return saved;
}
