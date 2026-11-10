#!/usr/bin/env python3
"""Draws Level 02, "The Spire": a tower climbed floor by floor, then a race up its shaft ahead of
a rising surge. Writes Source/Spark/Private/Levels/Level02.inl (and Tools/out/Level02.txt)."""
from levelkit import Grid

W, H = 46, 72
g = Grid(W, H)
L, R = 2, 43                       # interior columns

g.fill(0, 0, W - 1, 3)
g.fill(0, 0, 1, H - 1)             # the tower's walls
g.fill(W - 2, 0, W - 1, H - 1)

# --- Floor A (stand on y = 4), heading right: first enemy, a saw, a spring up ---------------------
A = 4
g.put(4, A, "S")
g.put(8, A + 1, "5")               # hint: dash through enemies
g.put(15, A, "m")
g.motes(10, 20, A + 1)
g.put(22, A, "C")
g.put(27, A, "O")                  # a saw sweeping the floor: jump it
g.row(28, 32, A, "=")
g.motes(27, 32, A + 3, 1)
g.put(40, A, "%")                  # spring pad: up the right-hand shaft

# --- Floor B (y = 9), heading left: a brittle bridge under turret fire, a spring up ---------------
B = 9
g.fill(L, B - 2, 37, B - 1)
for x in (39, 40, 41):
    g.put(x, B, "<")
    g.put(x, B + 1, "<")
g.put(35, B, "C")
g.put(33, B + 1, "8")              # hint: your own color cannot hurt you
g.fill(23, B - 2, 30, B - 1, " ")
g.row(23, 30, B - 1, "~")
g.motes(23, 30, B + 1)
g.put(13, B, "t")
g.put(8, B, "C")
g.put(3, B, "%")

# --- Floor C (y = 14), heading right: two sockets, a door, a face to kick up ----------------------
C = 14
g.fill(6, C - 2, R, C - 1)
for x in (2, 3, 4):
    g.put(x, C, ">")
    g.put(x, C + 1, ">")
g.put(10, C, "C")
g.put(12, C + 1, "7")              # hint: light every socket
g.put(15, C + 1, "1")
g.put(15, C, "j")
g.put(20, C, "m")
g.put(26, C + 1, "1")
g.put(26, C, "j")
g.col(31, C, C + 3, "!")
g.put(34, C, "C")
g.fill(38, C, R, C + 5)            # a sheer face, six high
g.col(37, C + 1, C + 6, "k")

# --- Floor D (y = 20), heading left: a spring, a long glide past a sentry, a power cell, the lift --
D = 20
g.fill(L + 3, D - 2, 36, D - 1)
g.put(42, D, "<")
g.put(41, D, "<")
g.put(35, D, "C")
g.put(33, D + 1, "6")              # hint: hold jump to glide
g.put(32, D, "%")
g.fill(12, D - 2, 28, D - 1, " ")  # the chasm (falls back to floor C)
g.fill(12, D + 1, 31, D + 5, "g")  # glide here
g.put(22, D + 4, "v")
g.put(8, D, "K")
g.put(5, D, "L")
g.put(2, D - 1, "V")
g.col(2, D, D + 7, ":")

# --- Floor E (y = 28): the top of the lift. A breath, then the surge wakes and the race begins -------
E = 28
g.fill(5, E - 2, R, E - 1)
for x in (2, 3, 4):
    g.put(x, E, ">")
g.put(8, E, "C")
g.put(12, E + 1, "R")              # the surge wakes when the robot rises past here
g.motes(10, 14, E + 1)
g.put(16, E, "%")

# --- The shaft: straight up, the surge behind -----------------------------------------------------
S1 = E + 5                         # ledge 1
g.fill(19, S1 - 2, 27, S1 - 1)
g.motes(20, 26, S1 + 1)
g.put(31, S1 + 1, "v")             # a chain of sentries over the gap
g.put(35, S1 + 1, "v")
g.fill(38, S1 - 2, R, S1 - 1)      # ledge 2
g.put(41, S1, "%")
S2 = S1 + 5                        # ledge 3, heading left
for x in (41, 42, 43):
    g.put(x, S2, "<")
    g.put(x, S2 + 1, "<")
g.fill(34, S2 - 2, 39, S2 - 1)
g.row(28, 33, S2 - 1, "~")         # brittle plates
g.motes(28, 33, S2 + 1)
g.fill(18, S2, 27, S2 + 5)         # a face to kick up
g.col(28, S2 + 1, S2 + 6, "k")
S3 = S2 + 6                        # on top of the block, heading left
g.put(22, S3, "m")
g.fill(12, S3, 12, S3 + 12)        # the updraft's guard
g.fill(15, S3 + 4, 15, S3 + 12)
g.fill(13, S3 - 4, 14, S3 + 12, "f")
g.fill(11, S3 - 6, 16, S3 - 5)     # the fan's housing
TOP = S3 + 13
g.fill(L, TOP - 2, 11, TOP - 1)
g.put(8, TOP, "K")
g.put(4, TOP, "E")
g.fill(0, TOP + 9, W - 1, H - 1)   # the roof

g.write(2, "tower_gen.py")
print("\n".join(g.rows()))
