// CydStation.cpp
// MIT License
// https://opensource.org/licenses/MIT
// Copyright (c) 2026, Lars Schumann, larsi.org@gmail.com
//
// The screen and the main loop of a CYD station (CydStation.h). Data comes from the source into
// CydData; this file only draws it.

#include "CydStation.h"

#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include <SPI.h>
#include <WiFi.h>
#include <time.h>

#include "CydConfig.h"
#include "CydData.h"
#include "CydPortal.h"
#include "color565.h"

namespace {

// --- CYD pin mapping (ESP32-2432S028R) ------------------------------------------------------
// The display is on the "HSPI-pattern" pins (14/13/12), not the ESP32's default VSPI pins, so
// it needs its own SPIClass instance rather than the implicit default one.
const int TFT_SCLK = 14;
const int TFT_MISO = 12;
const int TFT_MOSI = 13;
const int TFT_CS = 15;
const int TFT_DC = 2;
const int TFT_RST = -1;  // tied to EN
const int TFT_BL = 21;   // backlight, driven HIGH for full brightness

// Onboard RGB status LED: unused, but left floating it glows dim (active-low, so an undriven pin
// partly conducts) rather than staying off.
const int LED_R = 4;
const int LED_G = 16;
const int LED_B = 17;

const int SCREEN_ROTATION = 0;  // portrait; use 2 if mounted upside down

// Shared right-edge margin: drawGraphs()'s plot area ends here, and the header's page indicator
// and drawValues()'s age column are right-aligned to it, so all three read as one margin.
const int RIGHT_MARGIN = 12;

SPIClass hspi(HSPI);
Adafruit_ILI9341 tft(&hspi, TFT_DC, TFT_CS, TFT_RST);

CydSource *source = nullptr;
CydConfig config;
CydData data;

// --- Refresh timing --------------------------------------------------------------------------
const unsigned long REFRESH_INTERVAL_MS = 5UL * 60UL * 1000UL;  // 5 minutes
unsigned long lastRefresh = 0;
bool firstRefresh = true;

// A station's channel list (labels, units) hardly ever changes, so it is fetched once an hour,
// not with every refresh.
const unsigned long CHANNELS_INTERVAL_MS = 60UL * 60UL * 1000UL;  // 1 hour
unsigned long lastChannelsFetch = 0;
bool haveChannels = false;

// Channels that don't fit on one page cycle: the header stays, the rows below it change.
// ROWS_PER_PAGE comes from the portrait screen: each row (label line + value line) is 25 px tall
// plus a 6 px gap, against 320 - 34 header - 16 footer = 270 px: n*25 + (n-1)*6 <= 270 gives 8.
const int ROWS_PER_PAGE = 8;
const unsigned long PAGE_INTERVAL_MS = 10UL * 1000UL;  // 10 seconds per page
unsigned long lastPageFlip = 0;
int currentPage = 0;

// Vertical dividers splitting the graph window into equal spans: 2 h each for sensors' 6 h,
// 24 h each for weather's 72 h. kGraphColumns (72) is a multiple of 3, so every divider falls on
// a column boundary.
const int GRID_SECTIONS = 3;

// --- Display ---------------------------------------------------------------------------------

// Theme colors from color565.h's shared web-safe palette (larsi.org/graphics/colors/), picked by
// "notches" on the 6-level gray and blue ladders away from the background, the same in both
// modes. config.inverseDisplay swaps the dark background for white.
uint16_t colorBg()         { return config.inverseDisplay ? COLOR565_FFF : COLOR565_000; }
uint16_t colorGrid()       { return config.inverseDisplay ? COLOR565_CCC : COLOR565_333; } // gray 1 notch from background
uint16_t colorMuted()      { return config.inverseDisplay ? COLOR565_999 : COLOR565_666; } // gray 2 notches from background
uint16_t colorLabel()      { return config.inverseDisplay ? COLOR565_666 : COLOR565_999; } // gray 3 notches from background
uint16_t colorStatusText() { return config.inverseDisplay ? COLOR565_333 : COLOR565_CCC; } // gray 4 notches from background
uint16_t colorHeader()     { return config.inverseDisplay ? COLOR565_69C : COLOR565_369; } // blue 2 notches from background
uint16_t colorValue()      { return config.inverseDisplay ? COLOR565_369 : COLOR565_69C; } // blue 3 notches from background
uint16_t colorError()      { return COLOR565_RED; }  // reads fine on both backgrounds

void drawStatus(const String &message) {
  tft.fillScreen(colorBg());
  tft.setTextColor(colorStatusText());
  tft.setTextSize(2);
  tft.setCursor(10, 100);
  tft.println(message);
}

// config.usUnits shows the channels the servers send in metric units in US units, by unit name:
// "C" in Fahrenheit, "mm" (rain) in inches, "m/s" (wind) in mph and "km" (visibility) in miles.
// Pressure stays in hPa, the unit a METAR's sea level pressure is reported in (its inHg number is
// the altimeter setting, a different value). Every conversion is affine, so converting an
// average, min or max gives the same result as converting every reading first: only what is drawn
// is converted, not CydData's columns.
float displayValue(float value, const String &unit) {
  if (!config.usUnits) return value;
  if (unit == "C") return value * 9.0f / 5.0f + 32.0f;
  if (unit == "mm") return value / 25.4f;
  if (unit == "m/s") return value * 3600.0f / 1609.344f;
  if (unit == "km") return value / 1.609344f;
  return value;
}

String displayUnit(const String &unit) {
  if (!config.usUnits) return unit;
  if (unit == "C") return "F";
  if (unit == "mm") return "in";
  if (unit == "m/s") return "mph";
  if (unit == "km") return "mi";
  return unit;
}

// Decimals of a value as shown (value in the display unit): 2 for rain in inches (a METAR reports
// hundredths of an inch; 1 would show most rainy hours as 0.0) and for visibility under 3 miles (a
// METAR reports quarters and sixteenths of a mile there: 1/4SM is 0.25, not 0.2), else 1.
int displayDecimals(const String &unit, float value) {
  String shown = displayUnit(unit);
  if (shown == "in") return 2;
  if (shown == "mi" && value < 3.0f) return 2;
  return 1;
}

// A value as text with its decimals, in the display unit, without the unit.
String displayNumber(float value, const String &unit) {
  float shown = displayValue(value, unit);
  return String(shown, displayDecimals(unit, shown));
}

String formatAge(unsigned long epoch) {
  if (epoch == 0) return "never";
  long ageSeconds = (long)time(nullptr) - (long)epoch;
  if (ageSeconds < 60) return String(ageSeconds) + "s ago";
  if (ageSeconds < 3600) return String(ageSeconds / 60) + "m ago";
  return String(ageSeconds / 3600) + "h ago";
}

int valuePages() {
  if (data.channelCount() == 0 || !source->valueLayout().empty()) return 1;
  return (data.channelCount() + ROWS_PER_PAGE - 1) / ROWS_PER_PAGE;
}

// The pages cycled through follow config.displayMode: the value list pages ("text"), the one
// graphs page ("graphs"), or the value list pages plus the graphs page at the end ("both").
int totalPages() {
  if (config.displayMode == "graphs") return 1;
  if (config.displayMode == "text") return valuePages();
  return valuePages() + 1;
}

// A channel's latest value as the value list shows it: the source's text (a name for a code), else
// the number in the display unit.
String valueText(const CydData::Channel &ch, const CydData::Reading &r) {
  String text = source->formatValue(ch.id, r.value);
  if (text.length() > 0) return text;
  return displayNumber(r.value, ch.unit) + " " + displayUnit(ch.unit);
}

// The degree sign a value text may end with (CydSource::formatValue): drawn as a small ring, not
// taken from the font, whose upper half differs between Adafruit GFX installs.
const char DEGREE = '\xB0';
const int DEGREE_WIDTH = 7;  // the ring's 5 px and a gap, in size-2 text

// Width of a value text in size 2, a trailing degree sign included.
int valueWidth(String text) {
  int extra = 0;
  if (text.endsWith(String(DEGREE))) {
    text.remove(text.length() - 1);
    extra = DEGREE_WIDTH;
  }
  int16_t bx, by;
  uint16_t bw, bh;
  tft.getTextBounds(text, 0, 0, &bx, &by, &bw, &bh);
  return bw + extra;
}

// Prints a value text in size 2 at (x, y) in color, drawing a trailing degree sign as a ring.
void printValue(String text, int x, int y, uint16_t color) {
  bool degree = text.endsWith(String(DEGREE));
  if (degree) text.remove(text.length() - 1);
  tft.setTextColor(color);
  tft.setTextSize(2);
  tft.setCursor(x, y);
  tft.print(text);
  if (degree) tft.drawCircle(tft.getCursorX() + 2, y + 2, 2, color);
}

// The age of the newest latest value, for the one-page layout's footer; "" when there is none.
String newestAge() {
  unsigned long newest = 0;
  for (int i = 0; i < data.channelCount(); i++) {
    if (data.latest(i).valid && data.latest(i).epoch > newest) newest = data.latest(i).epoch;
  }
  return newest == 0 ? "" : formatAge(newest);
}

// The value list as one page in the source's valueLayout() (see CydSource.h): the headline (label,
// then icon and value), then one line per channel, label left and value right-aligned, with
// divider lines between groups. Rows are 21 px: the value's 16 px text plus 5. For weather's 11
// channels with 3 dividers that ends at y = 285, above the footer at 305.
void drawReport(const std::vector<int> &layout) {
  const int right = tft.width() - RIGHT_MARGIN;
  const int icon = CydSource::kValueIconSize;
  int y = 34;
  bool headline = true;
  for (int id : layout) {
    if (id < 0) {
      tft.drawFastHLine(10, y - 3, right - 10, colorGrid());
      y += 2;
      continue;
    }
    int i = data.indexOf(id);
    if (i < 0) continue;
    const CydData::Channel &ch = data.channel(i);
    const CydData::Reading &r = data.latest(i);
    String text = r.valid ? valueText(ch, r) : String("no data");

    tft.setTextSize(1);
    tft.setTextColor(colorLabel());
    if (headline) {
      tft.setCursor(10, y);
      tft.print(ch.property);
      int x = 10;
      if (r.valid && source->drawValueIcon(tft, x, y + 9, id, r.value, colorValue(), config.inverseDisplay)) {
        x += icon + 4;
      }
      printValue(text, x, y + 9, r.valid ? colorValue() : colorError());
      y += 25 + 10;
      headline = false;
      continue;
    }

    tft.setCursor(10, y + 4);
    tft.print(ch.property);
    tft.setTextSize(2);
    int x = right - valueWidth(text);
    if (r.valid) source->drawValueIcon(tft, x - icon - 4, y, id, r.value, colorValue(), config.inverseDisplay);
    printValue(text, x, y, r.valid ? colorValue() : colorError());
    y += 21;
  }
}

// One value list page: per channel a label line (property left, age right) and the value.
void drawValues() {
  std::vector<int> layout = source->valueLayout();
  if (!layout.empty()) {
    drawReport(layout);
    return;
  }

  int y = 34;
  const int rowHeight = 25;
  const int gap = 6;  // matches drawGraphs()'s gap between rows

  int first = currentPage * ROWS_PER_PAGE;
  int last = min(data.channelCount(), first + ROWS_PER_PAGE);

  for (int i = first; i < last; i++) {
    const CydData::Channel &ch = data.channel(i);
    const CydData::Reading &r = data.latest(i);

    tft.setTextSize(1);
    tft.setCursor(10, y);
    tft.setTextColor(colorLabel());
    tft.print(ch.property);

    if (r.valid) {
      String ageText = formatAge(r.epoch);
      int16_t abx, aby;
      uint16_t abw, abh;
      tft.getTextBounds(ageText, 0, 0, &abx, &aby, &abw, &abh);
      tft.setCursor(tft.width() - RIGHT_MARGIN - abw, y);
      tft.setTextColor(colorMuted());
      tft.print(ageText);
    }

    tft.setTextSize(2);
    tft.setCursor(10, y + 9);
    if (r.valid) {
      printValue(valueText(ch, r), 10, y + 9, colorValue());
    } else {
      tft.setTextColor(colorError());
      tft.print("no data");
    }

    y += rowHeight + gap;
  }
}

// The graphs page: one full-width row per graph (config.graphChannels). Each row scales its y
// axis to its own channel's min and max over the window, since a row can hold anything from a
// temperature to a wind speed.
void drawGraphs() {
  const int areaTop = 34;
  const int areaBottom = 302;
  const int areaLeft = 12;
  const int areaRight = tft.width() - RIGHT_MARGIN;
  const int gap = 6;
  const int cellWidth = areaRight - areaLeft;
  const int cellHeight = (areaBottom - areaTop - (CydData::kGraphs - 1) * gap) / CydData::kGraphs;
  const int labelHeight = 10;  // one text row, shared by the label and the range

  for (int g = 0; g < CydData::kGraphs; g++) {
    int cellX = areaLeft;
    int cellY = areaTop + g * (cellHeight + gap);

    int channel = config.graphChannels[g];
    int idx = data.indexOf(channel);
    String property = idx >= 0 ? data.channel(idx).property : ("Ch " + String(channel));
    String unit = idx >= 0 ? data.channel(idx).unit : "";
    // The history may still be for the channels before a config change; draw it only when it is
    // for this row's channel.
    bool hasData = data.graphHasData(g) && data.graphChannel(g) == channel;

    tft.setTextSize(1);
    tft.setTextColor(colorLabel());
    tft.setCursor(cellX, cellY);
    tft.print(property);

    // The range right-aligned on the label's row (like drawValues()'s label and age), leaving
    // more height to the plot.
    String rangeText = hasData ? displayNumber(data.graphMin(g), unit) + "-" + displayNumber(data.graphMax(g), unit) +
                                     " " + displayUnit(unit)
                               : "no data";
    int16_t rbx, rby;
    uint16_t rw, rh;
    tft.getTextBounds(rangeText, 0, 0, &rbx, &rby, &rw, &rh);
    tft.setTextColor(hasData ? colorMuted() : colorError());
    tft.setCursor(cellX + cellWidth - rw, cellY);
    tft.print(rangeText);

    int plotX = cellX;
    int plotY = cellY + labelHeight;
    int plotW = cellWidth;
    int plotH = cellHeight - labelHeight;

    tft.drawRect(plotX, plotY, plotW, plotH, colorGrid());
    for (int s = 1; s < GRID_SECTIONS; s++) {
      int gx = plotX + s * plotW / GRID_SECTIONS;
      tft.drawFastVLine(gx, plotY, plotH, colorGrid());
    }

    if (!hasData) continue;

    float vmin = data.graphMin(g);
    float vmax = data.graphMax(g);
    if (vmax <= vmin) vmax = vmin + 1;  // flat data: avoid dividing by zero

    bool haveLast = false;
    float lastAvg = 0;
    bool havePrevPoint = false;
    int prevX = 0, prevY = 0;

    for (int c = 0; c < CydData::kGraphColumns; c++) {
      const CydData::Column &col = data.column(g, c);
      float avg;
      if (col.has) {
        avg = col.sum / col.count;
        haveLast = true;
        lastAvg = avg;
      } else if (haveLast) {
        // No sample in this column (a sparse series, or a gap): carry the last value forward
        // rather than leave a hole.
        avg = lastAvg;
      } else {
        continue;  // no data yet this far into the window
      }

      int x = plotX + c * plotW / CydData::kGraphColumns;
      int y = plotY + plotH - 1 - (int)((avg - vmin) / (vmax - vmin) * (plotH - 1));
      if (havePrevPoint) {
        tft.drawLine(prevX, prevY, x, y, colorValue());
      } else {
        tft.drawPixel(x, y, colorValue());
      }
      prevX = x;
      prevY = y;
      havePrevPoint = true;
    }
  }
}

// The header (station title, page indicator) and footer ("Config: <ip>") every page shares, then
// the page currentPage refers to under config.displayMode (see totalPages()).
void drawCurrentPage() {
  tft.fillScreen(colorBg());

  tft.setTextColor(colorHeader());
  tft.setTextSize(2);
  tft.setCursor(10, 6);
  tft.println(source->stationTitle());

  if (totalPages() > 1) {
    tft.setTextSize(1);
    tft.setTextColor(colorMuted());
    String pageText = String(currentPage + 1) + "/" + String(totalPages());
    int16_t pbx, pby;
    uint16_t pbw, pbh;
    tft.getTextBounds(pageText, 0, 0, &pbx, &pby, &pbw, &pbh);
    tft.setCursor(tft.width() - RIGHT_MARGIN - pbw, 12);
    tft.print(pageText);
  }

  if (config.displayMode == "graphs") {
    drawGraphs();
  } else if (config.displayMode == "text") {
    drawValues();
  } else if (currentPage >= valuePages()) {
    drawGraphs();
  } else {
    drawValues();
  }

  tft.setTextSize(1);
  tft.setTextColor(colorMuted());
  tft.setCursor(10, 305);
  String configText = "Config: " + WiFi.localIP().toString();
  tft.print(configText);

  // The one-page layout's single age, right-aligned; "Report" is left out when a long address
  // would run into it.
  if (!source->valueLayout().empty()) {
    String age = newestAge();
    if (age.length() > 0) {
      int right = tft.width() - RIGHT_MARGIN;
      if (10 + 6 * (int)configText.length() + 6 + 6 * (int)(age.length() + 7) <= right) age = "Report " + age;
      tft.setCursor(right - 6 * (int)age.length(), 305);
      tft.print(age);
    }
  }
}

// --- Network and time ----------------------------------------------------------------------

// Tries each saved network in turn, most recently added first. Returns false if none connects
// within timeoutMs each; the caller then runs the setup portal.
bool connectToKnownNetwork(unsigned long timeoutMs) {
  WiFi.mode(WIFI_STA);
  for (uint8_t i = 0; i < CydConfig::kMaxNetworks; i++) {
    if (config.ssids[i].length() == 0) continue;
    drawStatus("Connecting to " + config.ssids[i] + "...");
    WiFi.begin(config.ssids[i].c_str(), config.passwords[i].c_str());
    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < timeoutMs) {
      delay(250);
    }
    if (WiFi.status() == WL_CONNECTED) return true;
    WiFi.disconnect();
  }
  return false;
}

