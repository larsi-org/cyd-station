// metar_test.cpp
// MIT License
// https://opensource.org/licenses/MIT
// Copyright (c) 2026, Lars Schumann, larsi.org@gmail.com
//
// Desktop test of src/Metar.cpp against the vectors of weather-tools' MetarTest.kt (the parser
// this one ports). Build and run from the repo root:
//   g++ -std=c++17 -Wall -Isrc test/metar_test.cpp src/Metar.cpp -o /tmp/metar_test && /tmp/metar_test
// Each value prints as Metar.kt stores it: one decimal for channels 0, 1, 3 and 5, whole numbers
// for 2, 4 and 6.

#include <cstdio>
#include <string>

#include "Metar.h"

static int failures = 0;

static std::string format(const Metar::Values &v) {
  std::string out = "{";
  for (int c = 0; c < Metar::kChannels; c++) {
    if (!v.has[c]) continue;
    char buf[32];
    bool tenths = c == 0 || c == 1 || c == 3 || c == 5;
    if (tenths) snprintf(buf, sizeof buf, "%d=%.1f", c, v.value[c]);
    else snprintf(buf, sizeof buf, "%d=%d", c, (int)v.value[c]);
    if (out.size() > 1) out += ", ";
    out += buf;
  }
  return out + "}";
}

static std::string channel(const std::string &metar, int c) {
  Metar::Values v = Metar::parse(metar);
  if (!v.has[c]) return "null";
  char buf[32];
  bool tenths = c == 0 || c == 1 || c == 3 || c == 5;
  if (tenths) snprintf(buf, sizeof buf, "%.1f", v.value[c]);
  else snprintf(buf, sizeof buf, "%d", (int)v.value[c]);
  return buf;
}

static void expect(const std::string &what, const std::string &got, const std::string &want) {
  if (got != want) {
    printf("FAIL %s: got %s, want %s\n", what.c_str(), got.c_str(), want.c_str());
    failures++;
  }
}

