#!/usr/bin/env python3
"""Draws Level 01 on a grid and writes it as text to Source/Spark/Private/Levels/Level01.inl.

Coordinates: x to the right, y up from the bottom row. Legend in SparkLevel.h.
Jump reach: about 2 cells up, 4-5 cells across; a dash adds about 4 cells.
"""
import os

W, H = 330, 30
g = [[" "] * W for _ in range(H)]


OFF = 0  # horizontal offset applied to everything drawn (set per section)


def put(x, y, ch):
    x += OFF
    if 0 <= x < W and 0 <= y < H:
        g[y][x] = ch


def fill(x0, y0, x1, y1, ch="#"):
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            put(x, y, ch)


def row(x0, x1, y, ch):
    fill(x0, y, x1, y, ch)


def col(x, y0, y1, ch):
    fill(x, y0, x, y1, ch)


def motes(x0, x1, y, step=2):
    for x in range(x0, x1 + 1, step):
        put(x, y, "o")


F = 4  # floor: rows 0..3 are solid, you stand on y = 4

# --- 1. Waking up: a flat walk, steps, the first checkpoint -------------------------------
fill(0, 0, 37, F - 1)
fill(0, F, 1, H - 1)                # left wall
put(4, F, "S")
motes(9, 15, F + 1)
fill(18, F, 21, F)                  # step up 1
fill(22, F, 25, F + 1)              # step up 2
motes(19, 25, F + 4, 3)
put(30, F, "C")
motes(32, 36, F + 1)

# --- 2. First gaps -----------------------------------------------------------------------
fill(42, 0, 52, F - 1)              # gap 38..41 (4 wide)
motes(38, 41, F + 3, 1)
row(45, 47, F, "^")                 # spikes on the island: jump them
motes(45, 47, F + 3, 1)
# a long gap with a dash crystal in the middle (53..61, 9 wide)
put(57, F + 3, "*")
col(56, F + 1, F + 5, "d")          # autopilot: dash when it gets here
fill(62, 0, 80, F - 1)
motes(54, 60, F + 4, 3)
put(66, F, "C")

# --- 3. The two colors: light bridges ------------------------------------------------------
row(81, 86, F - 1, "B")             # cyan bridge: solid while you are cyan
motes(82, 86, F + 1)
fill(87, 0, 91, F - 1)
put(89, F, "x")                     # autopilot: turn amber
row(92, 97, F - 1, "A")             # amber bridge
motes(93, 97, F + 1)
fill(98, 0, 112, F - 1)

# --- 4. Light barriers ---------------------------------------------------------------------
fill(98, F + 5, 112, H - 1)         # a low ceiling makes the barriers a real gate
col(102, F, F + 4, "a")             # amber barrier: you are amber, pass
put(104, F, "x")                    # turn cyan
col(107, F, F + 4, "b")             # cyan barrier
put(110, F, "C")

# --- 5. The piston hall: time your run under three hammers -------------------------------------
fill(113, 0, 138, F - 1)
fill(113, F + 9, 138, H - 1)        # the hall's roof, where the pistons hang
for px in (118, 124, 130):
    put(px, F + 3, "P")             # heads rest at F+3..F+4 and slam to the floor
motes(120, 122, F + 1, 1)
motes(126, 128, F + 1, 1)
put(135, F, "C")

# --- 6. Catwalks over the pit, then the long climb -----------------------------------------------
row(141, 144, F - 1, "-")
row(147, 150, F, "-")
row(153, 156, F + 1, "-")
motes(142, 155, F + 3, 3)
OX = 46                             # everything below was drawn for the old layout; shift it right

OFF = OX
# --- 7. The shaft: kick up the wall ----------------------------------------------------------------
fill(113, 0, 150, F - 1)
fill(121, F, 150, F + 5)            # a sheer face, six high
col(120, F + 1, F + 6, "k")         # autopilot: wall-kick here
put(118, F + 3, "o")
put(118, F + 6, "o")
put(117, F + 9, "o")
put(126, F + 6, "C")
T = F + 6                           # the high walkway: stand on y = T

# --- 6. Over the void: switch color in the air, land on the other light --------------------------
put(148, T, "C")                    # a place to return to: the void takes practice
row(151, 154, T - 1, "B")           # cyan (you arrive cyan)
col(156, T, T + 3, "x")             # in the air: turn amber
row(157, 163, T - 1, "A")
motes(152, 162, T + 1, 2)
put(168, T + 2, "*")                # a long jump: dash through the crystal
col(167, T, T + 4, "d")
row(170, 176, T - 1, "A")
motes(165, 169, T + 3, 2)
col(178, T, T + 3, "x")             # in the air: turn cyan
row(179, 185, T - 1, "B")
motes(180, 184, T + 1, 2)
put(189, T + 3, "*")                # dash up to the far ledge
col(188, T + 1, T + 5, "u")
fill(192, 0, 215, T + 1)
put(196, T + 2, "C")

# --- 7. The gate -------------------------------------------------------------------------------
fill(199, T + 7, 213, H - 1)
col(202, T + 2, T + 6, "b")
put(204, T + 2, "x")
col(207, T + 2, T + 6, "a")
motes(208, 212, T + 3, 2)
fill(216, 0, W - 1 - OX, T + 1)
put(222, T + 2, "C")
# --- 9. The foundry: spikes, a dash, and two hammers before the door ---------------------------------
row(226, 233, T + 2, "^")
col(229, T + 3, T + 7, "d")
put(230, T + 4, "*")
motes(226, 232, T + 6, 3)
put(240, T + 5, "P")
put(245, T + 5, "P")
motes(242, 243, T + 3, 1)
put(258, T + 2, "E")
fill(W - 2 - OX, T + 2, W - 1 - OX, H - 1)

# --- Company: enemies and traps along the way (final coordinates) -----------------------------
OFF = 0
put(7, F + 1, "5")                  # hint: dash through enemies
put(12, F, "m")                     # the first mite
put(57, F + 3, "v")                 # a sentry over the long gap, where the crystal was: dash through it
put(68, F, "O")                     # a saw sweeping the floor
row(69, 74, F, "=")
put(141, F, "m")
put(177, T, "m")                    # the high walkway
put(182, T, "O")
row(183, 187, T, "=")
put(256, T + 3, "8")                # hint: your own color cannot hurt you
put(262, T + 2, "t")                # a turret guards the foundry

rows = ["".join(r).rstrip() for r in reversed(g)]
out = os.path.join(os.path.dirname(__file__), "..", "Source", "Spark", "Private", "Levels", "Level01.inl")
with open(out, "w") as f:
    f.write('// Generated by Tools/level_gen.py. Edit the script, not this file.\nTEXT(R"LEVEL(\n')
    f.write("\n".join(rows))
    f.write('\n)LEVEL")\n')
print("\n".join(rows))
