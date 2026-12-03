// Metar.cpp
// MIT License
// https://opensource.org/licenses/MIT
// Copyright (c) 2026, Lars Schumann, larsi.org@gmail.com
//
#include "Metar.h"

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace Metar {

namespace {

std::vector<std::string> tokens(const std::string &s) {
  std::vector<std::string> out;
  size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && isspace((unsigned char)s[i])) i++;
    size_t start = i;
    while (i < s.size() && !isspace((unsigned char)s[i])) i++;
    if (i > start) out.push_back(s.substr(start, i - start));
  }
  return out;
}

bool isDigits(const std::string &s, size_t from, size_t count) {
  if (from + count > s.size()) return false;
  for (size_t i = from; i < from + count; i++) {
    if (!isdigit((unsigned char)s[i])) return false;
  }
  return true;
}

int number(const std::string &s, size_t from, size_t count) {
  return std::atoi(s.substr(from, count).c_str());
}

size_t rmkIndex(const std::vector<std::string> &t) {
  for (size_t i = 0; i < t.size(); i++) {
    if (t[i] == "RMK") return i;
  }
  return t.size();
}

// ^(\d{3}|VRB)(\d{2,3})(?:G(\d{2,3}))?(KT|MPS)$: direction (-1 for VRB), speed, gust (-1 for
// none) and whether in knots.
bool wind(const std::string &t, int &direction, int &speed, int &gust, bool &knots) {
  size_t unitAt;
  if (t.size() > 2 && t.compare(t.size() - 2, 2, "KT") == 0) {
    knots = true;
    unitAt = t.size() - 2;
  } else if (t.size() > 3 && t.compare(t.size() - 3, 3, "MPS") == 0) {
    knots = false;
    unitAt = t.size() - 3;
  } else {
    return false;
  }
  if (t.compare(0, 3, "VRB") == 0) {
    direction = -1;
  } else if (isDigits(t, 0, 3)) {
    direction = number(t, 0, 3);
  } else {
    return false;
  }
  std::string rest = t.substr(3, unitAt - 3);  // ss, sss, ssGgg, ...
  size_t g = rest.find('G');
  std::string sp = g == std::string::npos ? rest : rest.substr(0, g);
  if ((sp.size() != 2 && sp.size() != 3) || !isDigits(sp, 0, sp.size())) return false;
  gust = -1;
  if (g != std::string::npos) {
    std::string gs = rest.substr(g + 1);
    if ((gs.size() != 2 && gs.size() != 3) || !isDigits(gs, 0, gs.size())) return false;
    gust = number(gs, 0, gs.size());
  }
  speed = number(sp, 0, sp.size());
  return true;
}

// m/s in tenths from a METAR speed, rounded to hundredths first, then tenths, half up.
long tenthsMps(int speed, bool knots) {
  long hundredths = knots ? std::lround(speed * 1852.0 / 3600.0 * 100) : speed * 100L;
  return (hundredths + 5) / 10;
}

// ^([MP])?(?:(\d{1,2})/(\d{1,2})|(\d{1,2}))SM$: miles; *fraction tells whether it was n/d.
bool visibilityMiles(const std::string &t, double &miles, bool &fraction) {
  if (t.size() < 3 || t.compare(t.size() - 2, 2, "SM") != 0) return false;
  std::string n = t.substr(0, t.size() - 2);
  if (!n.empty() && (n[0] == 'M' || n[0] == 'P')) n = n.substr(1);
  size_t slash = n.find('/');
  if (slash == std::string::npos) {
    if ((n.size() != 1 && n.size() != 2) || !isDigits(n, 0, n.size())) return false;
    miles = number(n, 0, n.size());
    fraction = false;
    return true;
  }
  std::string a = n.substr(0, slash), b = n.substr(slash + 1);
  if (a.empty() || a.size() > 2 || !isDigits(a, 0, a.size())) return false;
  if (b.empty() || b.size() > 2 || !isDigits(b, 0, b.size()) || number(b, 0, b.size()) == 0) return false;
  miles = (double)number(a, 0, a.size()) / number(b, 0, b.size());
  fraction = true;
  return true;
}

