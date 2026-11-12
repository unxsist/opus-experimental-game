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
