// metar_test.cpp
// MIT License
// https://opensource.org/licenses/MIT
// Copyright (c) 2026, Lars Schumann, larsi.org@gmail.com
//
// Desktop test of Metar.cpp against the vectors of weather-tools' MetarTest.kt (the parser this
// one ports). Build and run from examples/WeatherStation:
//   g++ -std=c++17 -Wall -I. test/metar_test.cpp Metar.cpp -o /tmp/metar_test && /tmp/metar_test
// Each value prints as Metar.kt stores it: one decimal for channels 0, 1, 3, 5 and 7, two for 10,
// three for 6, whole numbers for 2, 4, 8 and 9.

#include <cstdio>
#include <string>

#include "Metar.h"

static int failures = 0;

static const char *decimals(int c) {
  if (c == 10) return "%d=%.2f";
  if (c == 6) return "%d=%.3f";
  if (c == 0 || c == 1 || c == 3 || c == 5 || c == 7) return "%d=%.1f";
  return "%d=%.0f";
}

static std::string format(const Metar::Values &v) {
  std::string out = "{";
  for (int c = 0; c < Metar::kChannels; c++) {
    if (!v.has[c]) continue;
    char buf[32];
    snprintf(buf, sizeof buf, decimals(c), c, v.value[c]);
    if (out.size() > 1) out += ", ";
    out += buf;
  }
  return out + "}";
}

