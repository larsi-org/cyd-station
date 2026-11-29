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

// ^(\d{3}|VRB)(\d{2,3})(?:G\d{2,3})?(KT|MPS)$: direction (-1 for VRB), speed and whether in knots.
bool wind(const std::string &t, int &direction, int &speed, bool &knots) {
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
  if (g != std::string::npos) {
    std::string gust = rest.substr(g + 1);
    if ((gust.size() != 2 && gust.size() != 3) || !isDigits(gust, 0, gust.size())) return false;
  }
  speed = number(sp, 0, sp.size());
  return true;
}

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
  Values v;

  bool hasTemperature = false, hasDew = false;
  int temperature = 0, dew = 0;  // tenths
  int cover = -1;
  for (size_t i = 0; i < rmk; i++) {
    int direction, speed;
    bool knots;
    if (wind(t[i], direction, speed, knots)) {
      // Rounded to hundredths first, then tenths, half up, all in whole numbers.
      long hundredths = knots ? std::lround(speed * 1852.0 / 3600.0 * 100) : speed * 100L;
      v.has[5] = true;
      v.value[5] = ((hundredths + 5) / 10) / 10.0f;
      if (direction > 0) {
        v.has[4] = true;
        v.value[4] = direction;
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
  }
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
      v.has[3] = true;
      v.value[3] = slp / 10.0f;
    }
  }

  if (hasTemperature) {
    v.has[0] = true;
    v.value[0] = temperature / 10.0f;
  }
  if (hasDew) {
    v.has[1] = true;
    v.value[1] = dew / 10.0f;
  }
  if (hasTemperature && hasDew) {
    v.has[2] = true;
    v.value[2] = relativeHumidity(temperature / 10.0, dew / 10.0);
  }
  if (cover >= 0) {
    v.has[6] = true;
    v.value[6] = cover;
  }
  return v;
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

std::string station(const std::string &metar) {
  std::vector<std::string> t = tokens(metar);
  size_t i = reportType(metar).empty() ? 0 : 1;
  return i < t.size() ? t[i] : "";
}

bool reportTime(const std::string &metar, int &day, int &hour, int &minute) {
  std::vector<std::string> t = tokens(metar);
  for (size_t i = 0; i < rmkIndex(t); i++) {
    const std::string &s = t[i];
    if (s.size() == 7 && s[6] == 'Z' && isDigits(s, 0, 6)) {
      day = number(s, 0, 2);
      hour = number(s, 2, 2);
      minute = number(s, 4, 2);
      return true;
    }
  }
  return false;
}

}  // namespace Metar