bool isOneOf(const std::string &code, const char *const *list, size_t count) {
  for (size_t i = 0; i < count; i++) {
    if (code == list[i]) return true;
  }
  return false;
}

// One present weather group (-RA, +TSRA, FZFG, VCSH, ...) as a WMO code table 4677 number, -1 for
// a token that is not a weather group or has no code. Metar.kt's weatherCode, which has the
// reasons: precipitation takes the continuous codes, as NOAA does; where NOAA's GHCNh columns
// give a code for a group, it is the code NOAA gives most.
int weatherCode(const std::string &t) {
  static const char *const kDescriptors[] = {"MI", "PR", "BC", "DR", "BL", "SH", "TS", "FZ"};
  static const char *const kTypes[] = {"DZ", "RA", "SN", "SG", "IC", "PL", "GR", "GS", "UP"};
  static const char *const kOther[] = {"BR", "FG", "FU", "VA", "DU", "SA", "HZ",
                                       "PY", "PO", "SQ", "FC", "SS", "DS"};
  size_t i = 0;
  std::string intensity;
  if (!t.empty() && (t[0] == '-' || t[0] == '+')) {
    intensity = t.substr(0, 1);
    i = 1;
  } else if (t.compare(0, 2, "VC") == 0) {
    intensity = "VC";
    i = 2;
  }
  std::string descriptor;
  if (i + 2 <= t.size() && isOneOf(t.substr(i, 2), kDescriptors, 8)) {
    descriptor = t.substr(i, 2);
    i += 2;
  }
  std::string rest = t.substr(i);
  std::vector<std::string> types;
  std::string other;
  if (rest.size() == 2 && isOneOf(rest, kOther, 13)) {
    other = rest;
  } else {
    if (rest.size() % 2 != 0) return -1;
    for (size_t k = 0; k < rest.size(); k += 2) {
      std::string type = rest.substr(k, 2);
      if (!isOneOf(type, kTypes, 9)) return -1;
      types.push_back(type);
    }
  }
  bool light = intensity == "-", heavy = intensity == "+", vicinity = intensity == "VC";
  auto byIntensity = [&](int l, int m, int h) { return light ? l : heavy ? h : m; };
  auto has = [&](const char *type) {
    for (auto &x : types) {
      if (x == type) return true;
    }
    return false;
  };

  if (!other.empty()) {
    if (other == "BR") return 10;
    if (other == "FG") return vicinity ? 40 : descriptor == "MI" ? 12 : descriptor == "FZ" ? 49 : 45;
    if (other == "FU" || other == "VA") return 4;
    if (other == "HZ") return 5;
    if (other == "DU" || other == "SA") return descriptor == "BL" ? 30 : descriptor == "DR" ? 7 : 6;
    if (other == "PY") return 7;
    if (other == "PO") return 8;
    if (other == "SQ") return 18;
    if (other == "FC") return 19;
    return descriptor == "TS" ? 98 : vicinity ? 9 : heavy ? 34 : 31;  // SS, DS
  }
  if (descriptor == "TS") {
    if (vicinity || types.empty()) return 17;
    bool hail = has("GR") || has("GS");
    return hail ? (heavy ? 99 : 96) : (heavy ? 97 : 95);
  }
  if (descriptor == "BL" && has("SN")) return heavy ? 39 : 38;
  if (descriptor == "DR" && has("SN")) return heavy ? 37 : 36;
  if (vicinity && (descriptor == "SH" || !types.empty())) return 16;
  if (types.empty()) return -1;  // a descriptor alone ("SH", "-DR"), or nothing

  bool shower = descriptor == "SH", freezing = descriptor == "FZ";
  int code = -1;
  auto add = [&](int c) {
    if (c > code) code = c;
  };
  bool liquid = has("RA") || has("DZ");
  if (liquid && has("SN") && !freezing) {
    add(shower ? byIntensity(83, 84, 84) : byIntensity(68, 69, 69));
  } else if (has("RA") && has("DZ") && !freezing && !shower) {
    add(byIntensity(58, 59, 59));
  } else {
    for (auto &x : types) {
      if (x == "DZ") add(freezing ? byIntensity(56, 57, 57) : byIntensity(51, 53, 55));
      if (x == "RA") add(freezing ? byIntensity(66, 67, 67) : shower ? byIntensity(80, 81, 81) : byIntensity(61, 63, 65));
      if (x == "SN") add(shower ? byIntensity(85, 86, 86) : byIntensity(71, 73, 75));
    }
  }
  for (auto &x : types) {
    if (x == "IC") add(76);
    if (x == "SG") add(77);
    if (x == "PL") add(79);
    if (x == "GS") add(byIntensity(87, 88, 88));
    if (x == "GR") add(byIntensity(89, 90, 90));
  }
  return code;
}