void syncTime() {
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");
}

void fetchHistory() {
  unsigned long window = source->graphWindowSeconds();
  unsigned long now = (unsigned long)time(nullptr);
  unsigned long since = now > window ? now - window : 0;
  source->fetchHistory(data, since, config.graphChannels);
}

}  // namespace

namespace CydStation {

void begin(CydSource &stationSource) {
  source = &stationSource;
  Serial.begin(115200);

  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);

  pinMode(LED_R, OUTPUT);
  pinMode(LED_G, OUTPUT);
  pinMode(LED_B, OUTPUT);
  digitalWrite(LED_R, HIGH);
  digitalWrite(LED_G, HIGH);
  digitalWrite(LED_B, HIGH);

  hspi.begin(TFT_SCLK, TFT_MISO, TFT_MOSI, TFT_CS);
  tft.begin();
  tft.setRotation(SCREEN_ROTATION);
  tft.fillScreen(colorBg());
  drawStatus("Starting...");

  bool haveWifi = loadCydConfig(config, *source);
  if (!haveWifi || !connectToKnownNetwork(15000)) {
    drawStatus("Starting setup portal...");
    runCydSetupPortal(*source);  // never returns: restarts the device once the form is saved
  }

  // The station is set on the always-on config page, once the device is on the network and can
  // fetch a real station list. A new device gets here with Wi-Fi but no station; loop() then
  // shows where the config page is.
  startCydConfigServer(*source);

