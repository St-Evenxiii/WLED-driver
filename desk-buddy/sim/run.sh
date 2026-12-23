#!/bin/sh
# Usage: sim/run.sh PATH_TO_LovyanGFX   (Linux; needs g++). Pictures go in sim/out.
set -e
cd "$(dirname "$0")/.."
mkdir -p sim/out
L="$1/src"; B="${TMPDIR:-/tmp}/buddy-sim"; mkdir -p "$B"
F="-DLGFX_LINUX_FB -DLGFX_USE_V1 -I$L -O1 -w"
[ -f "$B/lib.a" ] || {
  i=0
  for s in "$L"/lgfx/v1/*.cpp "$L"/lgfx/v1/misc/*.cpp "$L"/lgfx/v1/panel/*.cpp "$L"/lgfx/v1/platforms/framebuffer/*.cpp $(find "$L/lgfx/Fonts" -name '*.c' -o -name '*.cpp'); do
    i=$((i+1)); case $s in *.c) gcc $F -c "$s" -o "$B/$i.o";; *) g++ $F -c "$s" -o "$B/$i.o";; esac
  done
  for s in "$L"/lgfx/utility/*.c; do i=$((i+1)); gcc $F -c "$s" -o "$B/$i.o"; done
  ar rcs "$B/lib.a" "$B"/*.o
}
g++ -DLGFX_LINUX_FB -DLGFX_USE_V1 -isystem "$L" -O1 -Wall sim/sim.cpp "$B/lib.a" -lpthread -o "$B/sim"
"$B/sim"
