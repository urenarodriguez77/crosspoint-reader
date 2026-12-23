#!/bin/sh
# Draws the app's screens as pictures: screens.sh <output folder>
set -e
out=${1:?usage: screens.sh <output folder>}
root=$(cd "$(dirname "$0")/../../.." && pwd)
mkdir -p "$out"
${CXX:-c++} -std=c++20 -O1 -Wno-missing-field-initializers \
  -I"$root/ports/t002-worlds/src" -I"$root/lib/WorldCore" -I"$root/lib" -I"$root/lib/EpdFont" -I"$root/lib/Utf8" \
  -I"$root/src/activities/planner" "$root"/ports/t002-worlds/host/screens.cpp "$root"/ports/t002-worlds/src/Canvas.cpp \
  "$root"/ports/t002-worlds/src/Editor.cpp "$root"/ports/t002-worlds/src/WorldApp.cpp "$root"/lib/WorldCore/*.cpp \
  "$root/lib/EpdFont/EpdFont.cpp" "$root/lib/Utf8/Utf8.cpp" -o "$out/screens"
"$out/screens" "$out"
