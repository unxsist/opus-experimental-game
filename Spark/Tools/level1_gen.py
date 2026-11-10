#!/usr/bin/env python3
"""Draws Level 01, "The Waking": the robot wakes with a gun in a machine that wants it gone.
Mites and swarms, a wall to blow open, the scatter gun, a first arena, a grapple climb, the lance,
a storm corridor with a brute, a crumbling bridge and a big second arena.
Writes Source/Spark/Private/Levels/Level01.inl (and Tools/out/Level01.txt)."""
from levelkit import Grid

W, H = 300, 36
g = Grid(W, H)
F = 4                                # stand on y = 4
g.fill(0, 0, W - 1, F - 1)
g.fill(0, F, 1, H - 1)

# --- A. Waking: two mites come rolling ----------------------------------------------------------
g.put(4, F, "S")
g.motes(8, 12, F + 1)
g.put(15, F, "m")
g.put(20, F, "m")

# --- B. A swarm, then a patched wall with barrels in front of it: blow it open --------------------
g.put(29, F + 4, "z")
g.put(36, F, "&")
g.put(37, F, "m")
g.put(39, F, "&")
g.fill(41, F, 42, F + 4, "+")
g.fill(41, F + 5, 42, F + 12)
g.put(46, F + 1, "J")               # the scatter gun
g.put(49, F, "C")

# --- C. Gaps under fire: sentries over the pits, a turret on the far side ---------------------------
g.fill(53, 0, 57, F - 1, " ")
g.put(55, F + 4, "v")
g.motes(53, 57, F + 2, 2)
g.fill(66, 0, 72, F - 1, " ")
g.put(68, F + 3, "v")
g.put(71, F + 3, "v")
g.put(60, F + 4, "w")               # hunters come across the gaps
g.put(62, F + 6, "w")
g.put(78, F, "t")
g.put(82, F, "C")

# --- D. The first arena: the gates slam, three waves come out of the hatches -------------------------
AX0, AX1 = 86, 118
g.col(AX0, F, F + 6, "{")
g.fill(AX0, F + 7, AX0, F + 14)
g.col(AX1, F, F + 6, "{")
g.fill(AX1, F + 7, AX1, F + 14)
g.fill(AX0, F + 13, AX1, F + 14)    # a roof, so nothing leaves
g.put(93, F + 9, "N")
g.put(111, F + 9, "N")
g.row(98, 106, F + 3, "-")
g.put(95, F, "&")
g.put(109, F, "&")
g.put(102, F + 4, "&")
g.put(122, F, "C")

# --- E. The climb: tether to the cliff, kick up it, with bombers closing in ------------------------
T = F + 10                          # the high ground
g.fill(134, F, 215, T - 1)
g.put(125, F, "m")
g.put(130, F, "m")
g.put(128, F, "r")                  # autopilot: grapple up and forward here
g.col(133, F + 3, T, "k")
g.put(141, T + 4, "M")
g.put(148, T + 3, "M")
g.put(145, T + 5, "z")
g.put(152, T + 1, "I")              # the lance
g.put(155, T, "C")

# --- F. The storm corridor: a turret that fills the air, cover to hide behind, a brute to end it ----
g.fill(162, T, 162, T + 1)
g.put(170, T, "T")
g.fill(178, T, 178, T + 1)
g.put(184, T, "&")
g.put(190, T, "X")
g.put(196, T, "&")
g.put(203, T + 1, "h")
g.put(206, T, "C")

# --- G. Down again, fast: a brittle bridge over the dark, a swarm on your back ----------------------
g.fill(222, 0, 236, F - 1, " ")
g.row(222, 236, F - 1, "~")
g.put(226, F + 5, "z")
g.put(232, F + 5, "z")
g.put(238, F + 5, "M")
g.put(240, F, "C")

# --- H. The second arena: bigger, meaner ---------------------------------------------------------------
BX0, BX1 = 244, 284
g.col(BX0, F, F + 6, "{")
g.fill(BX0, F + 7, BX0, F + 15)
g.col(BX1, F, F + 6, "{")
g.fill(BX1, F + 7, BX1, F + 15)
g.fill(BX0, F + 14, BX1, F + 15)
for x in (251, 264, 277):
    g.put(x, F + 10, "N")
g.row(254, 260, F + 3, "-")
g.row(268, 274, F + 3, "-")
for x in (250, 263, 265, 278):
    g.put(x, F, "&")
g.put(257, F + 4, "&")
g.put(271, F + 4, "&")

# --- I. Out ------------------------------------------------------------------------------------------
g.put(288, F + 1, "h")
g.put(293, F, "E")
g.fill(W - 2, F, W - 1, H - 1)

rows = g.write(1, "level1_gen.py")
DIRECTIVES = [
    f";arena {AX0 + 1} {AX1 - 1} {F} {F + 12} zzzzzzzzzzzz|mmmmzzzzzzvvvv|MMMMzzzzzzzzmmvvt",
    f";arena {BX0 + 1} {BX1 - 1} {F} {F + 13} zzzzzzzzzzzzzz|mmmmvvvvvMMMM|XzzzzzzzzzMMvvv|TXXzzzzzzzzzMMMM",
]
import os
here = os.path.dirname(os.path.abspath(__file__))
for path, tail in ((os.path.join(here, "..", "Source", "Spark", "Private", "Levels", "Level01.inl"), '\n)LEVEL")\n'),):
    s = open(path).read()
    open(path, "w").write(s.replace(tail, "\n" + "\n".join(DIRECTIVES) + tail))
with open(os.path.join(here, "out", "Level01.txt"), "a") as f:
    f.write("\n".join(DIRECTIVES) + "\n")
print("\n".join(rows))
