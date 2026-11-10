#!/usr/bin/env python3
"""A test course: one of everything, in a row, for trying mechanics with the autopilot.
Writes Tools/out/Level99.txt only (run with -levelfile=)."""
import os
from levelkit import Grid

W, H = 190, 26
g = Grid(W, H)
F = 4
g.fill(0, 0, W - 1, F - 1)
g.fill(0, F, 1, H - 1)
g.put(4, F, "S")

# 1. A mite on the flat: the autopilot dashes through it.
g.put(14, F, "m")
g.put(20, F, "C")

# 2. A pit crossed by dashing through two sentries.
g.fill(26, 0, 36, F - 1, " ")
g.put(25, F, "j")
g.put(27, F + 2, "d")
g.put(30, F + 2, "v")
g.put(31, F + 2, "d")
g.put(34, F + 2, "v")
g.put(40, F, "C")

# 3. A spring pad up to a ledge, then glide down.
g.put(46, F, "%")
g.fill(48, F, 56, F + 4)
g.col(57, F + 1, F + 6, "g")
g.col(58, F + 1, F + 6, "g")
g.col(59, F + 1, F + 6, "g")
g.put(62, F, "C")

# 4. Brittle plates over a pit.
g.fill(66, 0, 72, F - 1, " ")
g.row(66, 72, F - 1, "~")
g.put(76, F, "C")

# 5. A saw on a floor track: wait, then go.
g.put(82, F, "O")
g.row(83, 88, F, "=")
g.put(92, F, "C")
# 5b. A saw crossing a corridor on a vertical track: wait, then go.
g.put(93, F, "W")
g.put(95, F, "O")
g.col(95, F + 1, F + 4, ":")

# 6. A laser: wait, then go.
g.put(96, F, "W")
g.col(98, F, F + 3, "l")
g.fill(98, F + 4, 98, H - 1)
g.put(102, F, "C")

# 7. A socket opens a door.
g.put(106, F + 1, "1")
g.col(110, F, F + 3, "!")
g.fill(110, F + 4, 110, H - 1)
g.put(113, F, "C")

# 8. A lift across a pit.
g.fill(118, 0, 130, F - 1, " ")
g.put(117, F, "L")
g.put(118, F - 1, "H")
g.row(119, 130, F - 1, "=")
g.put(134, F, "C")

# 9. A turret: its bolts alternate color.
g.put(150, F, "t")
g.put(156, F, "K")
g.put(160, F, "C")

# 10. A hunter drone, then the exit.
g.put(168, F + 3, "w")
g.put(180, F, "E")
g.fill(W - 2, F, W - 1, H - 1)

rows = g.rows()
here = os.path.dirname(os.path.abspath(__file__))
os.makedirs(os.path.join(here, "out"), exist_ok=True)
with open(os.path.join(here, "out", "Level99.txt"), "w") as f:
    f.write("\n".join(rows) + "\n")
print("\n".join(rows))
