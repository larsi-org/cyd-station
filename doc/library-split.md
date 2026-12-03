# Plan: cyd-station as a library with two firmwares

Status (2026-11-29): steps 1 and 2 built. The library and both examples compile (SensorsStation
1,198,698 bytes, WeatherStation 1,210,430, of 1,310,720). Both ran on one board and work (tested 2026-11-29); that
board now runs WeatherStation (KROC, carried over from the one-sketch firmware's settings).
The C++ parser passes MetarTest.kt's vectors and matched larsi.org on all 412 hours of 6 stations
(KROC, KLAM, KBLV, KSEA, KDEN, KMIA). The screen header shows the ICAO id; the stored name is not shown yet.
2026-11-30: WeatherStation has larsi.org's 11 channels (0-10: rain 6, gust 7, clouds moved from 6
to 8, present weather 9, visibility 10) and drops specials without SLP (rule 2 below); the parser
matches weather-tools' `Metar.kt` on 4,232 live AWC reports of 15 states, every channel (WeatherStation
1,219,354 bytes, SensorsStation 1,198,830). Flashed on the board (KROC).
2026-12-03: each source moved into its example's folder (`examples/WeatherStation/` holds
`CydWeatherSource`, `Metar`, `WeatherIcons.h`, the parser test and the icon script;
`examples/SensorsStation/` holds `CydSensorsSource`), so `src/` is the shared part only and a new
source needs no library change. The layout below is the plan as first built; the README has the
current one.

Today `cyd-station.ino` is one sketch that shows either larsi.org's weather or sensors section,
picked on the config page. The plan turns the repo into an Arduino library, like `sensor-node`,
with a shared base and two example sketches:

- **SensorsStation**: what the sketch does now for `api/sensors/`, without the section selector.
- **WeatherStation**: reads METARs straight from NOAA's Aviation Weather Center
  (`https://aviationweather.gov/api/data/metar`) instead of larsi.org's `api/weather/`.

Why the weather firmware moves to AWC:

- **Every US station that reports METARs**, not just larsi.org's 304 (New York alone had 35
  reporting in one hour on 2026-11-29). US only for now, see section 4.
- **Fresher.** AWC receives a METAR a median 4 minutes after its observation time. Going through
  larsi.org adds the harvester's hourly run on top of that.
- **No storage decisions.** A display shows the latest values and a 72-hour graph, keeps
  nothing, and so needs only two filters (section 4), not the full hourly rule of
  weather-tools' `AviationWeather.kt`.
- One less hop: the weather firmware no longer depends on larsi.org being up.

The cost is two firmwares instead of one, which is fine: boards are flashed by hand, and each
config page gets simpler.

## 1. Move the repo

From `~/git/cyd-station/` to `~/Arduino/libraries/cyd-station/`, next to `sensor-node`, so the
Arduino IDE and `arduino-cli` find the library and its examples.

- Move it in the same step as the restructure (section 2). The IDE warns about a folder in
  `libraries/` that has no `library.properties`, and a top-level `cyd-station.ino` is not a
  valid library layout.
- `mv ~/git/cyd-station ~/Arduino/libraries/cyd-station`. The git remote
  (`git@github.com:larsi-org/cyd-station.git`, branch `main`) stays as it is.
- Delete `build/` before the move. It is gitignored output of the old sketch.
- Update the places that name the old path:
  - larsi.org `CLAUDE.md`: the repo list.
  - larsi.org `graphics/CLAUDE.md`: `color565.h` is copied into `~/git/cyd-station`.
  - Claude's own notes.

## 2. Library layout

```
library.properties          name=CydStation, architectures=esp32,
                            depends=Adafruit GFX Library, Adafruit ILI9341, ArduinoJson
src/
  CydStation.h/.cpp         setup and loop driver: Wi-Fi, time sync, refresh and page timers
  CydDisplay.h/.cpp         drawStatus, drawSensors, drawGraphs, colors, Fahrenheit, graph binning
  CydConfig.h/.cpp          NVS settings (as now, minus section)
  CydPortal.h/.cpp          AP portal and the always-on config page; source-specific fields
                            come from the source (below)
  CydSource.h               the data source interface
  CydSensorsSource.h/.cpp   larsi.org api/sensors/ (today's fetch code)
  CydWeatherSource.h/.cpp   AWC METARs
  Metar.h/.cpp              METAR parser, a port of weather-tools' Metar.kt
  CertBundle.h, color565.h  unchanged; still copied byte for byte from their sources
examples/
  SensorsStation/SensorsStation.ino
  WeatherStation/WeatherStation.ino
```

Each example stays a few lines: pick a source and call the library. Both source files live in
`src/`. Arduino builds a library into an archive, so a firmware links only the source it uses.

