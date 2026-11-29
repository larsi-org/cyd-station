# Plan: cyd-station as a library with two firmwares

Status: planned, nothing built yet (2026-11-29).

Today `cyd-station.ino` is one sketch that shows either larsi.org's weather or sensors section,
picked on the config page. The plan turns the repo into an Arduino library, like `sensor-node`,
with a shared base and two example sketches:

- **SensorsStation**: what the sketch does now for `api/sensors/`, without the section selector.
- **WeatherStation**: reads METARs straight from NOAA's Aviation Weather Center
  (`https://aviationweather.gov/api/data/metar`) instead of larsi.org's `api/weather/`.

Why the weather firmware moves to AWC:

- **Any METAR station**, not just larsi.org's 304 US stations.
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
2. **Within one clock hour, drop METARs without a T group when the hour has one with it.** Some
   stations, mostly military fields (KBLV, KCVS, KLRF, ...), send an extra METAR a few minutes
   after the routine one that has no T group, so it carries only whole degrees. Example, KBLV
   2025-01-05: 13:55 `... T10361049` (-3.6 C) then 13:57 without it (-4 C).

Everything else is drawn: the :15 and :35 METARs of 20-minute stations (KLAM, KPNA, ...), and the
half-hourly METARs of most stations outside the US. "Latest values" means the newest report left
after these two filters. weather-tools' `doc/awc-hourly-metars.md` has the measurements behind
both rules.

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
| 6 | Clouds | 10th |

Check the port against the test vectors in weather-tools' `MetarTest.kt` and this one:

```
METAR KROC 110554Z 24005KT 10SM FEW070 04/03 A2996 RMK AO2 SLP149 T00390028 10122 20039 50001 $
-> 0: 3.9, 1: 2.8, 2: 93, 3: 1014.9, 4: 240, 5: 2.6, 6: 2
```

### Stations outside the US

They look different (EDDF, RJTT on 2026-11-29):

```
METAR EDDF 291750Z AUTO 10004KT CAVOK 02/M02 Q1026 TEMPO 4500 -RASN
METAR RJTT 291800Z 30006KT 9999 FEW045 07/M04 Q1025 NOSIG
```

- Every 30 minutes, at :20 and :50 or :00 and :30.
- No `RMK` section, so no T group (whole degrees only, a stepped graph) and no `SLP`.
- Pressure is QNH (`Q1026`, hPa) instead of the US altimeter setting (`A2989`, inches of mercury).
- `CAVOK` and `NSC` already parse as clear (0).

The parser as ported leaves channel 3 empty for these stations. See open question 1.

### Config page

- An ICAO id text field instead of the station dropdown: there are thousands of METAR stations,
  too many for a list.
- On save, check the id with
  `GET /api/data/stationinfo?ids=KROC&format=json`. An empty answer means an unknown id, so the
  form is shown again with an error. The answer's `site` ("Rochester Intl Arpt") and `country`
  are stored as the label shown in the header.
- Store the id uppercase. A board configured on larsi.org's weather section has a lowercase
  prefix (`kroc`); WeatherStation uppercases it on load, so that board keeps its station after
  the reflash.
- The Graph 1-3 dropdowns list the fixed channels 0-6.
- No Server Root.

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

1. **Pressure without SLP.** Leave channel 3 empty for stations that report no SLP (as the
   larsi.org series does), or add a channel 7 "Altimeter (QNH)" in hPa from `Q1026` or `A2989`
   (inches of mercury times 33.8639)? A separate channel keeps channel 3's meaning the same
   everywhere.
2. **Flash size.** WeatherStation needs ArduinoJson only to read `stationinfo`'s `site` and
   `country`. If the build is too big, a plain string search for those two fields can replace it.
3. **Which boards get which firmware.**