static std::string channel(const std::string &metar, int c) {
  Metar::Values v = Metar::parse(metar);
  if (!v.has[c]) return "null";
  char buf[32];
  snprintf(buf, sizeof buf, decimals(c), c, v.value[c]);
  return std::string(buf).substr(std::string(buf).find('=') + 1);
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
         "{0=2.8, 1=-5.6, 2=54, 3=1033.8, 4=330, 5=5.1, 6=0.000, 8=10, 10=16.09}");

  // parse takes the most covered cloud layer, not the lowest
  expect("KSEA clouds", channel("KSEA 241753Z 10014G25KT 10SM BKN075 BKN095 OVC120 12/00 A2982 RMK AO2 SLP105 T01220000", 8), "10");
  expect("KMIA clouds", channel("KMIA 241753Z 36005KT 10SM FEW027 BKN060 OVC140 24/21 A2997 RMK AO2 SLP148 T02390211", 8), "10");
  expect("KORD clouds", channel("KORD 241651Z 35007KT 10SM BKN031 BKN250 03/M04 A3056 RMK AO2 SLP356 T00331044", 8), "6");
  expect("KDEN clouds", channel("KDEN 241753Z 21010KT 10SM FEW090 FEW200 08/M09 A3028 RMK AO2 SLP252 T00831089", 8), "2");
  expect("KSAN clouds", channel("KSAN 241751Z 18003KT 10SM SCT200 19/07 A3019 RMK AO2 SLP224 T01940067", 8), "4");

  // parse reads clear sky as 0 and leaves clouds out when the METAR has no cloud group
  expect("CLR", channel("KTUS 241753Z 12017G26KT 10SM CLR 18/M02 A3020 RMK AO2 SLP208 T01781022", 8), "0");
  expect("CAVOK", channel("EDDF 241750Z 24008KT CAVOK 09/02 Q1021", 8), "0");
  expect("no cloud group", channel("KXYZ 241750Z 24008KT 10SM 09/02 A3001 RMK AO2", 8), "null");

  // parse reads vertical visibility as overcast and M temperatures as negative
  const char *vv = "KROC 010054Z 25010KT 1/2SM R04/5000VP6000FT SN FZFG VV009 M04/M04 A2949 RMK AO2 SLP998 SNINCR 1/6 P0006 T10441044";
  expect("VV temperature", channel(vv, 0), "-4.4");
  expect("VV dew point", channel(vv, 1), "-4.4");
  expect("VV humidity", channel(vv, 2), "100");
  expect("SLP998", channel(vv, 3), "999.8");
  expect("VV clouds", channel(vv, 8), "10");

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
  expect("remark clouds", channel("KXYZ 241750Z 24008KT 10SM 20/10 A3001 RMK AO2 FEW020 CB DSNT W", 8), "null");

  // parse reads past a leading report type, as AWC sends it
  const char *awc = "METAR KROC 110554Z 24005KT 10SM FEW070 04/03 A2996 RMK AO2 SLP149 T00390028 10122 20039 50001 $";
  expect("AWC", format(Metar::parse(awc)), "{0=3.9, 1=2.8, 2=93, 3=1014.9, 4=240, 5=2.6, 6=0.000, 8=2, 10=16.09}");
  expect("type", Metar::reportType(awc), "METAR");
  expect("station", Metar::station(awc), "KROC");
  int d = 0, h = 0, m = 0;
  bool hasTime = Metar::reportTime(awc, d, h, m);
  char when[32];
  snprintf(when, sizeof when, "%d %02d:%02d", d, h, m);
  expect("time", hasTime ? when : "none", "11 05:54");
  expect("no type", Metar::reportType("KROC 241754Z 33010KT"), "");
  expect("station without type", Metar::station("KROC 241754Z 33010KT"), "KROC");

  // isCorrection reads the header words only
  auto cor = [](const char *m) { return Metar::isCorrection(m) ? "true" : "false"; };
  expect("COR after time", cor("METAR KEYW 151653Z COR 16014G21KT 10SM"), "true");
  expect("COR before station", cor("METAR COR KNKT 070755Z 33013G22KT"), "true");
  expect("COR before time", cor("KNKT COR 071555Z 20007KT RMK AO2"), "true");
  expect("AUTO COR", cor("METAR KBLV 270155Z AUTO COR 22012KT 10SM CLR 27/17 A2972 RMK AO2A COR 0257"), "true");
  expect("COR AUTO", cor("METAR EGCC 021920Z COR AUTO VRB01KT 9999 NCD 05/04 Q1030"), "true");
  expect("COR in remarks", cor("METAR KEYW 151653Z 16014G21KT 10SM RMK AO2 COR 1655"), "false");
  expect("no time group", cor("METAR COR KROC 28010KT 10SM CLR 11/02 A2992"), "false");
  expect("past the modifiers", cor("KXYZ 241750Z VCSH COR 24008KT"), "false");

  // hasTGroup finds the T group in the remarks only
  expect("KBLV 13:55", Metar::hasTGroup("METAR KBLV 051355Z 06008KT 3/8SM SN FZFG VV009 M04/M05 A3014 RMK AO2A SLP215 P0003 T10361049 $") ? "true" : "false", "true");
  expect("KBLV 13:57", Metar::hasTGroup("METAR KBLV 051357Z 06011KT 1/4SM +SN FZFG VV009 M04/M05 A3014 RMK AO2A CIG 009V011 SLP215 $") ? "true" : "false", "false");
  expect("T group without dew point", Metar::hasTGroup("KROC 101053Z AUTO 28010KT 10SM CLR 11/// A2992 RMK AO2 T0106") ? "true" : "false", "true");
  expect("no remarks", Metar::hasTGroup("KROC 101053Z 28010KT 10SM CLR 11/02 A2992") ? "true" : "false", "false");
  expect("empty", Metar::hasTGroup("") ? "true" : "false", "false");


  // rain: the P group, a trace as 0, no P group at a gauge as 0; none without a working gauge
  expect("P0007", channel("METAR KLAA 091353Z AUTO 02012G18KT 1/2SM SN FZFG VV005 M02/M02 A3000 RMK AO2 SNB1254 SLP170 P0007 T10171022 $", 6), "1.778");
  expect("P0001", channel("METAR KLAA 191453Z AUTO 00000KT 3/4SM -SN BR OVC021 M03/M04 A3037 RMK AO2 SLP301 P0001 60001 T10331044 53016 $", 6), "0.254");
  expect("P0000", channel("KROC 270454Z 34012KT 5SM -RA BR BKN010 OVC017 04/03 A2984 RMK AO2 PK WND 33026/0427 RAB52 SLP110 P0000 T00440033 4019400", 6), "0.000");
  expect("AO2 dry", channel("METAR KLAA 010053Z AUTO 20009KT 10SM CLR 03/M05 A3007 RMK AO2 SLP207 T00331050 $", 6), "0.000");
  expect("AO2A dry", channel("METAR KBLV 051357Z 06011KT 1/4SM +SN FZFG VV009 M04/M05 A3014 RMK AO2A CIG 009V011 SLP215 $", 6), "0.000");
  expect("A02 dry", channel("KDEN 020553Z 08008KT 10SM FEW110 FEW220 19/10 A2997 RMK A02 SLP061 T01940100", 6), "0.000");
  expect("P0085", channel("KDEN 182353Z 08008KT 10SM -TSRA OVC080 19/10 A2997 RMK AO2 SLP061 P0085 T01940100", 6), "21.590");
  expect("PNO", channel("METAR KEYW 151653Z COR 16014G21 10SM FEW018 28/23 A3002 RMK AO2 LTG DSNT N SLP171 T02830228 PNO $", 6), "null");
  expect("AO1", channel("KXYZ 241750Z 24008KT 10SM 09/02 A3001 RMK AO1 SLP165", 6), "null");
  expect("no gauge", channel("KXYZ 241750Z 24008KT 10SM 09/02 A3001", 6), "null");
  expect("P without AO2", channel("KXYZ 241750Z 24008KT 10SM -RA OVC010 09/08 A3001 RMK P0002", 6), "0.508");

  // gust, rounded like the speed; typos left out
  expect("G39KT", channel("KROC 092054Z 21017G39KT 10SM SCT035 14/09 A2966", 7), "20.1");
  expect("G17KT", channel("METAR KSUS 070254Z 24008G17KT 10SM CLR 22/14 A2986 RMK AO2 SLP106 T02220144", 7), "8.8");
  expect("G51KT", channel("METAR KLAA 161853Z AUTO 35025G51KT 9SM CLR 06/M13 A3006 RMK AO2 PK WND 34051/1848 SLP183 T00561133 $", 7), "26.2");
  expect("G12MPS", channel("UUEE 241750Z 27006G12MPS 9999 BKN020 M02/M05 Q1015", 7), "12.0");
  expect("no gust", channel("KROC 101053Z 28010KT 10SM CLR 11/02 A2992", 7), "null");
  expect("G250KT", channel("METAR KOUN 052245Z 18015G250KT 10SM CLR 22/06 A2970", 7), "null");
  expect("gust below speed", channel("METAR KOUN 221945Z 31019G15KT 10SM CLR 08/M11 A3065", 7), "null");

  // visibility in miles, with fractions and bounds, or in meters
  expect("10SM", channel("KROC 101053Z 28010KT 10SM CLR 11/02 A2992", 10), "16.09");
  expect("1 1/2SM", channel("KROC 101053Z 28010KT 1 1/2SM BR OVC004 11/11 A2992", 10), "2.41");
  expect("1/4SM", channel("KROC 101053Z 28010KT 1/4SM FG VV002 11/11 A2992", 10), "0.40");
  expect("M1/4SM", channel("KROC 101053Z AUTO 28010KT M1/4SM FG VV002 11/11 A2992", 10), "0.40");
  expect("P6SM", channel("KROC 101053Z 28010KT P6SM SKC 11/02 A2992", 10), "9.66");
  expect("9999", channel("UUEE 241750Z 27006MPS 9999 BKN020 M02/M05 Q1015", 10), "10.00");
  expect("0800", channel("EDDF 241750Z 24008KT 0800 FG VV001 02/02 Q1021", 10), "0.80");
  expect("no visibility", channel("KLAA 220153Z AUTO VCTS 19/14 A2989 RMK AO2", 10), "null");

  // present weather: WMO 4677, the highest group
  struct { const char *group, *code; } wx[] = {
    {"BR", "10"}, {"-RA", "61"}, {"RA", "63"}, {"+RA", "65"}, {"-SN", "71"}, {"SN", "73"}, {"+SN", "75"},
    {"-DZ", "51"}, {"DZ", "53"}, {"FG", "45"}, {"MIFG", "12"}, {"BCFG", "45"}, {"FZFG", "49"}, {"VCFG", "40"},
    {"HZ", "5"}, {"FU", "4"}, {"DU", "6"}, {"BLDU", "30"}, {"BLSN", "38"}, {"TS", "17"}, {"VCTS", "17"},
    {"VCSH", "16"}, {"-TSRA", "95"}, {"TSRA", "95"}, {"+TSRA", "97"}, {"-SHRA", "80"}, {"SHRA", "81"},
    {"-SHSN", "85"}, {"-FZRA", "66"}, {"FZRA", "67"}, {"-FZDZ", "56"}, {"FZDZ", "57"}, {"-RASN", "68"},
    {"-SNRA", "68"}, {"-PL", "79"}, {"-RAGR", "89"}, {"SQ", "18"}, {"PO", "8"}, {"TSRAGR", "96"},
    {"+TSRAGR", "99"}, {"-FZRAPL", "79"}, {"-DZRA", "58"}, {"+FC", "19"}, {"TSUP", "95"}, {"UP", "null"},
    {"-DR", "null"},
  };
  for (auto &w : wx) {
    expect(std::string("wx ") + w.group,
           channel(std::string("KXYZ 241750Z 24008KT 3SM ") + w.group + " OVC010 02/01 A3001 RMK AO2", 9), w.code);
  }
  expect("-RA BR", channel("KROC 270154Z 27004KT 3SM -RA BR OVC031 08/08 A2977 RMK AO2 SLP085 P0007 T00780078", 9), "61");
  expect("VCTS FG", channel("KXYZ 241750Z 24008KT 1/2SM VCTS FG VV002 20/20 A3001 RMK AO2", 9), "17");
  expect("-TSRA BR", channel("KXYZ 241750Z 24008KT 3SM -TSRA BR OVC010 20/19 A3001 RMK AO2", 9), "95");
  expect("weather in remarks", channel("KROC 101053Z 28010KT 10SM CLR 11/02 A2992 RMK AO2 RAB15E30 TSB20", 9), "null");
  expect("weather in a trend", channel("EDDF 241750Z 24008KT 9999 SCT020 09/02 Q1021 TEMPO 4000 -SHRA", 9), "null");
  expect("AUTO BR", channel("METAR KDRA 301853Z AUTO 26006KT 5SM BR CLR 26/M06 A2998 RMK AO2", 9), "10");
  expect("full -RA BR", format(Metar::parse("KROC 270154Z 27004KT 3SM -RA BR OVC031 08/08 A2977 RMK AO2 SLP085 P0007 T00780078")),
         "{0=7.8, 1=7.8, 2=100, 3=1008.5, 4=270, 5=2.1, 6=1.778, 8=10, 9=61, 10=4.83}");
  expect("name 61", Metar::weatherName(61), "Light rain");
  expect("name 95", Metar::weatherName(95), "Thunderstorm");
  for (int code = 0; code < 100; code++) {
    if (Metar::weatherName(code).size() > 18) expect("name length", Metar::weatherName(code), "18 characters at most");
  }

  // weatherGroup: every code with a name has an icon group, every other code none
  for (int code = 0; code < 100; code++) {
    bool named = Metar::weatherName(code).rfind("Code ", 0) != 0;
    bool grouped = Metar::weatherGroup(code) != Metar::WeatherGroup::NONE;
    if (named != grouped) expect("group " + std::to_string(code), grouped ? "grouped" : "none", named ? "grouped" : "none");
  }
  expect("group 61", Metar::weatherGroup(61) == Metar::WeatherGroup::RAIN ? "RAIN" : "other", "RAIN");
  expect("group 96", Metar::weatherGroup(96) == Metar::WeatherGroup::THUNDER ? "THUNDER" : "other", "THUNDER");

  // skyCoverName: the five covers parse() gives
  expect("sky 0", Metar::skyCoverName(0), "Clear");
  expect("sky 2", Metar::skyCoverName(2), "Few");
  expect("sky 4", Metar::skyCoverName(4), "Scattered");
  expect("sky 6", Metar::skyCoverName(6), "Broken");
  expect("sky 10", Metar::skyCoverName(10), "Overcast");

  // compassPoint: 22.5 degrees a point, a half-way direction rounds up
  expect("compass 360", Metar::compassPoint(360), "N");
  expect("compass 10", Metar::compassPoint(10), "N");
  expect("compass 20", Metar::compassPoint(20), "NNE");
  expect("compass 250", Metar::compassPoint(250), "WSW");
  expect("compass 350", Metar::compassPoint(350), "N");
  expect("compass 340", Metar::compassPoint(340), "NNW");

  // hasSeaLevelPressure: SLPddd in the remarks, not SLPNO
  expect("SLP232", Metar::hasSeaLevelPressure("KABI 152352Z 02008KT 1 3/4SM BR BKN003 OVC007 09/09 A3023 RMK AO2 SLP232 T00940089 $") ? "true" : "false", "true");
  expect("no SLP", Metar::hasSeaLevelPressure("KABI 152356Z 02008KT 2SM BR BKN005 OVC010 09/09 A3023 RMK AO2 T00940089 $") ? "true" : "false", "false");
  expect("SLPNO", Metar::hasSeaLevelPressure("KABI 152357Z 02008KT 2SM BR BKN005 OVC010 09/09 A3023 RMK AO2 SLPNO T00940089 $") ? "true" : "false", "false");
  expect("PRESRR", Metar::hasSeaLevelPressure("KABI 152352Z 02008KT RMK AO2 PRESRR") ? "true" : "false", "false");

  printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
  return failures == 0 ? 0 : 1;
}