### The source interface

What the base needs from a source, which is what the sketch already does in three places
(`fetchStationMetadata`, `fetchLatestReadings`, `fetchGraphData`):

```cpp
struct CydChannel { int id; String property; String unit; };

class CydSource {
public:
  virtual bool channels(CydChannel *out, int max, int &count) = 0;    // channel list, labels, units
  virtual bool latest(void (*onValue)(int channel, float value, unsigned long epoch)) = 0;
  virtual bool history(unsigned long since, void (*onSample)(int channel, float value, unsigned long epoch)) = 0;
  virtual unsigned long graphWindowSeconds() const = 0;               // 6 h sensors, 72 h weather
  virtual String stationLabel() const = 0;                            // shown in the header
  // Config page: the source's own form fields, their validation on save, and NVS keys.
};
```

The graph binning (`GraphColumn`, average plus min-max ribbon per column) stays in the base. It
already handles several samples per column, which the weather graph needs for stations that
report every 30 minutes.

## 3. SensorsStation

Today's code with the section fixed to `sensors`:

- The Server Root (`https://larsi.org/api/` by default), Refresh Stations from `api/sensors/locations`,
  the station dropdown and the Graph 1-3 channel dropdowns stay as they are.
- The Section dropdown goes away.
- The NVS keys stay, so a board already configured for sensors keeps its settings after
  flashing SensorsStation. The stored `section` key is ignored.

Done when it behaves exactly as the current sketch does for a sensors board: same screens, same
config page minus the section, settings survive the reflash.

## 4. WeatherStation

### Fetching

- One request per refresh (every 5 minutes, as now):
  `GET /api/data/metar?ids=KROC&format=raw&hours=73`. It covers both the latest values and the
  72-hour graph: about 100 reports, about 10 KB for KROC, far below AWC's 400-report limit.
  `format=raw` sends one METAR per line, starting with `METAR` or `SPECI`, so it streams through
  the existing line reader. `format=json` would be about 54 KB.
- AWC's rate limit is 100 requests a minute; one every 5 minutes is nothing.
- **User-Agent**: AWC asks clients to send their own. Use `cyd-station/1.0`.
- **HTTP 204** means AWC has no METAR from the station in that time. Show
  "No METAR from KROC in 72 h", not an error.
- **TLS**: aviationweather.gov chains to DigiCert Global Root G2, already in `CertBundle.h`.
- **Time**: a raw METAR has only `ddhhmmZ`. Take the year and month from the NTP clock. If `dd`
  is later than today's day of the month, the report is from the previous month.

### Which reports are drawn

1. **Drop SPECIs.** They are special reports on a change in the weather, not the routine
   observation. In KROC's last 72 hours, 30 of 102 reports were SPECIs.
