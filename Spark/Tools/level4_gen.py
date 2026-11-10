#!/usr/bin/env python3
"""Draws Level 04, "The Core": a short walk, a last breath, and the Warden.
Writes Source/Spark/Private/Levels/Level04.inl (and Tools/out/Level04.txt)."""
from levelkit import Grid

W, H = 96, 40
g = Grid(W, H)
F = 4
g.fill(0, 0, W - 1, F - 1)
g.fill(0, F, 1, H - 1)
g.fill(0, F + 24, W - 1, H - 1)     # the roof of the core

# --- The approach: it knows you are coming --------------------------------------------------------
g.put(4, F, "S")
g.motes(8, 16, F + 1)
g.put(13, F + 4, "z")
g.put(19, F, "m")
g.put(22, F, "m")
g.put(25, F + 1, "h")
g.put(27, F, "C")

# --- The chamber ---------------------------------------------------------------------------------
X0, X1 = 31, 81
g.col(X0, F, F + 6, "{")
g.fill(X0, F + 7, X0, F + 23)
g.col(X1, F, F + 6, "{")
g.fill(X1, F + 7, X1, F + 23)
g.row(37, 44, F + 4, "-")           # ledges to fight from
g.row(68, 75, F + 4, "-")
g.row(51, 61, F + 7, "-")
g.put(56, F + 11, "Q")              # the Warden
g.put(40, F + 5, "h")
g.put(72, F + 5, "h")

# --- Out ------------------------------------------------------------------------------------------
g.put(88, F, "E")
g.fill(W - 2, F, W - 1, H - 1)

g.write(4, "level4_gen.py")
print("\n".join(g.rows()[-30:]))
