#!/usr/bin/env python3
"""Draws Level 03, THE DATA CORE: a tower of black glass climbed floor by floor. Two new floors at
the bottom (a tether climb and a locked vault), then the old spire and the race up its shaft ahead
of a rising surge. Found here: the TETHER SPOOL (grapple), the LANCE EMITTER, the OVERDRIVE coil,
MIRROR PLATE and the ARC CORE.
Writes Source/Spark/Private/Levels/Level03.inl (and Tools/out/Level03.txt)."""
from levelkit import Grid

W, H0 = 46, 72
YO = 23                            # the old tower stands on top of the two new floors
H = H0 + YO
g = Grid(W, H)
L, R = 2, 43                       # interior columns
g.fill(0, 0, 1, H - 1)             # the tower's walls
g.fill(W - 2, 0, W - 1, H - 1)
g.fill(0, 0, W - 1, 3)

# --- Floor Z1 (y = 4), heading right: the lobby. A tether, and a cliff to try it on ---------------
Z1 = 4
g.put(4, Z1, "S")
g.say(6, Z1, 1)
g.give(28, Z1, "limb_tether")      # at the foot of the cliff it is for (and clear of the level's own title)
g.motes(12, 18, Z1 + 1, 1)
g.put(16, Z1 + 5, "z")
g.put(20, Z1, "m")
g.put(23, Z1, "m")
g.say(25, Z1, 2)
g.put(27, Z1, "t")
g.put(13, Z1 + 4, "v")             # the lobby's guard
g.put(21, Z1 + 5, "w")
g.put(25, Z1 + 4, "w")
g.put(30, Z1, "C")
g.put(32, Z1, "r")                 # autopilot: tether up and forward to the cliff
g.fill(38, Z1, 43, Z1 + 9)         # the cliff, ten high
g.col(37, Z1 + 4, Z1 + 10, "k")
Z2 = Z1 + 10
g.fill(39, Z2, 43, Z2 + 2, "<")
g.put(41, Z2, "C")

# --- Floor Z2 (y = 14), heading left: the vault. The gates slam; the tower sends everything --------
g.fill(2, Z2 - 2, 33, Z2 - 1)
g.col(33, Z2, Z2 + 6, "{")
g.fill(33, Z2 + 7, 33, Z2 + 8)
g.col(7, Z2, Z2 + 6, "{")
g.fill(7, Z2 + 7, 7, Z2 + 8)
g.put(13, Z2 + 6, "N")
g.put(27, Z2 + 6, "N")
g.row(17, 23, Z2 + 3, "-")
g.put(11, Z2, "&")
g.put(29, Z2, "&")
g.put(20, Z2 + 4, "&")
g.arena(8, 32, Z2, Z2 + 8, ["Tzzzzzzzzzzzzzzww", "TTwwwwvvvvvvMMMMMM", "TTXXzzzzzzzzvvvvMM"])
g.give(5, Z2, "emit_lance")        # the prize
g.fill(2, Z2, 3, Z2 + 12, "f")     # an updraft through the ceiling into the old tower
g.fill(2, Z2 + 13, 5, Z2 + 16, ">")

g.yoff = YO
H = H0
g.fill(6, 0, W - 1, 3)             # the old tower's floor, open at the left where the updraft comes through

# --- Floor A (stand on y = 4), heading right: first enemy, a saw, a spring up ---------------------
A = 4
g.say(9, A, 5)
g.put(8, A + 1, "5")               # hint: dash through enemies
g.put(15, A, "m")
g.motes(10, 20, A + 1)
g.put(22, A, "C")
g.put(27, A, "O")                  # a saw sweeping the floor: jump it
g.row(28, 32, A, "=")
g.motes(27, 32, A + 3, 1)
g.put(43, A, "%")                  # spring pad against the wall: up the right-hand shaft

# --- Floor B (y = 9), heading left: a brittle bridge under turret fire, a spring up ---------------
B = 9
g.fill(L, B - 2, 40, B - 1)
g.fill(41, A + 2, 43, B + 1, "<")
g.put(35, B, "C")
g.put(33, B + 1, "8")              # hint: your own color cannot hurt you
g.fill(23, B - 2, 30, B - 1, " ")
g.row(23, 30, B - 1, "~")
g.motes(23, 30, B + 1)
g.put(13, B, "t")
g.put(8, B, "C")
g.put(2, B, "%")

# --- Floor C (y = 14), heading right: two sockets, a door, a face to kick up ----------------------
C = 14
g.fill(5, C - 2, R, C - 1)
g.fill(2, B + 2, 4, C + 1, ">")
g.give(7, C, "halo_overdrive")
g.say(9, C, 3)
g.put(10, C, "C")
g.put(12, C + 1, "7")              # hint: light every socket
g.put(14, C, "1")                  # the first socket: the clock starts
g.put(17, C, "m")
# The second socket waits across a pit, on a bridge of the other color: switch in the air, be quick.
g.fill(21, C - 2, 31, C - 1, " ")
g.row(21, 24, C - 1, "B")
g.put(19, C, "(")
g.col(26, C, C + 3, ")")
g.row(27, 31, C - 1, "A")
g.put(29, C, "1")
g.col(34, C, C + 3, "!")
g.put(36, C, "C")
g.fill(38, C, R, C + 5)            # a sheer face, six high
g.col(37, C + 1, C + 6, "k")

