// CydWeatherSource.cpp
// MIT License
// https://opensource.org/licenses/MIT
// Copyright (c) 2026, Lars Schumann, larsi.org@gmail.com
//
#include "CydWeatherSource.h"

#include <ArduinoJson.h>
#include <WiFiClientSecure.h>
#include <time.h>

#include <algorithm>
#include <map>
#include <set>

#include "CydHttp.h"
#include "CydPortal.h"
#include "WeatherIcons.h"
#include "color565.h"

namespace {

const char *kHost = "aviationweather.gov";

// larsi.org's weather channels (api/weather/sensors), which Metar.h's parse fills.
const struct {
  int id;
  const char *property;
  const char *unit;
} kChannels[Metar::kChannels] = {
    {0, "Temperature", "C"},  {1, "Dew Point Temperature", "C"}, {2, "Relative Humidity", "%"},
    {3, "Pressure", "hPa"},   {4, "Wind Direction", "deg"},      {5, "Wind Speed", "m/s"},
    {6, "Rain Fall", "mm"},   {7, "Wind Gust", "m/s"},           {8, "Clouds", "10th"},
    {9, "Present Weather", "WMO 4677"},                          {10, "Visibility", "km"},
};

// The 50 states and DC on an 11 x 8 grid, at the positions of larsi.org's
// data/us-cartogram-grid.csv (the grid graphics/earth-and-sky/states-visited/grid.php draws).
const struct {
  const char *state;
  uint8_t row;
  uint8_t col;
} kStateGrid[] = {
    {"AL", 6, 6},  {"AK", 0, 0}, {"AZ", 5, 1}, {"AR", 5, 4}, {"CA", 4, 0}, {"CO", 4, 2},
    {"CT", 3, 9},  {"DE", 4, 9}, {"DC", 5, 8}, {"FL", 7, 8}, {"GA", 6, 7}, {"HI", 7, 0},
    {"ID", 2, 1},  {"IL", 2, 5}, {"IN", 3, 5}, {"IA", 3, 4}, {"KS", 5, 3}, {"KY", 4, 5},
    {"LA", 6, 4},  {"ME", 0, 10}, {"MD", 4, 8}, {"MA", 2, 9}, {"MI", 2, 6}, {"MN", 2, 4},
    {"MS", 6, 5},  {"MO", 4, 4}, {"MT", 2, 2}, {"NE", 4, 3}, {"NV", 3, 1}, {"NH", 1, 10},
    {"NJ", 3, 8},  {"NM", 5, 2}, {"NY", 2, 8}, {"NC", 5, 6}, {"ND", 2, 3}, {"OH", 3, 6},
    {"OK", 6, 3},  {"OR", 3, 0}, {"PA", 3, 7}, {"RI", 3, 10}, {"SC", 5, 7}, {"SD", 3, 3},
    {"TN", 5, 5},  {"TX", 7, 3}, {"UT", 4, 1}, {"VT", 1, 9}, {"VA", 4, 7}, {"WA", 2, 0},
    {"WV", 4, 6},  {"WI", 1, 5}, {"WY", 3, 2},
};

// AWC lists no station under DC (KDCA is under VA), so its cell is shown but disabled.
bool hasStations(const char *state) { return strcmp(state, "DC") != 0; }

// Days since 1970-01-01 of a civil date (Howard Hinnant's algorithm), so a METAR's time becomes
// an epoch without the C library's time zone.
long daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const long era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (long)doe - 719468;
}

// A METAR's ddhhmmZ as an epoch: the year and month are the clock's, or the month before when the
// day is later than today (a report from the 30th read on the 1st). 0 when there is no time.
unsigned long reportEpoch(const std::string &metar, time_t now) {
  int day, hour, minute;
  if (!Metar::reportTime(metar, day, hour, minute)) return 0;
  struct tm utc;
  gmtime_r(&now, &utc);
  int year = utc.tm_year + 1900;
  int month = utc.tm_mon + 1;
  if (day > utc.tm_mday) {
    month--;
    if (month == 0) {
      month = 12;
      year--;
    }
  }
  return (unsigned long)(daysFromCivil(year, month, day) * 86400L + hour * 3600L + minute * 60L);
}

String upper(String s) {
  s.trim();
  s.toUpperCase();
  return s;
}

