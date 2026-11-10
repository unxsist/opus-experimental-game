# SPARK

A fast 2.5D run-and-gun. You are a small light-bulb robot, the only light in a dead machine-world
that has woken up and wants you gone. Shoot, cut, dash, tether and slide through swarms, locked
arenas and bullet storms, and switch the color of your light to swallow half of what is thrown at you.

Unreal Engine 5.8, C++, everything built from text: code, editor scripts and Blender scripts.

## Play

Start `Spark.exe` from a packaged build.

| | Keyboard and mouse | Gamepad |
|---|---|---|
| Move | A D | Left stick |
| Aim | Mouse (crosshair pointer) | Right stick |
| Fire | Left mouse (hold) | RT |
| Blade | Right mouse | RB |
| Jump, double jump, wall-kick; hold to glide | Space | A |
| Dash (8 directions; down in the air is a slam) | Shift | LT |
| Grapple (toward the aim) | Q or middle mouse | LB |
| Slide | S or Ctrl while running | Left stick down or click |
| Switch light color | E | Y |
| Skills: Nova / Overdrive / Swarm | F / R / C | X / B / right stick click |
| Weapons | 1 2 3 or the wheel | D-pad left and right |
| Next level (on the end card) | Space | A |
| Restart the level | F5 | View |
| Quit | Esc | Menu |

How it works:
- **Health.** Five cells. A hit costs one, throws you back and gives you a moment of mercy. Enemies
  sometimes drop a cell; every cleared arena does. Pits, crushers, the grinder and the surge kill outright.
- **Your own color cannot hurt you.** Enemy bolts are cyan or amber. Bolts of your color are
  swallowed and charge your skills; the other color bites. Shields work the same way round: a
  shielded enemy shrugs off bolts of its shield's color, so change color or get close and cut.
- **Guns.** Pulse (fast), Scatter (seven pellets, kicks you back: aim down for an extra jump) and
  Lance (hold to charge, pierces everything on the line). Scatter and Lance are found in the levels.
- **Blade.** Three-hit combo in the direction you aim. It cuts through shields, sends enemy bolts
  back, and holds you up in the air while it connects.
- **Dash** through enemies as a beam: it hurts them, never you. **Slide** does the same along the
  ground. **Stomp** on heads. Kills give the dash and the second jump back, so a chain never has to land.
- **Grapple.** The tether pulls you to whatever it hits: a wall, a ceiling, an enemy. Jump while
  it pulls to let go early and keep the speed.
- **Skills** use charges (three at most), filled by kills, swallowed bolts and deflects. **Nova**:
  a shockwave that clears the bolts around you. **Overdrive**: the world slows, you do not.
  **Swarm**: twelve homing darts.
- **Arenas.** The gates slam, waves pour from the hatches, the gates open when the last one is dead.
- Barrels explode and set each other off. Cracked walls break. Sockets can be lit with a bolt.

Start options: `-level=2` (1 to 4), `-nointro`, `-allweapons`, `-energy=3`.

## Levels

1. **The Waking.** Mites and swarms, a wall to blow open, the scatter gun, a first arena, a grapple
   climb, the lance, a storm corridor with a brute, a crumbling bridge, a big second arena.
2. **The Spire.** A violet tower, straight up: spring pads, a turret-swept bridge, a socket door,
   a long glide, a lift, a storm turret in a laser hall, then a race up the shaft ahead of a rising
   surge with bombers on your tail.
3. **The Ascent.** A green deep-sea night: updrafts, light stairs, an arena on the high ground, a
   crystal leap, and a giant gear that chases you to the exit through a swarm.
4. **The Core.** The Warden: a machine eye in a spinning ring behind three shield plates. Rings of
   bolts in alternating and woven colors, aimed bursts in the color you are not wearing, spirals,
   reinforcements. Three phases.

Levels are text (legend in `Source/Spark/Public/SparkLevel.h`): `Tools/level1_gen.py`,
`Tools/tower_gen.py`, `Tools/level3_gen.py` and `Tools/level4_gen.py` write
`Source/Spark/Private/Levels/LevelNN.inl`. `Tools/gym_gen.py` and `Tools/gym2_gen.py` are test
courses with one of everything.
