#!/usr/bin/env bash
# Gives a captured run its sound: renders the run's sound script with the game's DSP and muxes it in.
# Usage: Tools/Audio/replay.sh <audio.txt> <capture.mp4> <out.mp4>
set -euo pipefail
cd "$(dirname "$0")/../.."
script="$1"; video="$2"; out="$3"
work="${TMPDIR:-/tmp}/spark-replay"
mkdir -p "$work"
g++ -std=c++20 -O2 -include algorithm Tools/Audio/replay.cpp -o "$work/replay"
seconds=$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$video")
"$work/replay" "$script" "$work/run.wav" "$seconds"
ffmpeg -y -loglevel error -i "$video" -i "$work/run.wav" -c:v copy -c:a aac -b:a 256k -shortest "$out"
echo "wrote $out"
