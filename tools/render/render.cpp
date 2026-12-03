// render.cpp
// MIT License
// https://opensource.org/licenses/MIT
// Copyright (c) 2026, Lars Schumann
//
// Renders a firmware's pages on the desktop with the firmware's own code: CydStation.cpp draws
// into Adafruit GFX's GFXcanvas16 (shim/Adafruit_ILI9341.h), and the source fetches live data
// through curl (shim/WiFiClientSecure.h), so a page is pixel for pixel what the CYD shows. Built
// twice by render.sh, with RENDER_WEATHER for WeatherStation's source and without for
// SensorsStation's. Writes <out prefix>-<page>.ppm for every page of the "both" display mode.
//   render-weather|render-sensors <station> <inverse 0|1> <graph property>x3 <out prefix>
// A graph is the first channel with that property (the label the screen shows).
#include "CydStation.cpp"
#include <chrono>
#include <cstdio>
#include <thread>
#include <WiFiClientSecure.h>
#ifdef RENDER_WEATHER
#include "CydWeatherSource.h"
#else
#include "CydSensorsSource.h"
#endif

HostSerial Serial;
HostEsp ESP;
HostWiFi WiFi;
static auto t0 = std::chrono::steady_clock::now();
unsigned long millis() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
}
void delay(unsigned long ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

bool loadCydConfig(CydConfig &, CydSource &) { return true; }
void runCydSetupPortal(CydSource &) {}
void startCydConfigServer(CydSource &) {}
void handleCydConfigServer() {}
bool configServerSaved() { return false; }
String cydStationSelect(const String &, const String &) { return ""; }
String cydHtmlEscape(const String &in) { return in; }

void WiFiClientSecure::load() {
  if (loaded_) return;
  loaded_ = true;
  size_t a = request_.find(' '), b = request_.find(' ', a + 1);
  std::string url = "https://" + host_ + request_.substr(a + 1, b - a - 1);
  std::string cmd = "curl -s -i --http1.1 -A cyd-station '" + url + "'";
  fprintf(stderr, "GET %s\n", url.c_str());
  FILE *p = popen(cmd.c_str(), "r");
  char buf[65536];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, p)) > 0) body_.append(buf, n);
  pclose(p);
}

int main(int argc, char **argv) {
  if (argc != 7) return 2;
  Preferences prefs;
#ifdef RENDER_WEATHER
  static CydWeatherSource src;
  prefs.putString("wxStation", argv[1]);
  prefs.putString("wxState", "NY");
  prefs.putString("wxName", "");
#else
  static CydSensorsSource src;
  prefs.putString("sensorsUrl", "https://larsi.org/api/sensors/");
  prefs.putString("sensorsPrefix", argv[1]);
#endif
  src.loadSettings(prefs);
  source = &src;
  config.inverseDisplay = String(argv[2]) == "1";
  config.displayMode = "both";

  if (!src.fetchChannels(data) || !src.fetchLatest(data)) { fprintf(stderr, "fetch failed\n"); return 1; }
  for (int g = 0; g < CydData::kGraphs; g++) {
    config.graphChannels[g] = -1;
    for (int i = 0; i < data.channelCount(); i++)
      if (data.channel(i).property == argv[3 + g] && config.graphChannels[g] < 0) config.graphChannels[g] = data.channel(i).id;
    if (config.graphChannels[g] < 0) { fprintf(stderr, "no channel %s\n", argv[3 + g]); return 1; }
  }
  fetchHistory();

  for (currentPage = 0; currentPage < totalPages(); currentPage++) {
    drawCurrentPage();
    String path = String(argv[6]) + "-" + String(currentPage + 1) + ".ppm";
    FILE *f = fopen(path.c_str(), "wb");
    fprintf(f, "P6 %d %d 255\n", tft.width(), tft.height());
    const uint16_t *px = tft.getBuffer();
    for (int i = 0; i < tft.width() * tft.height(); i++) {
      uint16_t c = px[i];
      uint8_t r = (c >> 11) & 0x1F, gr = (c >> 5) & 0x3F, b = c & 0x1F;
      uint8_t rgb[3] = {(uint8_t)(r << 3 | r >> 2), (uint8_t)(gr << 2 | gr >> 4), (uint8_t)(b << 3 | b >> 2)};
      fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    printf("%s\n", path.c_str());
  }
  return 0;
}
