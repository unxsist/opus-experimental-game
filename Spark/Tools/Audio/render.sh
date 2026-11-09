#!/usr/bin/env bash
# Builds the offline renderer, renders the WAVs and prints the measurements.
# Usage: Tools/Audio/render.sh [out_dir]   (default /tmp/spark-audio)
set -euo pipefail
cd "$(dirname "$0")/../.."
out="${1:-/tmp/spark-audio}"
mkdir -p "$out"
g++ -std=c++20 -O2 -Wall -Wextra -Wshadow -Wconversion -Wdouble-promotion -include algorithm Tools/Audio/render.cpp -o "$out/render" 2>&1 | grep -B2 -A6 "SparkAudioDsp.h" || true
"$out/render" "$out"
uv run -q --with numpy --with scipy --with matplotlib Tools/Audio/analyze.py "$out"