// Table 4677's order for picking one code: the highest, but 17 (thunderstorm without
// precipitation) ranks above 20-49.
double weatherRank(int code) { return code == 17 ? 49.5 : code; }

bool rainGauge(const std::string &t) {
  return t == "AO2" || t == "AO2A" || t == "A02" || t == "A02A";
}

// ^P(\d{4})$ in hundredths of an inch.
bool rainGroup(const std::string &t, int &hundredthsInch) {
  if (t.size() != 5 || t[0] != 'P' || !isDigits(t, 1, 4)) return false;
  hundredthsInch = number(t, 1, 4);
  return true;
}

bool isTimeGroup(const std::string &s) { return s.size() == 7 && s[6] == 'Z' && isDigits(s, 0, 6); }

// M?\d{2} as whole degrees, M = minus.
bool wholeDegrees(const std::string &s, int &value) {
  bool minus = !s.empty() && s[0] == 'M';
  size_t at = minus ? 1 : 0;
  if (s.size() != at + 2 || !isDigits(s, at, 2)) return false;
  value = number(s, at, 2) * (minus ? -1 : 1);
  return true;
}

// ^(M?\d{2})/(M?\d{2})?$
bool bodyTemperatures(const std::string &t, int &temperature, bool &hasDew, int &dew) {
  size_t slash = t.find('/');
  if (slash == std::string::npos || t.find('/', slash + 1) != std::string::npos) return false;
  if (!wholeDegrees(t.substr(0, slash), temperature)) return false;
  std::string d = t.substr(slash + 1);
  hasDew = !d.empty();
  return !hasDew || wholeDegrees(d, dew);
}

// ^(FEW|SCT|BKN|OVC|VV)(\d{3}|///), a prefix (BKN031CB counts): the cover, else -1.
int cloudLayer(const std::string &t) {
  static const struct {
    const char *code;
    int cover;
  } kCover[] = {{"FEW", 2}, {"SCT", 4}, {"BKN", 6}, {"OVC", 10}, {"VV", 10}};
  for (auto &c : kCover) {
    size_t n = std::string(c.code).size();
    if (t.compare(0, n, c.code) != 0) continue;
    if (isDigits(t, n, 3) || t.compare(n, 3, "///") == 0) return c.cover;
  }
  return -1;
}

bool clearSky(const std::string &t) {
  return t == "CLR" || t == "SKC" || t == "NCD" || t == "NSC" || t == "CAVOK";
}