// The form's value of a field on a Refresh reload, else the saved one.
String formOr(WebServer &server, const char *name, const String &saved) {
  return server.hasArg(name) ? server.arg(name) : saved;
}

struct StationInfo {
  String id;
  String name;
  String state;
};

// AWC's stationinfo for up to a few hundred ids: {id, name, state} in AWC's order. Empty on any
// failure.
std::vector<StationInfo> fetchStationInfo(const std::vector<String> &ids) {
  std::vector<StationInfo> out;
  if (ids.empty()) return out;
  String list;
  for (auto &id : ids) list += (list.length() > 0 ? "," : "") + id;
  WiFiClientSecure client;
  if (cydHttpsGet(client, kHost, "/api/data/stationinfo?ids=" + list + "&format=json") != 200) {
    client.stop();
    return out;
  }
  JsonDocument filter;
  filter[0]["icaoId"] = true;
  filter[0]["site"] = true;
  filter[0]["state"] = true;
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, client, DeserializationOption::Filter(filter));
  client.stop();
  if (err) {
    Serial.print("JSON parse failed: ");
    Serial.println(err.c_str());
    return out;
  }
  for (JsonObject s : doc.as<JsonArray>()) {
    out.push_back({String((const char *)(s["icaoId"] | "")), String((const char *)(s["site"] | "")),
                   String((const char *)(s["state"] | ""))});
  }
  return out;
}

// The stations of a state that reported in the last hour, and whether any of each one's reports
// had a T group.
std::map<String, bool> fetchReportingStations(const String &state) {
  std::map<String, bool> stations;
  WiFiClientSecure client;
  int status = cydHttpsGet(client, kHost, "/api/data/metar?ids=@" + state + "&format=raw&hours=1");
  if (status != 200) {
    client.stop();
    return stations;
  }
  cydForEachLine(client, [&](const String &line) {
    std::string metar(line.c_str());
    String id = Metar::station(metar).c_str();
    if (id.length() == 0) return;
    bool t = Metar::hasTGroup(metar);
    auto it = stations.find(id);
    if (it == stations.end()) stations[id] = t;
    else if (t) it->second = true;
  });
  return stations;
}

}  // namespace

void CydWeatherSource::loadSettings(Preferences &prefs) {
  if (prefs.isKey("wxStation")) {
    station_ = prefs.getString("wxStation", "");
    state_ = prefs.getString("wxState", "");
    name_ = prefs.getString("wxName", "");
  } else if (prefs.getString("section", "") == id()) {
    station_ = upper(prefs.getString("stationPrefix", ""));
  }
}

void CydWeatherSource::saveSettings(Preferences &prefs) const {
  prefs.putString("wxStation", station_);
  prefs.putString("wxState", state_);
  prefs.putString("wxName", name_);
}

bool CydWeatherSource::fetchChannels(CydData &data) {
  data.clearChannels();
  for (auto &c : kChannels) data.addChannel(c.id, c.property, c.unit);
  return true;
}

bool CydWeatherSource::fetchReports() {
  WiFiClientSecure client;
  int status = cydHttpsGet(client, kHost, "/api/data/metar?ids=" + station_ + "&format=raw&hours=73");
  if (status == 204) {  // nothing from the station in 73 h
    client.stop();
    reports_.clear();
    return true;
  }
  if (status != 200) {
    client.stop();
    return false;
  }

  struct Raw {
    unsigned long epoch;
    bool tGroup;
    bool slp;
    bool correction;  // a COR report, which replaces the original of the same time
    Metar::Values values;
  };
  std::vector<Raw> raw;
  time_t now = time(nullptr);
  cydForEachLine(client, [&](const String &line) {
    std::string metar(line.c_str());
    if (Metar::reportType(metar) != "METAR") return;  // rule 1: no SPECIs
    unsigned long epoch = reportEpoch(metar, now);
    if (epoch == 0) return;
    raw.push_back({epoch, Metar::hasTGroup(metar), Metar::hasSeaLevelPressure(metar), Metar::isCorrection(metar),
                   Metar::parse(metar)});
  });

  // Rule 2: in an hour that has a METAR with SLP, only those count.
  std::set<unsigned long> hoursWithSlp;
  for (auto &r : raw) {
    if (r.slp) hoursWithSlp.insert(r.epoch / 3600);
  }
  raw.erase(std::remove_if(raw.begin(), raw.end(),
                           [&](const Raw &r) { return !r.slp && hoursWithSlp.count(r.epoch / 3600); }),
            raw.end());
  // Rule 3: in an hour that has a METAR with a T group, only those count.
  std::set<unsigned long> hoursWithT;
  for (auto &r : raw) {
    if (r.tGroup) hoursWithT.insert(r.epoch / 3600);
  }
  // Oldest first; of two reports with the same time (an original and its COR correction), the
  // correction.
  std::stable_sort(raw.begin(), raw.end(), [](const Raw &a, const Raw &b) {
    return a.epoch != b.epoch ? a.epoch < b.epoch : a.correction > b.correction;
  });
  reports_.clear();
  for (auto &r : raw) {
    if (!r.tGroup && hoursWithT.count(r.epoch / 3600)) continue;
    if (!reports_.empty() && reports_.back().epoch == r.epoch) continue;
    reports_.push_back({r.epoch, r.values});
  }
  return true;
}

