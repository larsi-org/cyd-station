// CydSensorsSource.cpp
// MIT License
// https://opensource.org/licenses/MIT
// Copyright (c) 2026, Lars Schumann, larsi.org@gmail.com
//
#include "CydSensorsSource.h"

#include <ArduinoJson.h>
#include <WiFiClientSecure.h>

#include <algorithm>

#include "CydHttp.h"
#include "CydPortal.h"

namespace {

String withSlash(String url) {
  url.trim();
  if (!url.endsWith("/")) url += "/";
  return url;
}

// GET <url><endpoint>; client is left at the body. False unless the server answers 200.
bool get(WiFiClientSecure &client, const String &url, const String &endpoint) {
  String host, path;
  if (!cydSplitUrl(url, host, path)) return false;
  return cydHttpsGet(client, host, path + endpoint) == 200;
}

// {channel, property, unit} from <url>sensors?prefix=X. Empty on any failure.
struct ChannelInfo {
  int id;
  String property;
  String unit;
};

std::vector<ChannelInfo> fetchChannelInfo(const String &url, const String &prefix) {
  std::vector<ChannelInfo> channels;
  if (prefix.length() == 0) return channels;
  WiFiClientSecure client;
  if (!get(client, url, "sensors?prefix=" + prefix)) {
    client.stop();
    return channels;
  }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, client);
  client.stop();
  if (err) {
    Serial.print("JSON parse failed: ");
    Serial.println(err.c_str());
    return channels;
  }
  for (JsonObject s : doc["sensors"].as<JsonArray>()) {
    int ch = s["value"] | -1;
    if (ch < 0) continue;
    channels.push_back({ch, String((const char *)(s["property"] | "")),
                        String((const char *)(s["unit"] | ""))});
  }
  return channels;
}

// The first two columns of a locations row, label and prefix. Labels (city names) can hold
// commas, which the server quotes; the rest of the row is not needed.
bool splitLocationLine(const String &line, String &label, String &prefix) {
  int i = 0;
  int len = line.length();
  if (i < len && line[i] == '"') {
    i++;
    while (i < len) {
      if (line[i] == '"') {
        if (i + 1 < len && line[i + 1] == '"') {
          label += '"';
          i += 2;
        } else {
          i++;
          break;
        }
      } else {
        label += line[i++];
      }
    }
  } else {
    while (i < len && line[i] != ',') label += line[i++];
  }
  if (i >= len || line[i] != ',') return false;
  i++;
  while (i < len && line[i] != ',') prefix += line[i++];
  return prefix.length() > 0;
}

// {label, prefix} per location, sorted by label (the server orders by prefix). Empty on any
// failure: the form then says no stations were found.
std::vector<std::pair<String, String>> fetchStationList(const String &url) {
  std::vector<std::pair<String, String>> stations;
  WiFiClientSecure client;
  if (!get(client, url, "locations")) {
    client.stop();
    return stations;
  }
  bool header = true;
  cydForEachLine(client, [&](const String &line) {
    if (header) {
      header = false;
      return;
    }
    String label, prefix;
    if (splitLocationLine(line, label, prefix)) stations.push_back({label, prefix});
  });
  std::sort(stations.begin(), stations.end(),
            [](const std::pair<String, String> &a, const std::pair<String, String> &b) {
              return a.first < b.first;
            });
  return stations;
}

// The form's value of a field on a Refresh reload, else the saved one.
String formOr(WebServer &server, const char *name, const String &saved) {
  return server.hasArg(name) ? server.arg(name) : saved;
}

}  // namespace

void CydSensorsSource::loadSettings(Preferences &prefs) {
  if (prefs.isKey("sensorsUrl")) {
    url_ = prefs.getString("sensorsUrl", kDefaultUrl);
    prefix_ = prefs.getString("sensorsPrefix", "");
  } else if (prefs.getString("section", "") == id()) {
    String root = prefs.getString("serverRoot", "");
    url_ = root.length() > 0 ? withSlash(root) + "sensors/" : String(kDefaultUrl);
    prefix_ = prefs.getString("stationPrefix", "");
  }
  if (url_.length() == 0) url_ = kDefaultUrl;
}

void CydSensorsSource::saveSettings(Preferences &prefs) const {
  prefs.putString("sensorsUrl", url_);
  prefs.putString("sensorsPrefix", prefix_);
}

bool CydSensorsSource::hasStation() const {
  String host, path;
  return prefix_.length() > 0 && cydSplitUrl(url_, host, path);
}