// ^T([01])(\d{3})(?:([01])(\d{3}))?$ in tenths.
bool tGroup(const std::string &t, int &temperature, bool &hasDew, int &dew) {
  if ((t.size() != 5 && t.size() != 9) || t[0] != 'T') return false;
  if ((t[1] != '0' && t[1] != '1') || !isDigits(t, 2, 3)) return false;
  hasDew = t.size() == 9;
  if (hasDew && ((t[5] != '0' && t[5] != '1') || !isDigits(t, 6, 3))) return false;
  temperature = number(t, 2, 3) * (t[1] == '1' ? -1 : 1);
  if (hasDew) dew = number(t, 6, 3) * (t[5] == '1' ? -1 : 1);
  return true;
}

// ^SLP(\d{3})$ in tenths of hPa.
bool seaLevelPressure(const std::string &t, int &tenthsHpa) {
  if (t.size() != 6 || t.compare(0, 3, "SLP") != 0 || !isDigits(t, 3, 3)) return false;
  int n = number(t, 3, 3);
  tenthsHpa = n < 500 ? 10000 + n : 9000 + n;
  return true;
}

int relativeHumidity(double temperature, double dewPoint) {
  double rh = 100 * std::exp(17.67 * dewPoint / (243.5 + dewPoint) - 17.67 * temperature / (243.5 + temperature));
  int r = (int)std::floor(rh + 0.5);
  return r < 100 ? r : 100;
}

}  // namespace

Values parse(const std::string &metar) {
  std::vector<std::string> t = tokens(metar);
  size_t rmk = rmkIndex(t);
  size_t time = t.size();  // the first ddhhmmZ; weather and meters come after it
  for (size_t i = 0; i < t.size(); i++) {
    if (isTimeGroup(t[i])) {
      time = i;
      break;
    }
  }
  size_t body = rmk;  // a trend ends the body
  for (size_t i = 0; i < rmk; i++) {
    if (t[i] == "NOSIG" || t[i] == "BECMG" || t[i] == "TEMPO") {
      body = i;
      break;
    }
  }
  Values v;

  bool hasTemperature = false, hasDew = false;
  int temperature = 0, dew = 0;  // tenths
  int cover = -1;
  int weather = -1;
  for (size_t i = 0; i < body; i++) {
    int direction, speed, gust;
    bool knots;
    if (wind(t[i], direction, speed, gust, knots)) {
      v.has[WIND_SPEED] = true;
      v.value[WIND_SPEED] = tenthsMps(speed, knots) / 10.0f;
      if (direction > 0) {
        v.has[WIND_DIRECTION] = true;
        v.value[WIND_DIRECTION] = direction;
      }
      long gustKnots = knots ? gust : std::lround(gust * 3600.0 / 1852.0);
      if (gust > speed && gustKnots <= 150) {
        v.has[WIND_GUST] = true;
        v.value[WIND_GUST] = tenthsMps(gust, knots) / 10.0f;
      }
    }
    if (!v.has[VISIBILITY]) {
      double miles;
      bool fraction;
      if (visibilityMiles(t[i], miles, fraction)) {
        if (fraction && i > 0 && t[i - 1].size() == 1 && isdigit((unsigned char)t[i - 1][0])) {
          miles += t[i - 1][0] - '0';
        }
        v.has[VISIBILITY] = true;
        v.value[VISIBILITY] = std::lround(miles * 1.609344 * 100) / 100.0f;
      } else if (i > time && t[i].size() == 4 && isDigits(t[i], 0, 4)) {
        v.has[VISIBILITY] = true;
        v.value[VISIBILITY] = t[i] == "9999" ? 10.0f : number(t[i], 0, 4) / 1000.0f;
      }
    }
    int bt, bd;
    bool bodyDew;
    if (bodyTemperatures(t[i], bt, bodyDew, bd)) {
      hasTemperature = true;
      temperature = bt * 10;
      hasDew = bodyDew;
      dew = bd * 10;
    }
    int layer = cloudLayer(t[i]);
    if (layer > cover) cover = layer;
    if (clearSky(t[i]) && cover < 0) cover = 0;
    if (i > time) {
      int code = weatherCode(t[i]);
      if (code >= 0 && (weather < 0 || weatherRank(code) > weatherRank(weather))) weather = code;
    }
  }
  bool gauge = false, gaugeOut = false;
  long rain = -1;  // thousandths of a mm
  for (size_t i = rmk; i < t.size(); i++) {
    int rt, rd;
    bool remarkDew;
    if (tGroup(t[i], rt, remarkDew, rd)) {
      hasTemperature = true;
      temperature = rt;
      if (remarkDew) {
        hasDew = true;
        dew = rd;
      }
    }
    int slp;
    if (seaLevelPressure(t[i], slp)) {
      v.has[PRESSURE] = true;
      v.value[PRESSURE] = slp / 10.0f;
    }
    if (rainGauge(t[i])) gauge = true;
    if (t[i] == "PNO") gaugeOut = true;
    int p;
    if (rainGroup(t[i], p)) rain = p * 254L;  // 0.01 in = 0.254 mm exactly
  }

  if (hasTemperature) {
    v.has[TEMPERATURE] = true;
    v.value[TEMPERATURE] = temperature / 10.0f;
  }
  if (hasDew) {
    v.has[DEW_POINT] = true;
    v.value[DEW_POINT] = dew / 10.0f;
  }
  if (hasTemperature && hasDew) {
    v.has[RELATIVE_HUMIDITY] = true;
    v.value[RELATIVE_HUMIDITY] = relativeHumidity(temperature / 10.0, dew / 10.0);
  }
  if (rain >= 0) {
    v.has[RAIN] = true;
    v.value[RAIN] = rain / 1000.0f;
  } else if (gauge && !gaugeOut) {
    v.has[RAIN] = true;
    v.value[RAIN] = 0;
  }
  if (cover >= 0) {
    v.has[CLOUDS] = true;
    v.value[CLOUDS] = cover;
  }
  if (weather >= 0) {
    v.has[PRESENT_WEATHER] = true;
    v.value[PRESENT_WEATHER] = weather;
  }
  return v;
}