2. **Within one clock hour, drop METARs without a sea level pressure (`SLPddd`) when the hour has
   one with it.** The routine METAR carries it, a special does not, and NOAA labels many specials
   routine (added 2026-11-30, as in weather-tools' `Metar.hourly`).
3. **Within one clock hour, drop METARs without a T group when the hour has one with it.** Some
   stations, mostly military fields (KBLV, KCVS, KLRF, ...), send an extra METAR a few minutes
   after the routine one that has no T group, so it carries only whole degrees. Example, KBLV
   2025-01-05: 13:55 `... T10361049` (-3.6 C) then 13:57 without it (-4 C).

Everything else is drawn, including the :15 and :35 METARs of 20-minute stations (KLAM, KPNA,
and many small airports). "Latest values" means the newest report left
after these filters. weather-tools' `doc/hourly-metars.md` has the measurements behind
the rules.

### Parsing

Port `Metar.kt` (`weather-tools/src/main/kotlin/org/larsi/util/Metar.kt`) to C++ line for line,
including `hasTGroup`. Its channels match larsi.org's `api/weather/sensors`, so labels and units
are a fixed table in the source:

| Channel | Property | Unit |
|---|---|---|
| 0 | Temperature | C |
| 1 | Dew Point Temperature | C |
| 2 | Relative Humidity | % |
| 3 | Pressure | hPa |
| 4 | Wind Direction | deg |
| 5 | Wind Speed | m/s |
| 6 | Rain Fall | mm |
| 7 | Wind Gust | m/s |
| 8 | Clouds | 10th |
| 9 | Present Weather | WMO 4677 |
| 10 | Visibility | km |

Present weather shows its name on the value list (`Metar::weatherName`) and is not a graph
choice; a gust or present weather the newest METAR does not carry shows "None".

Check the port against the test vectors in weather-tools' `MetarTest.kt` and this one:

```
METAR KROC 110554Z 24005KT 10SM FEW070 04/03 A2996 RMK AO2 SLP149 T00390028 10122 20039 50001 $
-> 0: 3.9, 1: 2.8, 2: 93, 3: 1014.9, 4: 240, 5: 2.6, 6: 0.0, 8: 2, 10: 16.09
```

### US stations only

US METARs carry what the 11 channels need (SLP, wind in knots, the T group at the larger
stations), and their values can be checked against larsi.org's 304 stations (step 3).

Stations outside the US are left for later. They look different (EDDF, RJTT on 2026-11-29):

```
METAR EDDF 291750Z AUTO 10004KT CAVOK 02/M02 Q1026 TEMPO 4500 -RASN
METAR RJTT 291800Z 30006KT 9999 FEW045 07/M04 Q1025 NOSIG
```

They report every 30 minutes, have no `RMK` section (no T group, no SLP) and give pressure as
QNH (`Q1026`). Supporting them means deciding what channel 3 shows without SLP.

**Small US airports have no tenths either.** Of New York's 35 reporting stations in one hour,
23 (the larger ASOS airports: KROC, KBUF, KALB, ...) sent the T group and SLP. The other 12 (small
automated airports: KSDC, KOLE, KVGC, ...) sent whole degrees only and no SLP, several of them
every 20 minutes:

```
METAR KSDC 291855Z AUTO 17005KT 10SM OVC110 11/03 A2990 RMK AO2
```

They stay in the station list, marked (below). On the screen their temperature graph is stepped
and the pressure channel has no value.

### Config page: state grid and station list

The board fetches everything; AWC sends no CORS headers, so the browser cannot call AWC itself.

1. **State grid.** An 11 x 8 grid of state buttons, the 50 states and DC, at the positions of
   larsi.org's `data/us-cartogram-grid.csv` (the grid `graphics/earth-and-sky/states-visited/grid.php`
   draws). Compiled into the firmware as a table of 51 entries (state code, row, column), drawn as
   a plain HTML/CSS grid, no D3.
2. **Station list.** Clicking a state makes the board fetch
   `GET /api/data/metar?ids=@NY&format=raw&hours=2`: every station in the state that reported in
   the last 2 hours (35 stations, about 4 KB, for New York in 1 hour). A station that has stopped
   reporting (like KPBI since 2026-07) never shows up. Then
   `GET /api/data/stationinfo?ids=KROC,KBUF,...&format=json` for the names (`site`): `stationinfo`
   does not take `@NY` (it answers HTTP 204). Shown as a dropdown sorted by name, like
   SensorsStation's station list.
3. **The whole-degrees mark.** A station none of whose fetched METARs has a T group is listed as
   "Williamson-Sodus Arpt (whole degrees)". The board already has the METARs, so this costs no
   request.

Stored on save: the ICAO id (uppercase), the state, and the name, shown in the screen's header.
A board configured on larsi.org's weather section has a lowercase prefix (`kroc`); WeatherStation
uppercases it on load, so that board keeps its station after the reflash. The config page then
opens on that station's state.

- The Graph 1-3 dropdowns list the fixed channels 0-10 but 9 (present weather).
- No Server Root, no free-text id field.
- No touch screen: the selector lives only on the config page. A touch grid on the CYD itself would
  need a touch driver in a firmware already near its flash limit.

## 5. Steps

Each step is one commit, compiled and flashed before the next.

1. **Move and restructure** (sections 1 and 2) with SensorsStation only, and no change in
   behavior. Compile with `arduino-cli`. The app partition is 1,310,720 bytes and the current
   sketch builds to 1,202,224 (92%); record SensorsStation's size.
2. **WeatherStation** with the C++ parser. Watch the size against the same partition.
3. **Check the weather values** against larsi.org: dump the parsed 72 hours over Serial and
   compare with `https://larsi.org/api/weather/data?prefix=kroc&since=<epoch>` for a station
   larsi.org has. For hours larsi.org filled from AWC (the recent days after NOAA's archive ends)
   epochs and values match exactly, since both run the same parser on the same METARs. Older
   hours come from NOAA's quality-checked archive and may differ a little.
4. **Docs.** Update the README for the library and its two examples. Update larsi.org's
   `make/cyd-station/` page: it says the station uses "no cloud weather API", which stops being
   true. Update `make/cyd/` where it describes the sketch.

larsi.org's `api/weather/` endpoints stay. The website uses them, and SensorsStation could still
be pointed at any server that serves the same endpoints.

## Open questions

1. **Which boards get which firmware.** For now: one board, WeatherStation.
2. **Later: stations outside the US**, once channel 3 without SLP is decided (empty, or a
   separate altimeter/QNH channel).