bool CydWeatherSource::fetchLatest(CydData &data) {
  if (!fetchReports()) return false;
  haveReports_ = true;
  reportsFetchedMs_ = millis();
  data.clearLatest();
  if (reports_.empty()) return true;
  const Report &newest = reports_.back();
  for (int c = 0; c < Metar::kChannels; c++) {
    if (newest.values.has[c]) data.setLatest(c, newest.values.value[c], newest.epoch);
  }
  // No gust or present weather group means none, not unknown: 0, shown as "None".
  if (!newest.values.has[Metar::WIND_GUST]) data.setLatest(Metar::WIND_GUST, 0, newest.epoch);
  if (!newest.values.has[Metar::PRESENT_WEATHER]) data.setLatest(Metar::PRESENT_WEATHER, 0, newest.epoch);
  return true;
}

String CydWeatherSource::formatValue(int channel, float value) const {
  if ((channel == Metar::WIND_GUST || channel == Metar::PRESENT_WEATHER) && value <= 0) return "None";
  if (channel == Metar::PRESENT_WEATHER) return Metar::weatherName((int)value).c_str();
  if (channel == Metar::CLOUDS) return Metar::skyCoverName(value).c_str();
  if (channel == Metar::WIND_DIRECTION) {
    return String(Metar::compassPoint((int)value).c_str()) + " " + String((int)value) + "\xB0";
  }
  return "";
}

std::vector<int> CydWeatherSource::valueLayout() const {
  using namespace Metar;
  return {PRESENT_WEATHER, TEMPERATURE, DEW_POINT, RELATIVE_HUMIDITY, -1, PRESSURE, -1,
          WIND_SPEED, WIND_GUST, WIND_DIRECTION, -1, RAIN, CLOUDS, VISIBILITY};
}

// The sky cover symbol of a station model on weather maps, in kValueIconSize: a ring, filled
// clockwise from 12 o'clock by a quarter for Few, a half for Scattered, three quarters for Broken
// and all of it for Overcast.
static void drawSkyCover(Adafruit_GFX &gfx, int x, int y, float tenths, uint16_t color) {
  const int n = CydSource::kValueIconSize;
  const float r = n / 2.0f - 0.5f;
  float fill = tenths < 1 ? 0.0f : tenths < 3 ? 0.25f : tenths < 5 ? 0.5f : tenths < 8 ? 0.75f : 1.0f;
  for (int j = 0; j < n; j++) {
    for (int i = 0; i < n; i++) {
      float dx = i - r, dy = j - r;
      float d = sqrtf(dx * dx + dy * dy);
      if (d > r + 0.3f) continue;
      float turn = atan2f(dx, -dy) / (2.0f * (float)M_PI);
      if (turn < 0) turn += 1.0f;
      if (d >= r - 1.2f || turn < fill - 1e-6f) gfx.drawPixel(x + i, y + j, color);
    }
  }
}

