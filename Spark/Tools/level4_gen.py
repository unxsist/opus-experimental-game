#!/usr/bin/env python3
"""Draws Level 04, THE CLEANROOM: white, silent, guarded. A decontamination corridor of laser
grids, the guard, an airlock that locks behind you, and then the Warden.
Found here: the SWARM halo.
Writes Source/Spark/Private/Levels/Level04.inl (and Tools/out/Level04.txt)."""
from levelkit import Grid

W, H = 210, 40
g = Grid(W, H)
F = 4
g.fill(0, 0, W - 1, F - 1)
g.fill(0, F, 1, H - 1)
g.fill(0, F + 17, W - 1, H - 1)     # the ceiling: this place has one, and it is spotless

# --- A. In: nothing moves. Something is watching --------------------------------------------------
g.put(4, F, "S")
g.motes(8, 16, F + 1, 1)
g.give(34, F, "halo_swarm")         # between the first two laser grids
g.put(23, F, "C")

# --- B. Decontamination: three laser grids (each pair blinks together), sentries in the gaps ---------
g.put(25, F, "W")
g.col(27, F, F + 3, "l")
g.col(30, F, F + 3, "l")
g.put(35, F + 4, "v")
g.put(39, F, "W")
g.col(41, F, F + 3, "l")
g.col(44, F, F + 3, "l")
g.put(46, F + 5, "v")
g.put(47, F, "W")
g.col(49, F, F + 3, "l")
g.col(52, F, F + 3, "l")
g.motes(28, 52, F + 5, 2)
g.put(55, F, "C")
g.off = 4

# --- C. The guard: turrets behind blast screens, hunters over the top --------------------------------
g.fill(56, F, 56, F + 1)
g.put(60, F, "t")
g.put(63, F + 5, "w")
g.put(66, F + 6, "w")
g.fill(68, F, 68, F + 1)
g.put(72, F, "T")
g.put(75, F + 5, "M")
g.put(78, F + 6, "M")
g.fill(80, F, 80, F + 1)
g.put(84, F, "X")
g.put(87, F + 5, "z")
g.put(90, F + 1, "h")
g.put(93, F, "C")

# --- D. The airlock: both doors seal. Everything it has left -----------------------------------------
AX0, AX1 = 97, 133
g.col(AX0, F, F + 6, "{")
g.fill(AX0, F + 7, AX0, F + 16)
g.col(AX1, F, F + 6, "{")
g.fill(AX1, F + 7, AX1, F + 16)
for x in (104, 115, 126):
    g.put(x, F + 10, "N")
g.row(107, 112, F + 3, "-")
g.row(118, 123, F + 3, "-")
for x in (102, 128):
    g.put(x, F, "&")
g.put(115, F, "&")
g.arena(AX0 + 1, AX1 - 1, F, F + 13, ["wwwwwwvvvvvvzzzz", "TTzzzzzzzzzzMMMM", "XXvvvvMMMMzzzzzz"])
g.put(137, F + 1, "h")
g.put(139, F, "C")

# --- E. The chamber ------------------------------------------------------------------------------
X0, X1 = 143, 193
g.col(X0, F, F + 6, "{")
g.fill(X0, F + 7, X0, F + 16)
g.col(X1, F, F + 6, "{")
g.fill(X1, F + 7, X1, F + 16)
g.row(149, 156, F + 4, "-")         # ledges to fight from
g.row(180, 187, F + 4, "-")
g.put(168, F + 8, "Q")              # the Warden
g.put(152, F + 5, "h")
g.put(184, F + 5, "h")

# --- Out ------------------------------------------------------------------------------------------
g.put(199, F, "E")
g.off = 0
g.fill(W - 2, F, W - 1, H - 1)

rows = g.write(4, "level4_gen.py")
print("\n".join(rows[-22:]))
