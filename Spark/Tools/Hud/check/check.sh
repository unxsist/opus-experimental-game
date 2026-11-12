#!/bin/bash
# Checks the Slate widgets without the engine (for a machine without Unreal).
#   check.sh            syntax and type check of SSparkHud.cpp and SSparkMenu.cpp against the stub engine headers in stub/
#                       (with -Wshadow-all: MSVC treats a local that hides a member as an error in this project)
#   check.sh run        also builds and runs menu_run.cpp: the menu driven by keyboard, gamepad and mouse, the -tour walk,
#                       other screen shapes and a storm of random input, under the address and undefined-behavior sanitizers
# The stubs only know what these widgets use: a clean run says the code is consistent with itself and with
# SparkPaint.h, SparkFlow.h and SparkProfile.h, not that every engine call has the right signature.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$HERE/../../../Source/Spark"
FLAGS="-std=c++20 -I$HERE/stub -I$SRC/Public -I$SRC/Private"
for FILE in SSparkHud.cpp SSparkMenu.cpp; do
  clang++ $FLAGS -fsyntax-only -Wall -Wextra -Wshadow-all -Wno-unused-parameter "$SRC/Private/$FILE"
done
echo "syntax: clean"
if [ "$1" = "run" ]; then
  OUT="$(mktemp -d)"
  clang++ $FLAGS -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -Wno-everything "$HERE/menu_run.cpp" -o "$OUT/menu_run"
  ASAN_OPTIONS=detect_leaks=0 "$OUT/menu_run"
  rm -rf "$OUT"
fi
#   check.sh picture <out.png> <screen> <w> <h> [key=value ...]
#                       the real paint code as a picture: menu_dump.cpp paints one frame through the stub engine, which
#                       records the draw calls; replay.html redraws them in headless Chromium with the engine's fonts
#                       (Roboto-*.ttf next to replay.html). Screens and keys: see the top of menu_dump.cpp.
if [ "$1" = "picture" ]; then
  PNG="$(realpath "$2")"; SCREEN="$3"; W="${4:-1920}"; H="${5:-1080}"; shift 5 || true
  OUT="$(mktemp -d)"
  clang++ $FLAGS -O2 -Wno-everything "$HERE/menu_dump.cpp" -o "$OUT/menu_dump"
  "$OUT/menu_dump" "$HERE/frame.js" "$SCREEN" "$W" "$H" "$@"
  chromium --headless=new --no-sandbox --disable-gpu --hide-scrollbars --allow-file-access-from-files --window-size="$W,$H" \
    --virtual-time-budget=20000 --screenshot="$PNG" "file://$HERE/replay.html?frame=frame.js" >/dev/null 2>&1
  rm -rf "$OUT" "$HERE/frame.js"
  echo "$PNG"
fi