std::string weatherName(int code) {
  switch (code) {
    case 4: return "Smoke or ash";
    case 5: return "Haze";
    case 6: return "Dust";
    case 7: return "Drifting dust";
    case 8: return "Dust whirls";
    case 9: return "Duststorm nearby";
    case 10: return "Mist";
    case 12: return "Shallow fog";
    case 16: return "Showers nearby";
    case 17: return "Thunder";
    case 18: return "Squalls";
    case 19: return "Funnel cloud";
    case 30: return "Blowing dust";
    case 31: return "Duststorm";
    case 34: return "Heavy duststorm";
    case 36: return "Drifting snow";
    case 37: return "Heavy drift snow";
    case 38: return "Blowing snow";
    case 39: return "Heavy blow snow";
    case 40: return "Fog nearby";
    case 45: return "Fog";
    case 49: return "Freezing fog";
    case 51: return "Light drizzle";
    case 53: return "Drizzle";
    case 55: return "Heavy drizzle";
    case 56: return "Lt frz drizzle";
    case 57: return "Freezing drizzle";
    case 58: return "Lt drizzle, rain";
    case 59: return "Drizzle and rain";
    case 61: return "Light rain";
    case 63: return "Rain";
    case 65: return "Heavy rain";
    case 66: return "Lt freezing rain";
    case 67: return "Freezing rain";
    case 68: return "Lt rain and snow";
    case 69: return "Rain and snow";
    case 71: return "Light snow";
    case 73: return "Snow";
    case 75: return "Heavy snow";
    case 76: return "Ice crystals";
    case 77: return "Snow grains";
    case 79: return "Ice pellets";
    case 80: return "Lt rain showers";
    case 81: return "Rain showers";
    case 83: return "Lt rain/snow shwr";
    case 84: return "Rain/snow showers";
    case 85: return "Lt snow showers";
    case 86: return "Snow showers";
    case 87: return "Lt small hail";
    case 88: return "Small hail";
    case 89: return "Light hail";
    case 90: return "Hail";
    case 95: return "Thunderstorm";
    case 96: return "T-storm, hail";
    case 97: return "Heavy t-storm";
    case 98: return "T-storm, dust";
    case 99: return "Hvy t-storm, hail";
  }
  return "Code " + std::to_string(code);
}