// An arrow in kValueIconSize pointing where the wind blows to (the opposite of the reported
// direction it comes from), like the arrows on larsi.org's weather map: a head with two wings and a
// notch at the back, as two triangles.
static void drawWindArrow(Adafruit_GFX &gfx, int x, int y, float from, uint16_t color) {
  const float c = (CydSource::kValueIconSize - 1) / 2.0f;
  const float to = (from + 180.0f) * (float)M_PI / 180.0f;
  auto px = [&](float r, float a) { return (int16_t)lroundf(x + c + r * sinf(a)); };
  auto py = [&](float r, float a) { return (int16_t)lroundf(y + c - r * cosf(a)); };
  const float wing = 140.0f * (float)M_PI / 180.0f;
  int16_t hx = px(7.5f, to), hy = py(7.5f, to);
  int16_t lx = px(7.5f, to + wing), ly = py(7.5f, to + wing);
  int16_t rx = px(7.5f, to - wing), ry = py(7.5f, to - wing);
  int16_t nx = px(3.0f, to + (float)M_PI), ny = py(3.0f, to + (float)M_PI);
  gfx.fillTriangle(hx, hy, lx, ly, nx, ny, color);
  gfx.fillTriangle(hx, hy, nx, ny, rx, ry, color);
}

bool CydWeatherSource::drawValueIcon(Adafruit_GFX &gfx, int x, int y, int channel, float value,
                                     uint16_t valueColor, bool inverse) const {
  if (channel == Metar::CLOUDS) {
    drawSkyCover(gfx, x, y, value, valueColor);
    return true;
  }
  if (channel == Metar::WIND_DIRECTION) {
    drawWindArrow(gfx, x, y, value, valueColor);
    return true;
  }
  if (channel != Metar::PRESENT_WEATHER) return false;

  // Per group an icon and a color for each background, from color565.h's palette: blues for rain,
  // cyan for freezing, white (dark gray on white) for snow, yellow for thunder, gray for fog, tan
  // for dust, red for a funnel cloud.
  const uint8_t *icon = nullptr;
  uint16_t dark = 0, light = 0;
  switch (Metar::weatherGroup((int)value)) {
    case Metar::WeatherGroup::RAIN:     icon = kIconCloudRain;         dark = COLOR565_69F; light = COLOR565_036; break;
    case Metar::WeatherGroup::DRIZZLE:  icon = kIconCloudRain;         dark = COLOR565_9CF; light = COLOR565_369; break;
    case Metar::WeatherGroup::SHOWERS:  icon = kIconCloudShowersHeavy; dark = COLOR565_69F; light = COLOR565_036; break;
    case Metar::WeatherGroup::FREEZING: icon = kIconCloudRain;         dark = COLOR565_6FF; light = COLOR565_066; break;
    case Metar::WeatherGroup::SNOW:     icon = kIconSnowflake;         dark = COLOR565_FFF; light = COLOR565_333; break;
    case Metar::WeatherGroup::MIXED:    icon = kIconSnowflake;         dark = COLOR565_9CF; light = COLOR565_369; break;
    case Metar::WeatherGroup::HAIL:     icon = kIconCloudMeatball;     dark = COLOR565_CCF; light = COLOR565_336; break;
    case Metar::WeatherGroup::THUNDER:  icon = kIconCloudBolt;         dark = COLOR565_FC3; light = COLOR565_960; break;
    case Metar::WeatherGroup::FOG:      icon = kIconSmog;              dark = COLOR565_999; light = COLOR565_666; break;
    case Metar::WeatherGroup::DUST:     icon = kIconWind;              dark = COLOR565_C96; light = COLOR565_630; break;
    case Metar::WeatherGroup::SQUALL:   icon = kIconWind;              dark = COLOR565_CCC; light = COLOR565_333; break;
    case Metar::WeatherGroup::TORNADO:  icon = kIconTornado;           dark = COLOR565_F66; light = COLOR565_900; break;
    case Metar::WeatherGroup::NONE:     return false;
  }
  gfx.drawBitmap(x, y, icon, kWeatherIconSize, kWeatherIconSize, inverse ? light : dark);
  return true;
}

bool CydWeatherSource::fetchHistory(CydData &data, unsigned long since,
                                    const int graphChannels[CydData::kGraphs]) {
  // fetchLatest() runs just before, so its reports are reused rather than fetched twice.
  bool ok = true;
  if (!haveReports_ || millis() - reportsFetchedMs_ > 60000UL) {
    ok = fetchReports();
    if (ok) {
      haveReports_ = true;
      reportsFetchedMs_ = millis();
    }
  }
  data.startHistory(since, graphWindowSeconds(), graphChannels);
  if (ok) {
    for (auto &r : reports_) {
      for (int c = 0; c < Metar::kChannels; c++) {
        if (r.values.has[c]) data.addSample(c, r.values.value[c], r.epoch);
      }
    }
  }
  data.finishHistory();
  return ok;
}