  syncTime();
}

void loop() {
  handleCydConfigServer();
  if (configServerSaved()) {
    drawStatus("Saved. Rebooting...");
    delay(1000);
    ESP.restart();
  }

  if (WiFi.status() != WL_CONNECTED) {
    drawStatus("WiFi disconnected, reconnecting...");
    WiFi.reconnect();
    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) {
      delay(250);
    }
    if (WiFi.status() != WL_CONNECTED) {
      delay(2000);
      return;
    }
    syncTime();
  }

  if (time(nullptr) < 1700000000) {  // not NTP-synced yet
    drawStatus("Waiting for time sync...");
    syncTime();
    delay(1000);
    return;
  }

  if (!source->hasStation()) {
    drawStatus("Visit http://" + WiFi.localIP().toString() + "/ to pick a station");
    delay(2000);
    return;
  }

  unsigned long now = millis();

  if (!haveChannels || now - lastChannelsFetch >= CHANNELS_INTERVAL_MS) {
    if (!haveChannels) drawStatus("Fetching " + source->stationTitle() + " info...");
    if (source->fetchChannels(data) && data.channelCount() > 0) {
      haveChannels = true;
      lastChannelsFetch = now;
      firstRefresh = true;  // a new channel list starts without values: fetch them right away
    }
  }

  if (haveChannels && (firstRefresh || now - lastRefresh >= REFRESH_INTERVAL_MS)) {
    firstRefresh = false;
    lastRefresh = now;
    source->fetchLatest(data);
    if (config.displayMode != "text") fetchHistory();
    currentPage = 0;
    lastPageFlip = now;
    drawCurrentPage();
  } else if (haveChannels && totalPages() > 1 && now - lastPageFlip >= PAGE_INTERVAL_MS) {
    currentPage = (currentPage + 1) % totalPages();
    lastPageFlip = now;
    drawCurrentPage();
  }

  delay(1000);
}

}  // namespace CydStation