int main() {
  // parse reads a full METAR, the remark's T group and SLP included
  expect("full", format(Metar::parse("KROC 241754Z 33010KT 10SM OVC035 03/M06 A3050 RMK AO2 SLP338 T00281056 10033 21006 50007")),
         "{0=2.8, 1=-5.6, 2=54, 3=1033.8, 4=330, 5=5.1, 6=10}");

  // parse takes the most covered cloud layer, not the lowest
  expect("KSEA clouds", channel("KSEA 241753Z 10014G25KT 10SM BKN075 BKN095 OVC120 12/00 A2982 RMK AO2 SLP105 T01220000", 6), "10");
  expect("KMIA clouds", channel("KMIA 241753Z 36005KT 10SM FEW027 BKN060 OVC140 24/21 A2997 RMK AO2 SLP148 T02390211", 6), "10");
  expect("KORD clouds", channel("KORD 241651Z 35007KT 10SM BKN031 BKN250 03/M04 A3056 RMK AO2 SLP356 T00331044", 6), "6");
  expect("KDEN clouds", channel("KDEN 241753Z 21010KT 10SM FEW090 FEW200 08/M09 A3028 RMK AO2 SLP252 T00831089", 6), "2");
  expect("KSAN clouds", channel("KSAN 241751Z 18003KT 10SM SCT200 19/07 A3019 RMK AO2 SLP224 T01940067", 6), "4");

  // parse reads clear sky as 0 and leaves clouds out when the METAR has no cloud group
  expect("CLR", channel("KTUS 241753Z 12017G26KT 10SM CLR 18/M02 A3020 RMK AO2 SLP208 T01781022", 6), "0");
  expect("CAVOK", channel("EDDF 241750Z 24008KT CAVOK 09/02 Q1021", 6), "0");
  expect("no cloud group", channel("KXYZ 241750Z 24008KT 10SM 09/02 A3001 RMK AO2", 6), "null");

  // parse reads vertical visibility as overcast and M temperatures as negative
  const char *vv = "KROC 010054Z 25010KT 1/2SM R04/5000VP6000FT SN FZFG VV009 M04/M04 A2949 RMK AO2 SLP998 SNINCR 1/6 P0006 T10441044";
  expect("VV temperature", channel(vv, 0), "-4.4");
  expect("VV dew point", channel(vv, 1), "-4.4");
  expect("VV humidity", channel(vv, 2), "100");
  expect("SLP998", channel(vv, 3), "999.8");
  expect("VV clouds", channel(vv, 6), "10");

  // parse falls back to whole degrees without a T group, and leaves out what is missing
  const char *whole = "KXYZ 241750Z VRB03KT 10SM SCT040 03/M06 A3001 RMK AO2 SLPNO";
  expect("whole temperature", channel(whole, 0), "3.0");
  expect("whole dew point", channel(whole, 1), "-6.0");
  expect("whole humidity", channel(whole, 2), "52");
  expect("SLPNO", channel(whole, 3), "null");
  expect("VRB direction", channel(whole, 4), "null");
  expect("VRB speed", channel(whole, 5), "1.5");

  // parse gives a calm wind a speed of 0 and no direction, and reads MPS
  expect("calm direction", channel("KPHX 241751Z 00000KT 10SM FEW250 19/02 A3019 RMK AO2", 4), "null");
  expect("calm speed", channel("KPHX 241751Z 00000KT 10SM FEW250 19/02 A3019 RMK AO2", 5), "0.0");
  expect("MPS", channel("UUEE 241750Z 27006MPS 9999 BKN020 M02/M05 Q1015", 5), "6.0");

  // parse rounds wind speed as NOAA does, to hundredths and then tenths
  expect("17 kt", channel("KROC 092054Z 21017G39KT 10SM SCT035 14/09 A2966", 5), "8.8");
  expect("31 kt", channel("KROC 092154Z 25031G48KT 10SM BKN040 11/04 A2977", 5), "16.0");

  // parse ignores cloud words in the remarks
  expect("remark clouds", channel("KXYZ 241750Z 24008KT 10SM 20/10 A3001 RMK AO2 FEW020 CB DSNT W", 6), "null");

  // parse reads past a leading report type, as AWC sends it
  const char *awc = "METAR KROC 110554Z 24005KT 10SM FEW070 04/03 A2996 RMK AO2 SLP149 T00390028 10122 20039 50001 $";
  expect("AWC", format(Metar::parse(awc)), "{0=3.9, 1=2.8, 2=93, 3=1014.9, 4=240, 5=2.6, 6=2}");
  expect("type", Metar::reportType(awc), "METAR");
  expect("station", Metar::station(awc), "KROC");
  int d = 0, h = 0, m = 0;
  bool hasTime = Metar::reportTime(awc, d, h, m);
  char when[32];
  snprintf(when, sizeof when, "%d %02d:%02d", d, h, m);
  expect("time", hasTime ? when : "none", "11 05:54");
  expect("no type", Metar::reportType("KROC 241754Z 33010KT"), "");
  expect("station without type", Metar::station("KROC 241754Z 33010KT"), "KROC");

  // hasTGroup finds the T group in the remarks only
  expect("KBLV 13:55", Metar::hasTGroup("METAR KBLV 051355Z 06008KT 3/8SM SN FZFG VV009 M04/M05 A3014 RMK AO2A SLP215 P0003 T10361049 $") ? "true" : "false", "true");
  expect("KBLV 13:57", Metar::hasTGroup("METAR KBLV 051357Z 06011KT 1/4SM +SN FZFG VV009 M04/M05 A3014 RMK AO2A CIG 009V011 SLP215 $") ? "true" : "false", "false");
  expect("T group without dew point", Metar::hasTGroup("KROC 101053Z AUTO 28010KT 10SM CLR 11/// A2992 RMK AO2 T0106") ? "true" : "false", "true");
  expect("no remarks", Metar::hasTGroup("KROC 101053Z 28010KT 10SM CLR 11/02 A2992") ? "true" : "false", "false");
  expect("empty", Metar::hasTGroup("") ? "true" : "false", "false");

  printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
  return failures == 0 ? 0 : 1;
}
