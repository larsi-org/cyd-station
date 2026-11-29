// WeatherStation: one US METAR station on a Cheap Yellow Display, read straight from NOAA's
// Aviation Weather Center (aviationweather.gov), no key needed.
//
// On first boot, or whenever no saved Wi-Fi network connects, the board opens an access point
// named "CYD-Station-Setup-XXXXXX": join it and pick a network. Once connected, the screen shows
// "Config: <ip>"; visit that address, pick a state on the grid, then one of its stations that
// reported in the last hour, the display mode and the graphs. What is fetched and which reports
// count: CydWeatherSource.h.

#include <CydStation.h>
#include <CydWeatherSource.h>

CydWeatherSource source;

void setup() { CydStation::begin(source); }

void loop() { CydStation::loop(); }
