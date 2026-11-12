#!/usr/bin/env python3
"""Draws Level 02, THE GLASSHOUSE: the machine's garden under glass, the one place that stayed lit.
Updraft shafts carry you up through the beds; at the top the mulcher wakes and chases you out.
Found here: the LIFT ROTOR (double jump), GLIDE VANES, BULWARK PLATE and the NOVA halo.
Writes Source/Spark/Private/Levels/Level02.inl (and Tools/out/Level02.txt)."""
from levelkit import Grid

W, H = 372, 44
SHIFT = 72                           # the chase starts this much later than it used to: two new stretches come first
g = Grid(W, H)
put, fill, row, col, motes = g.put, g.fill, g.row, g.col, g.motes

F = 4

# --- 1. The bottom of the shaft ------------------------------------------------------------------
fill(0, 0, 21, F - 1)
fill(0, F, 1, H - 1)
put(4, F, "S")
g.say(7, F, 1)
motes(8, 14, F + 1, 1)

# --- 2. First updraft: ride the fan wind up the face ----------------------------------------------
fill(20, F, 21, F + 10, "f")
fill(22, 0, 60, F + 8)              # the face; its top is the next floor
fill(17, F + 4, 19, F + 16)         # a guard so the wind can't carry you off to the left
T1 = F + 9
g.say(24, T1, 2)
motes(25, 31, T1 + 1, 1)
put(33, T1 + 3, "P")
put(39, T1 + 3, "P")
motes(35, 37, T1 + 1, 1)
put(46, T1, "C")

# --- 3. Stairs of light: a different color on every step ---------------------------------------------
g.give(58, T1, "limb_rotor")        # the lift rotor: a second jump in the air
g.say(60, T1, 4)
row(63, 66, T1, "B")
col(68, T1 + 1, T1 + 5, "x")
row(69, 72, T1 + 1, "A")
col(74, T1 + 2, T1 + 6, "x")
row(75, 78, T1 + 2, "B")
motes(64, 77, T1 + 5, 3)
fill(81, 0, 140, T1 + 3)
T2 = T1 + 4

# --- 4. Gates and the second updraft ------------------------------------------------------------------
put(84, T2, "C")
put(88, T2, "x")                    # amber for the gate
fill(90, T2 + 5, 94, H - 1)
col(92, T2, T2 + 4, "a")
motes(94, 97, T2 + 1, 1)
fill(100, T2, 101, T2 + 11, "f")
fill(100, T2 + 6, 101, T2 + 6, "x")  # in the wind: back to cyan
fill(102, T2, 140, T2 + 9)
fill(97, T2 + 4, 99, T2 + 17)
T3 = T2 + 10
fill(103, T3 + 5, 107, H - 1)
col(105, T3, T3 + 4, "b")
g.give(86, T2, "halo_nova")         # the first halo, a floor below the arena that wants it
motes(112, 118, T3 + 1)
motes(125, 126, T3 + 1, 1)

# --- 5. The leap: two dashes through crystals -----------------------------------------------------------
col(143, T3 - 2, T3 + 5, "u")
put(146, T3 + 5, "*")
col(148, T3, T3 + 8, "d")
put(151, T3 + 6, "*")
motes(144, 150, T3 + 7, 3)
fill(150, 0, W - 1, T3 + 1)
T4 = T3 + 2

# --- 6. The vanes: off a spring pad and out over the lily tanks, a long glide through sentries -------
put(155, T4, "C")
g.give(158, T4, "limb_vanes")
g.say(161, T4, 5)
put(165, T4, "%")
fill(169, 0, 187, T4 - 1, " ")       # nineteen wide: nothing but a glide crosses this
fill(166, T4 + 2, 189, T4 + 7, "g")
put(174, T4 + 6, "v")
put(181, T4 + 5, "v")
motes(170, 186, T4 + 5, 2)
put(192, T4 + 4, "z")                # a pack waits where the glide lands
put(195, T4, "C")

# --- 7. The beds: raised planters to fight over, gardeners in every row ------------------------------
fill(200, T4, 203, T4 + 1)           # planters: cover, and something to jump from
fill(210, T4, 213, T4 + 2)
fill(220, T4, 223, T4 + 1)
put(206, T4, "m")
put(216, T4, "m")
put(207, T4 + 5, "w")
put(212, T4 + 7, "w")
put(218, T4 + 6, "M")
put(226, T4, "T")                    # a storm sprinkler at the end of the row
put(224, T4 + 5, "z")
motes(201, 223, T4 + 4, 2)
put(229, T4, "&")
put(232, T4 + 1, "h")
g.give(234, T4, "plate_bulwark")
g.say(236, T4, 7)

# --- 8. The mulcher wakes: run! ---------------------------------------------------------------------------
g.off = SHIFT
put(167, T4, "C")
put(172, T4, "G")
motes(174, 178, T4 + 1)
fill(170, T4, 177, T4)               # a step
fill(183, 0, 185, T4 - 1, " ")       # a gap
motes(183, 185, T4 + 2, 1)
row(192, 193, T4, "^")
fill(200, 0, 203, T4 - 1, " ")       # a wider gap
motes(200, 203, T4 + 3, 1)
put(206, T4, "C")                    # halfway: the chase restarts from here
fill(210, T4, 217, T4 + 1)           # a higher step
fill(224, 0, 226, T4 - 1, " ")
row(234, 235, T4, "^")
fill(242, 0, 248, T4 - 1, " ")       # a light bridge over the last pit
row(242, 248, T4 - 1, "B")
motes(243, 247, T4 + 1)
put(256, T4, "C")
fill(262, 0, 264, T4 - 1, " ")
g.say(270, T4, 8)
put(274, T4, "E")
g.off = 0
fill(W - 2, T4, W - 1, H - 1)

# --- Company: enemies and traps along the way -------------------------------------------------------
put(36, T1 + 5, "v")                # sentries over the pistons
put(44, T1 + 5, "v")
put(58, T1 + 6, "w")                # hunters come down the light stairs
put(70, T1 + 8, "w")
put(86, T2 + 4, "v")
put(96, T2 + 5, "M")
put(10, F, "m")                     # at the bottom of the shaft
put(27, T1, "O")                    # a saw sweeping the floor before the pistons
row(28, 31, T1, "=")
put(52, T1, "t")                    # a turret before the light stairs
g.say(44, T1, 3)
put(56, T1, "C")
put(115, T3, "m")
put(133, T3, "t")                   # a turret watches the run-up to the leap
put(201 + SHIFT, T4 + 2, "v")
put(194 + SHIFT, T4 + 5, "z")               # swarms join the chase
put(216 + SHIFT, T4 + 6, "z")
put(240 + SHIFT, T4 + 5, "z")
put(12, F + 4, "z")                 # and one at the very start
put(30, T1 + 5, "M")
put(42, T1 + 4, "M")
# An arena on the high ground before the leap: three waves.
col(109, T3, T3 + 6, "{")
fill(109, T3 + 7, 109, H - 1)
col(141, T3, T3 + 6, "{")
fill(141, T3 + 7, 141, H - 1)
put(117, T3 + 8, "N")
put(133, T3 + 8, "N")
put(120, T3, "&")
put(130, T3, "&")
put(104, T3, "C")
g.say(102, T3, 6)

g.arena(110, 140, T3, T3 + 12, ["zzzzzzzzzzzzwwt", "TMMMMvvvvvvzzzzww", "XTTzzzzzzzzMMMvvv"])
rows = g.write(2, "level2_gen.py")
print("\n".join(rows))