# --- Floor D (y = 20), heading left: a spring, a long glide past a sentry, a power cell, the lift --
D = 20
g.fill(L + 3, D - 2, 34, D - 1)
g.put(42, D, "<"); g.put(43, D, "<")
g.put(41, D, "<")
g.say(37, D, 4)
g.put(31, D, "C")
g.put(30, D + 1, "6")              # hint: hold jump to glide
g.put(29, D, "%")
g.fill(16, D - 2, 26, D - 1, " ")  # the chasm (falls back to floor C)
g.fill(12, D + 1, 28, D + 5, "g")  # glide here
g.put(20, D + 4, "v")
g.give(11, D, "plate_mirror")
g.put(8, D, "K")
g.put(5, D, "L")
g.put(2, D - 1, "V")
g.col(2, D, D + 7, ":")

# --- Floor E (y = 28): the top of the lift. A breath, then the surge wakes and the race begins -------
E = 28
g.fill(5, E - 2, R, E - 1)
for x in (2, 3, 4):
    g.put(x, E, ">")
g.give(6, E, "core_arc")
g.say(7, E, 6)
g.put(8, E, "C")
g.put(10, E, "W")                  # two lasers, out of step
g.col(12, E, E + 3, "l")
g.col(15, E, E + 3, "l")
g.put(18, E + 2, "R")              # the surge wakes when the robot rises past here
g.put(19, E, "%")

# --- The shaft: straight up, the surge behind -----------------------------------------------------
S1 = E + 5                         # ledge 1
g.fill(22, S1 - 2, 28, S1 - 1)
g.put(24, S1, "C")
g.motes(25, 27, S1 + 1)
g.put(32, S1 + 1, "v")             # a chain of sentries over the gap
g.put(36, S1 + 1, "v")
g.fill(30, S1 + 2, 36, S1 + 2, "g")   # autopilot: glide the gap (it shoots the sentries now)
g.fill(37, S1 - 2, R, S1 - 1)      # ledge 2
g.put(43, S1, "%")
S2 = S1 + 5                        # ledge 3, heading left
g.fill(41, S1 + 2, 43, S2 + 1, "<")
g.fill(34, S2 - 2, 40, S2 - 1)
g.row(28, 33, S2 - 1, "~")         # brittle plates
g.motes(28, 33, S2 + 1)
g.fill(18, S2, 27, S2 + 5)         # a face to kick up
g.col(28, S2 + 1, S2 + 6, "k")
S3 = S2 + 6                        # on top of the block, heading left
g.put(22, S3, "m")
g.say(24, S3, 7)
g.put(26, S3, "C")
g.fill(12, S3, 12, S3 + 12)        # the updraft's guard
g.fill(15, S3 + 4, 15, S3 + 12)
g.fill(13, S3 - 4, 14, S3 + 12, "f")
g.fill(11, S3 - 6, 16, S3 - 5)     # the fan's housing
TOP = S3 + 13
g.fill(L, TOP - 2, 11, TOP - 1)
g.put(8, TOP, "K")
g.say(7, TOP, 8)
g.put(4, TOP, "E")
g.fill(0, TOP + 9, W - 1, H - 1)   # the roof

# --- Company: the tower is not empty any more --------------------------------------------------------
g.put(20, A + 4, "z")              # floor A: a swarm over the mite
g.put(34, A, "&")
g.put(36, A, "&")
g.put(18, B + 3, "z")              # floor B: a swarm joins the turret
g.put(30, E, "T")                  # floor E: a storm turret sweeps the laser hall
g.put(28, E, "&")
g.put(32, E, "&")
g.put(31, S2 + 4, "M")             # the shaft: bombers hunt the climber
g.put(36, S2 + 5, "M")
g.put(24, S3 + 4, "z")
g.put(8, TOP + 4, "w")
g.put(14, D + 4, "z")              # floor D: a swarm waits where the glide lands
g.put(23, E + 4, "v")              # floor E: sentries over the lasers, a brute behind the storm turret
g.put(26, E + 5, "v")
g.put(42, E, "<")                  # autopilot: knocked down here? turn back to the pad
g.put(43, E, "<")
g.fill(18, E + 3, 20, E + 5, ">")  # and head right again once it has thrown you
g.put(26, S2 + 4, "z")             # the shaft: more on your back
g.put(6, TOP + 3, "z")

g.write(3, "level3_gen.py")
print("\n".join(g.rows()))