bool CydSensorsSource::fetchChannels(CydData &data) {
  std::vector<ChannelInfo> channels = fetchChannelInfo(url_, prefix_);
  if (channels.empty()) return false;
  data.clearChannels();
  for (auto &c : channels) {
    if (!data.addChannel(c.id, c.property, c.unit)) break;
  }
  return true;
}

bool CydSensorsSource::fetchLatest(CydData &data) {
  WiFiClientSecure client;
  if (!get(client, url_, "current?prefix=" + prefix_)) {
    client.stop();
    return false;
  }
  data.clearLatest();
  cydForEachLine(client, [&](const String &line) {
    // channel,value,epoch: plain numbers, no quoting.
    int c1 = line.indexOf(',');
    int c2 = line.indexOf(',', c1 + 1);
    if (c1 < 0 || c2 < 0) return;
    data.setLatest(line.substring(0, c1).toInt(), line.substring(c1 + 1, c2).toFloat(),
                   strtoul(line.substring(c2 + 1).c_str(), nullptr, 10));
  });
  return true;
}

bool CydSensorsSource::fetchHistory(CydData &data, unsigned long since,
                                    const int graphChannels[CydData::kGraphs]) {
  data.startHistory(since, graphWindowSeconds(), graphChannels);
  // since only, no until: the window runs up to the server's now. One answer holds up to 50,000
  // timestamps, far more than 6 h.
  String endpoint = "data?prefix=" + prefix_ + "&sensors=" + String(graphChannels[0]) + "," +
                    String(graphChannels[1]) + "," + String(graphChannels[2]) +
                    "&since=" + String(since);
  WiFiClientSecure client;
  bool ok = get(client, url_, endpoint);
  if (ok) {
    bool header = true;  // "t,s,v"
    cydForEachLine(client, [&](const String &line) {
      if (header) {
        header = false;
        return;
      }
      int c1 = line.indexOf(',');
      int c2 = line.indexOf(',', c1 + 1);
      if (c1 < 0 || c2 < 0) return;
      data.addSample(line.substring(c1 + 1, c2).toInt(), line.substring(c2 + 1).toFloat(),
                     strtoul(line.substring(0, c1).c_str(), nullptr, 10));
    });
  } else {
    client.stop();
  }
  data.finishHistory();
  return ok;
}

String CydSensorsSource::stationFormHtml(WebServer &server) {
  String url = withSlash(formOr(server, "sensorsUrl", url_));
  String selected = formOr(server, "sensorsPrefix", prefix_);
  std::vector<std::pair<String, String>> stations = fetchStationList(url);

  String options;
  if (stations.empty()) {
    options = "<option value=\"\">No stations found -- check Server Root, then Refresh</option>";
  } else {
    for (auto &s : stations) {
      String prefix = cydHtmlEscape(s.second);
      options += "<option value=\"" + prefix + "\"" + (s.second == selected ? " selected" : "") +
                 ">" + cydHtmlEscape(s.first) + " (" + prefix + ")</option>";
    }
  }

  String html;
  html += "<label>Server Root</label><input type=\"url\" name=\"sensorsUrl\" maxlength=\"96\" "
          "required value=\"" + cydHtmlEscape(url) + "\">";
  html += "<label>Station</label>";
  html += "<input type=\"text\" id=\"stationFilter\" placeholder=\"Search stations...\" "
          "autocomplete=\"off\" oninput=\"filterStations()\">";
  html += "<select id=\"stationSelect\" name=\"sensorsPrefix\">" + options + "</select>";
  // A filter over the fetched list, no extra request. Options are moved (not cloned) between
  // allOptions and the <select>, so each keeps its value and selected state.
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

std::vector<std::pair<int, String>> CydSensorsSource::graphChannelOptions(WebServer &server) {
  String url = withSlash(formOr(server, "sensorsUrl", url_));
  String prefix = formOr(server, "sensorsPrefix", prefix_);
  std::vector<std::pair<int, String>> options;
  for (auto &c : fetchChannelInfo(url, prefix)) {
    String label = c.property.length() > 0 ? c.property : ("Channel " + String(c.id));
    if (c.unit.length() > 0) label += " (" + c.unit + ")";
    options.push_back({c.id, label});
  }
  return options;
}

String CydSensorsSource::applyStationForm(WebServer &server) {
  String url = withSlash(server.arg("sensorsUrl"));
  String prefix = server.arg("sensorsPrefix");
  prefix.trim();
  String host, path;
  if (url.length() <= 1 || !cydSplitUrl(url, host, path)) return "Server Root must include a hostname.";
  if (prefix.length() == 0) return "Station is required -- Refresh the list first.";
  url_ = url;
  prefix_ = prefix;
  return "";
}