WeatherGroup weatherGroup(int code) {
  switch (code) {
    case 51: case 53: case 55: return WeatherGroup::DRIZZLE;
    case 58: case 59: case 61: case 63: return WeatherGroup::RAIN;
    case 16: case 65: case 80: case 81: return WeatherGroup::SHOWERS;
    case 56: case 57: case 66: case 67: return WeatherGroup::FREEZING;
    case 36: case 37: case 38: case 39: case 71: case 73: case 75: case 76: case 77: case 85: case 86:
      return WeatherGroup::SNOW;
    case 68: case 69: case 83: case 84: return WeatherGroup::MIXED;
    case 79: case 87: case 88: case 89: case 90: return WeatherGroup::HAIL;
    case 17: case 95: case 96: case 97: case 98: case 99: return WeatherGroup::THUNDER;
    case 4: case 5: case 10: case 12: case 40: case 45: case 49: return WeatherGroup::FOG;
    case 6: case 7: case 8: case 9: case 30: case 31: case 34: return WeatherGroup::DUST;
    case 18: return WeatherGroup::SQUALL;
    case 19: return WeatherGroup::TORNADO;
  }
  return WeatherGroup::NONE;
}

std::string skyCoverName(float tenths) {
  if (tenths < 1) return "Clear";
  if (tenths < 3) return "Few";
  if (tenths < 5) return "Scattered";
  if (tenths < 8) return "Broken";
  return "Overcast";
}

std::string compassPoint(int degrees) {
  static const char *const kPoints[] = {"N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
                                        "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"};
  int d = ((degrees % 360) + 360) % 360;
  return kPoints[(d * 2 + 22) / 45 % 16];
}

bool hasSeaLevelPressure(const std::string &metar) {
  std::vector<std::string> t = tokens(metar);
  for (size_t i = rmkIndex(t) + 1; i < t.size(); i++) {
    int slp;
    if (seaLevelPressure(t[i], slp)) return true;
  }
  return false;
}

bool hasTGroup(const std::string &metar) {
  std::vector<std::string> t = tokens(metar);
  for (size_t i = rmkIndex(t) + 1; i < t.size(); i++) {
    int a, b;
    bool c;
    if (tGroup(t[i], a, c, b)) return true;
  }
  return false;
}

std::string reportType(const std::string &metar) {
  std::vector<std::string> t = tokens(metar);
  if (!t.empty() && (t[0] == "METAR" || t[0] == "SPECI")) return t[0];
  return "";
}

bool isCorrection(const std::string &metar) {
  std::vector<std::string> t = tokens(metar);
  size_t i = 0;
  bool cor = false;
  while (i < t.size() && !isTimeGroup(t[i])) cor |= t[i++] == "COR";
  if (i == t.size()) return false;
  for (i++; i < t.size() && (t[i] == "AUTO" || t[i] == "COR"); i++) cor |= t[i] == "COR";
  return cor;
}

std::string station(const std::string &metar) {
  std::vector<std::string> t = tokens(metar);
  size_t i = reportType(metar).empty() ? 0 : 1;
  return i < t.size() ? t[i] : "";
}

bool reportTime(const std::string &metar, int &day, int &hour, int &minute) {
  std::vector<std::string> t = tokens(metar);
  for (size_t i = 0; i < rmkIndex(t); i++) {
    const std::string &s = t[i];
    if (isTimeGroup(s)) {
      day = number(s, 0, 2);
      hour = number(s, 2, 2);
      minute = number(s, 4, 2);
      return true;
    }
  }
  return false;
}

}  // namespace Metar
