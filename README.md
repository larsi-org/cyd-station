# cyd-station

An Arduino library that turns a [Cheap Yellow Display](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display)
(`ESP32-2432S028R`) into a status display for one station: its latest values and history graphs.
Background and hardware notes are at [larsi.org/make/cyd/](https://larsi.org/make/cyd/).

The library holds everything a station shares: the screen, the Wi-Fi setup portal, the config
page and the refresh loop. Where the data comes from is a *source*, and each example sketch is
one firmware with one source, which lives in the sketch's own folder.

## Firmwares

- **SensorsStation** (`examples/SensorsStation`): one location of
  [larsi.org/sensors/](https://larsi.org/sensors/), through its API at
  `https://larsi.org/api/sensors/`. Any server with the same endpoints works (see
  `examples/SensorsStation/CydSensorsSource.h`).
- **WeatherStation** (`examples/WeatherStation`): one US METAR station, read straight from NOAA's
  [Aviation Weather Center](https://aviationweather.gov/data/api/). No key is needed. It shows
  METARs only (no SPECIs, and in an hour where a METAR carries the sea level pressure, none
  without it), and in an hour where a METAR carries the T group (temperature and dew point in
  tenths), only those. Its 11 channels and their values match
  [larsi.org/weather/](https://larsi.org/weather/)'s for the same METAR: temperature, dew point,
  humidity, pressure, wind direction, speed and gust, rain, clouds, present weather and
  visibility. Present weather shows by name with an icon for its kind (rain, snow, thunder, fog,
  ...), clouds by name (Clear, Few, Scattered, Broken, Overcast) with the sky cover circle of
  weather maps, the wind direction as an arrow with its compass point and degrees (WSW 250°). The parser (`examples/WeatherStation/Metar.cpp`) is a port of
  [weather-tools](https://github.com/larsi-org/weather-tools)' `Metar.kt`, whose
  `doc/metar-values.md` has every rule.
  US stations only: METARs from elsewhere (EDDF, RJTT) have no remarks, so no T group and no sea
  level pressure, and give pressure as QNH (`Q1026`); supporting them means first deciding what
  the pressure channel shows.

Both show the same pages, cycling every 10 seconds per the Display setting (Text Only, Graphs
Only, or Text & Graphs):

- the value list. SensorsStation: each channel's latest value and its age, 8 channels to a page.
  WeatherStation: every value of the newest report on one page, present weather on top, then
  temperatures, pressure, wind, and rain, clouds and visibility, each a label and its value on one
  line, with the report's age once at the bottom;
- the graphs page: 3 history graphs, one channel each. Each graph scales its own y axis, and the
  window gives about one sample per column of the graph's 72: 6 hours for sensors (about 12
  readings an hour), 72 hours for weather (one to three METARs an hour).

## Setup

Nothing is set at build time. Setup happens in two stages, both on a web form, no serial monitor
needed:

1. **Wi-Fi.** On first boot, or whenever none of the up to 3 saved networks connects, the board
   opens its own access point (`CYD-Station-Setup-xxxxxx`) with a captive portal: pick a network,
   enter its password, save.
2. **Station.** Once connected, the config page is at the board's LAN address, shown at the
   bottom of the screen (`Config: <ip>`), for as long as it runs.
   - SensorsStation: the Server Root (`https://larsi.org/api/sensors/` by default), then a
     location from the server's list.
   - WeatherStation: a state on a grid of the 50 states, then one of its stations that reported
     in the last hour. Small automated airports send whole degrees and no sea level pressure;
     the list marks them "whole degrees".

   Then the Display mode, a channel for each of the 3 graphs, US units (°F, inches, mph and
   miles; pressure stays hPa, the unit a METAR reports it in), and Inverse Display (white
   background).

Settings are kept in the board's flash (NVS) across reboots and firmware updates. Each firmware
keeps its own station, so a board flashed with the other firmware and back still has it.

## Hardware

`ESP32-2432S028R`, the single-USB or the 2-USB-port variant. The 2.8" ILI9341 screen (touch is not
used) is driven on the CYD's own wiring: SPI clock and data on GPIO 14/13/12, not the ESP32's
default VSPI pins. No external parts needed.

## Building

1. Arduino IDE (or `arduino-cli`) with the `esp32` board package, board **ESP32 Dev Module**
   (`esp32:esp32:esp32`).
2. Put this repo in your Arduino libraries folder (`~/Arduino/libraries/cyd-station`), and install
   `Adafruit GFX Library`, `Adafruit ILI9341` and `ArduinoJson` from the Library Manager.
3. Open `File > Examples > CydStation > SensorsStation` or `WeatherStation`, compile and flash,
   then set it up as above.

Each firmware is its sketch folder: the `.ino` creates its source and hands it to
`CydStation::begin()`, and the source's files sit next to it (WeatherStation's also the METAR
parser and the icons), compiled with the sketch. The library is the shared part only. Most of the
flash (about 91% of the 1.25 MB app partition) is
what both share: Wi-Fi, TLS with the CA bundle, the HTTP client, the config page's web server,
Adafruit GFX and ArduinoJson. The weather part adds about 2% to WeatherStation.

HTTPS certificates are checked against a small curated CA bundle (`src/CertBundle.h`), not
skipped; larsi.org's and aviationweather.gov's both chain to one of its roots. See that file's
header comment for where it comes from.

Theme colors come from `src/color565.h`, the web-safe palette shared with `cyd-chess`
([larsi.org/graphics/colors/](https://larsi.org/graphics/colors/) is the source). Copy the latest
version from there rather than editing the local copy.

The METAR parser has a desktop test with the vectors of weather-tools' `MetarTest.kt`:

```
cd examples/WeatherStation
g++ -std=c++17 -Wall -I. test/metar_test.cpp Metar.cpp -o /tmp/metar_test && /tmp/metar_test
```

Pictures of the screen come from `tools/render/render.sh`: it compiles the firmwares' own drawing
and fetch code for the desktop, with the display as a 240 x 320 image and the network through
`curl`, and writes each page as a PNG, pixel for pixel what the board shows, with live data:

```
tools/render/render.sh weather KSFO dark Temperature Pressure "Wind Speed" /tmp/cyd
tools/render/render.sh sensors batcave inverse Temperature "Relative Humidity" Pressure /tmp/cyd
```

The three names are the graphs (the first channel with that label). It needs g++, curl and Python
with Pillow besides the Arduino setup above; the script's header has the details.

## Writing a source

A source implements `CydSource` (`src/CydSource.h`): its own NVS settings, its part of the config
page, and three fetches that fill `CydData` (the channel list, the latest values, the graph
samples). It draws nothing but, if it wants, a small icon next to a value (`drawValueIcon()`);
`valueLayout()` puts its value list on one page in its own order. `CydSensorsSource` and
`CydWeatherSource` are the two examples.

A new source needs no change to the library: copy an example folder, rename the sketch, and
replace its source files with your own class that implements `CydSource` (include
`<CydSource.h>`; `<CydHttp.h>`, `<CydPortal.h>` and `<color565.h>` are there for its requests,
config page and colors). Arduino compiles the `.cpp` files next to the `.ino`, so the source
needs nothing else.

## License

MIT - see [LICENSE](LICENSE).

The present weather icons in `examples/WeatherStation/WeatherIcons.h` are from
[Font Awesome Free](https://fontawesome.com) 7.3.0 by Fonticons, Inc., licensed
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), rasterized to 16 x 16 bitmaps by
`examples/WeatherStation/tools/make_weather_icons.py`.
