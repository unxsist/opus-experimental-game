#!/usr/bin/env python3
"""A combat test course: one of every new thing, for trying the fight with the autopilot.
Writes Tools/out/Level98.txt only (run with -levelfile=)."""
import os
from levelkit import Grid

W, H = 210, 30
g = Grid(W, H)
F = 4
g.fill(0, 0, W - 1, F - 1)
g.fill(0, F, 1, H - 1)
g.fill(0, 20, W - 1, H - 1)          # a ceiling, for grapples
g.put(4, F, "S")

# 1. Mites to shoot, then a pack of swarmers.
g.put(14, F, "m")
g.put(18, F, "m")
g.put(26, F + 4, "z")
g.put(30, F, "C")

# 2. Barrels with company, and a breakable wall.
g.put(40, F, "&")
g.put(41, F, "m")
g.put(43, F, "&")
g.fill(48, F, 49, F + 5, "+")
g.fill(48, F + 6, 49, 19)
g.put(52, F, "J")
g.put(55, F, "C")

# 3. A sentry, a bomber and a turret.
g.put(62, F + 4, "v")
g.put(68, F + 3, "M")
g.put(76, F, "t")
g.put(80, F, "I")
g.put(82, F, "C")

# 4. An arena: three waves.
g.col(88, F, F + 5, "{")
g.fill(88, F + 6, 88, 19)
g.col(114, F, F + 5, "{")
g.fill(114, F + 6, 114, 19)
g.put(94, F + 9, "N")
g.put(108, F + 9, "N")
g.put(101, F, "&")
g.put(118, F, "C")

# 5. A brute and a storm turret.
g.put(128, F, "X")
g.put(140, F, "C")
g.put(150, F, "T")
g.put(158, F, "h")
g.put(160, F, "C")

# 6. The boss.
g.col(166, F, F + 5, "{")
g.fill(166, F + 6, 166, 19)
g.put(184, F + 9, "Q")
g.col(202, F, F + 5, "{")
g.fill(202, F + 6, 202, 19)
g.put(205, F, "E")
g.fill(W - 2, F, W - 1, H - 1)

rows = g.rows()
rows.append(";arena 89 113 4 19 zzzzzz|mmvvzzzz|XMMzzzz")
here = os.path.dirname(os.path.abspath(__file__))
os.makedirs(os.path.join(here, "out"), exist_ok=True)
with open(os.path.join(here, "out", "Level98.txt"), "w") as f:
    f.write("\n".join(rows) + "\n")
print("\n".join(rows[-12:]))
