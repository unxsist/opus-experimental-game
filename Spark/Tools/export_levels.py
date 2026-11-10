#!/usr/bin/env python3
"""Writes Tools/out/LevelNN.txt (plain text, for -levelfile=) from every compiled-in level."""
import glob, os
here = os.path.dirname(os.path.abspath(__file__))
os.makedirs(os.path.join(here, "out"), exist_ok=True)
for path in sorted(glob.glob(os.path.join(here, "..", "Source", "Spark", "Private", "Levels", "Level*.inl"))):
    s = open(path).read()
    body = s[s.index('R"LEVEL(\n') + 9:s.rindex(')LEVEL"')]
    open(os.path.join(here, "out", os.path.basename(path).replace(".inl", ".txt")), "w").write(body)
