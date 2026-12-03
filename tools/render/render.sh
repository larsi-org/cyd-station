#!/bin/bash
# render.sh
# MIT License
# https://opensource.org/licenses/MIT
# Copyright (c) 2026, Lars Schumann
#
# Renders a station's screen pages as 240 x 320 PNGs with the firmwares' own drawing and fetch code
# compiled for the desktop (render.cpp), live data included:
#   tools/render/render.sh weather KSFO dark Temperature Pressure "Wind Speed" /tmp/cyd
#   tools/render/render.sh sensors batcave inverse Temperature "Relative Humidity" Pressure /tmp/cyd
# writes <out dir>/<station>-<page>.png, one per page of the "Text & Graphs" display mode.
#
# Needs g++, curl, python3 with Pillow, and what the Arduino build uses: the esp32 board package
# (its core's String, Print and Stream are compiled in; ESP32_CORE overrides where it is found) and
# Adafruit GFX Library and ArduinoJson next to this library. Builds into tools/render/build/.
set -euo pipefail
if [ $# -ne 7 ]; then
  echo "usage: $0 weather|sensors <station> dark|inverse <graph 1> <graph 2> <graph 3> <out dir>" >&2
  exit 2
fi
kind=$1 station=$2 theme=$3 out=$7
case $kind in weather|sensors) ;; *) echo "weather or sensors, not $kind" >&2; exit 2 ;; esac
case $theme in dark) inverse=0 ;; inverse) inverse=1 ;; *) echo "dark or inverse, not $theme" >&2; exit 2 ;; esac

here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
libs=$(cd "$repo/.." && pwd)
core=${ESP32_CORE:-$(ls -d "$HOME"/.arduino15/packages/esp32/hardware/esp32/*/cores/esp32 2>/dev/null | sort -V | tail -1)}
[ -d "$core" ] || { echo "no esp32 core found; set ESP32_CORE" >&2; exit 1; }
build=$here/build
mkdir -p "$build/core" "$build/obj" "$out"

# The core's String, Print and Stream as they are (not copied into this repo: LGPL).
for f in WString.h WString.cpp Print.h Print.cpp Printable.h Stream.h Stream.cpp stdlib_noniso.h stdlib_noniso.c pgmspace.h; do
  cp "$core/$f" "$build/core/"
done
flags=(-std=gnu++17 -w -DARDUINO=10607 -DESP32 -I"$here/shim" -I"$build/core" -I"$repo/src"
       -I"$libs/Adafruit_GFX_Library" -I"$libs/ArduinoJson/src")
for f in "$build/core/WString.cpp" "$build/core/Print.cpp" "$build/core/Stream.cpp" \
         "$libs/Adafruit_GFX_Library/Adafruit_GFX.cpp" "$repo/src/CydData.cpp" "$repo/src/CydHttp.cpp"; do
  g++ "${flags[@]}" -c "$f" -o "$build/obj/$(basename "$f").o"
done
gcc -w -I"$here/shim" -I"$build/core" -c "$build/core/stdlib_noniso.c" -o "$build/obj/stdlib_noniso.o"
gcc -w -c "$here/shim/itoa.c" -o "$build/obj/itoa.o"

if [ "$kind" = weather ]; then
  sketch=$repo/examples/WeatherStation
  g++ "${flags[@]}" -I"$sketch" -DRENDER_WEATHER "$here/render.cpp" "$sketch/CydWeatherSource.cpp" \
    "$sketch/Metar.cpp" "$build"/obj/*.o -o "$build/render-weather"
else
  sketch=$repo/examples/SensorsStation
  g++ "${flags[@]}" -I"$sketch" "$here/render.cpp" "$sketch/CydSensorsSource.cpp" "$build"/obj/*.o \
    -o "$build/render-sensors"
fi

"$build/render-$kind" "$station" "$inverse" "$4" "$5" "$6" "$build/$station" >/dev/null
python3 - "$build" "$station" "$out" <<'PY'
import glob, os, sys
from PIL import Image
build, station, out = sys.argv[1:]
for ppm in sorted(glob.glob(os.path.join(build, station + '-*.ppm'))):
    png = os.path.join(out, os.path.basename(ppm)[:-4] + '.png')
    Image.open(ppm).save(png, optimize=True)
    os.remove(ppm)
    print(png)
PY