String CydWeatherSource::stationFormHtml(WebServer &server) {
  // A state button sends wxState; every other reload carries the current state in wxStateCur.
  String state = upper(server.hasArg("wxState") ? server.arg("wxState") : formOr(server, "wxStateCur", state_));
  String selected = upper(formOr(server, "wxStation", station_));
  if (state.length() == 0 && selected.length() > 0) {
    // A station taken over from the one-sketch firmware has no state yet: look it up.
    std::vector<StationInfo> info = fetchStationInfo({selected});
    if (!info.empty()) state = info[0].state;
  }

  String html;
  html += "<style>.states{display:grid;grid-template-columns:repeat(11,1fr);gap:3px;margin-top:.5em}"
          ".states button{margin:0;padding:.45em 0;font-size:.8em}"
          ".states button.on{font-weight:bold;background:#369;color:#fff;border-color:#369}</style>";
  html += "<label>State</label>";
  html += "<input type=\"hidden\" name=\"wxStateCur\" value=\"" + cydHtmlEscape(state) + "\">";
  html += "<div class=\"states\">";
  for (auto &s : kStateGrid) {
    bool on = state == s.state;
    html += "<button name=\"wxState\" value=\"" + String(s.state) + "\" formmethod=\"get\" formaction=\"/\"" +
            " style=\"grid-row:" + String(s.row + 1) + ";grid-column:" + String(s.col + 1) + "\"" +
            (on ? " class=\"on\"" : "") +
            (hasStations(s.state) ? "" : " disabled title=\"AWC lists DC's airports under VA and MD\"") +
            ">" + s.state + "</button>";
  }
  html += "</div>";

  String options;
  if (state.length() == 0) {
    options = "<option value=\"\">Pick a state first</option>";
  } else {
    std::map<String, bool> reporting = fetchReportingStations(state);
    std::vector<String> ids;
    for (auto &r : reporting) ids.push_back(r.first);
    std::vector<StationInfo> info = fetchStationInfo(ids);
    std::map<String, String> names;
    for (auto &i : info) names[i.id] = i.name;

    struct Option {
      String label;
      String id;
    };
    std::vector<Option> list;
    for (auto &r : reporting) {
      String name = names.count(r.first) ? names[r.first] : r.first;
      String label = name + " (" + r.first + ")" + (r.second ? "" : " - whole degrees");
      list.push_back({label, r.first});
    }
    std::sort(list.begin(), list.end(), [](const Option &a, const Option &b) { return a.label < b.label; });
    // The saved station stays selectable when it did not report in the last hour.
    if (selected.length() > 0 && !reporting.count(selected)) {
      list.insert(list.begin(), {selected + " (no METAR in the last hour)", selected});
    }
    if (list.empty()) options = "<option value=\"\">No station in " + state + " reported in the last hour</option>";
    for (auto &o : list) {
      options += "<option value=\"" + cydHtmlEscape(o.id) + "\"" + (o.id == selected ? " selected" : "") +
                 ">" + cydHtmlEscape(o.label) + "</option>";
    }
  }
  html += "<label>Station</label>" + cydStationSelect("wxStation", options);
  return html;
}

std::vector<std::pair<int, String>> CydWeatherSource::graphChannelOptions(WebServer &) {
  std::vector<std::pair<int, String>> options;
  for (auto &c : kChannels) {
    if (c.id != Metar::PRESENT_WEATHER) options.push_back({c.id, String(c.property) + " (" + c.unit + ")"});
  }
  return options;
}

String CydWeatherSource::applyStationForm(WebServer &server) {
  String station = upper(server.arg("wxStation"));
  if (station.length() == 0) return "Station is required -- pick a state, then a station.";
  std::vector<StationInfo> info = fetchStationInfo({station});
  if (info.empty()) return "AWC does not know the station " + station + ".";
  station_ = station;
  name_ = info[0].name;
  state_ = info[0].state;
  return "";
}
