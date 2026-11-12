#!/usr/bin/env python3
"""Draws Level 01, THE SUMP: where dead machines are thrown, and where one bare bulb wakes up.
The robot starts with a pulse emitter and a jump. Down here it salvages its first parts: THRUSTER
FINS (dash, slide), a CUTTER ARM (blade), SCRAP PLATE and a SCATTER EMITTER; every stretch after a
part is built around what that part can do.
Writes Source/Spark/Private/Levels/Level01.inl (and Tools/out/Level01.txt)."""
from levelkit import Grid

W, H = 344, 36
g = Grid(W, H)
F = 4                                # stand on y = 4
g.fill(0, 0, W - 1, F - 1)
g.fill(0, F, 1, H - 1)

# --- A. Waking: a bulb, a gun, and two mites that have not seen a light in a thousand years --------
g.put(4, F, "S")
g.say(7, F, 1)
g.motes(8, 13, F + 1, 1)
g.put(17, F, "m")
g.put(22, F, "m")
g.fill(26, 0, 28, F - 1, " ")       # a first hop
g.motes(26, 28, F + 2, 1)
g.put(31, F + 1, "8")               # hint: your own color cannot hurt you
g.put(34, F, "t")                   # a turret: learn the colors here
g.fill(38, F, 39, F)                # a step to hide behind
g.put(42, F, "C")

# --- B. The fins: salvage them, then go where a jump alone could never take you --------------------
g.say(44, F, 2)
g.put(47, F + 4, "z")
g.give(51, F, "limb_fins")
g.say(54, F, 3)
g.put(55, F + 1, "5")               # hint: dash through enemies
g.fill(58, 0, 64, F - 1, " ")       # seven wide: jump and dash
g.motes(59, 63, F + 3, 1)
g.put(68, F, "m")                   # a queue of mites: go through them as a beam
g.put(70, F, "m")
g.put(72, F, "m")
g.put(74, F, "m")
g.put(77, F + 4, "z")
g.put(80, F, "C")

# --- C. A patched wall with barrels in front of it, and behind it somebody's arm --------------------
g.put(84, F, "&")
g.put(85, F, "m")
g.put(87, F, "&")
g.fill(89, F, 90, F + 4, "+")
g.fill(89, F + 5, 90, F + 12)
g.give(94, F, "limb_cutter")
g.say(97, F, 4)
g.put(100, F + 4, "z")              # things to cut: two packs and a pair of hunters
g.put(104, F + 5, "z")
g.put(107, F + 4, "w")
g.put(110, F + 6, "w")
g.motes(99, 109, F + 1)
g.put(113, F, "C")

# --- D. Gaps under fire: sentries over the pits, a turret on the far side ---------------------------
g.fill(117, 0, 120, F - 1, " ")
g.put(118, F + 4, "v")
g.motes(117, 120, F + 2, 1)
g.fill(128, 0, 134, F - 1, " ")
g.put(130, F + 3, "v")
g.put(133, F + 3, "v")
g.motes(129, 133, F + 3, 1)
g.put(124, F + 5, "w")
g.put(140, F, "t")
g.give(123, F, "plate_scrap")       # armor, between the pits (far enough from the gates that its name has the screen to itself)
g.say(148, F, 5)
g.put(150, F, "C")

# --- E. The first arena: the gates slam, three waves come out of the hatches ------------------------
AX0, AX1 = 154, 186
g.col(AX0, F, F + 6, "{")
g.fill(AX0, F + 7, AX0, F + 14)
g.col(AX1, F, F + 6, "{")
g.fill(AX1, F + 7, AX1, F + 14)
g.fill(AX0, F + 13, AX1, F + 14)    # a roof, so nothing leaves
g.put(161, F + 9, "N")
g.put(179, F + 9, "N")
g.row(166, 174, F + 3, "-")
g.put(163, F, "&")
g.put(177, F, "&")
g.put(170, F + 4, "&")
g.arena(AX0 + 1, AX1 - 1, F, F + 12, ["zzzzzzzzzzzz", "mmmmzzzzzzvvv", "MMMzzzzzzzzmmvvt"])
g.give(190, F, "emit_scatter")      # the prize
g.motes(192, 196, F + 1, 1)
g.put(198, F, "C")

# --- F. The climb: two spring pads up the cliff, bombers closing in ---------------------------------
M = F + 5                           # the half-way shelf
T = F + 10                          # the high ground
g.fill(204, F, 290, M - 1)
g.fill(214, M, 290, T - 1)
g.put(200, F, "m")
g.put(203, F, "%")
g.col(203, F + 2, M + 2, ">")
g.col(204, M, M + 2, ">")
g.put(213, M, "%")
g.col(213, M + 2, T + 2, ">")
g.col(214, T, T + 2, ">")
g.put(208, M + 3, "M")
g.put(219, T + 4, "M")
g.put(224, T + 3, "M")
g.put(222, T + 5, "z")
g.motes(205, 211, M + 1)
g.say(228, T, 6)
g.motes(226, 232, T + 1, 1)
g.put(233, T, "C")

# --- G. The storm corridor: a turret that fills the air, cover to hide behind, a brute to end it ----
g.fill(239, T, 239, T + 1)
g.put(247, T, "T")
g.fill(255, T, 255, T + 1)
g.put(261, T, "&")
g.put(267, T, "X")
g.put(273, T, "&")
g.put(279, T + 1, "h")
g.say(281, T, 7)
g.put(283, T, "C")

# --- H. Down again, fast: a brittle bridge over the dark, a swarm on your back ----------------------
g.fill(291, 0, 303, F - 1, " ")
g.row(291, 303, F - 1, "~")
g.put(294, F + 5, "z")
g.put(299, F + 5, "z")
g.put(305, F + 5, "M")
g.motes(292, 302, F + 1)
g.put(307, F, "C")

# --- I. The drain: the last gate before the garden, and everything the Sump has left ----------------
BX0, BX1 = 310, 334
g.col(BX0, F, F + 6, "{")
g.fill(BX0, F + 7, BX0, F + 15)
g.col(BX1, F, F + 6, "{")
g.fill(BX1, F + 7, BX1, F + 15)
g.fill(BX0, F + 14, BX1, F + 15)
for x in (315, 322, 329):
    g.put(x, F + 10, "N")
g.row(317, 320, F + 3, "-")
g.row(324, 327, F + 3, "-")
for x in (314, 330):
    g.put(x, F, "&")
g.put(322, F, "&")
g.arena(BX0 + 1, BX1 - 1, F, F + 13, ["zzzzzzzzzzzzzz", "mmmmvvvvMMMM", "XzzzzzzzzzMMvvv"])

# --- Out ---------------------------------------------------------------------------------------------
g.say(336, F, 8)
g.put(336, F + 1, "h")
g.put(339, F, "E")
g.fill(W - 2, F, W - 1, H - 1)

rows = g.write(1, "level1_gen.py")
print("\n".join(rows))
