#!/usr/bin/env python3
"""Level 03 placeholder (replaced by the real tower)."""
from levelkit import Grid

g = Grid(40, 16)
g.fill(0, 0, 39, 3)
g.put(4, 4, "S")
g.put(30, 4, "E")
g.write(3, "level3_gen.py")
