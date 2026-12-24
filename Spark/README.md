# SPARK

![The Glasshouse](../docs/img/spark-3-glasshouse.jpg)

A fast 2.5D run-and-gun about a light bulb that builds itself into a war machine.

You wake up as a bare bulb with a pulse emitter and a jump, at the bottom of a machine the size of
a mountain that switched off its own sun. Everything else you tear off the machines that try to
stop you and bolt onto yourself: fins, a blade arm, a rotor, wings, armor, a stolen core. Every
part shows on the robot. Four places, a story told in painted panels, and a guardian at the top
that asks you, politely, to go out.

Unreal Engine 5.8, C++, everything built from text: code, editor scripts and Blender scripts.

## Play

Start `Spark.exe` from a packaged build.
The game opens on the title. **Continue** plays the next level (its story panels first).
After a level you land on the **workbench** with whatever you found.

| | Keyboard and mouse | Gamepad |
|---|---|---|
| Move | A D | Left stick |
| Aim | Mouse (crosshair pointer) | Right stick |
| Fire | Left mouse (hold) | RT |
| Jump, wall-kick | Space | A |
| Switch light color | E | Y |
| Dash (8 directions; down in the air is a slam) and slide (S while running): THRUSTER FINS | Shift | LT |
| Blade: CUTTER ARM | Right mouse | RB |
| Second jump: LIFT ROTOR. Hold jump to glide: GLIDE VANES | Space | A |
| Grapple (toward the aim): TETHER SPOOL | Q or middle mouse | LB |
| Skills: Nova / Overdrive / Swarm (the three halos) | F / R / C | X / B / right stick click |
| Weapons: pulse, SCATTER, LANCE | 1 2 3 or the wheel | D-pad left and right |
| Continue (on the end card) | Space | A |
| Restart the level | F5 | View |
| Pause | Esc | Menu |

Menus work with the mouse, the keyboard (arrows or WASD, Enter, Esc, Q and E for tabs) or a pad.

## How it works

- **You start with almost nothing.** Three health cells, the pulse emitter, a jump, a wall-kick and
  the color switch. A move you have not found yet does nothing.
- **Augments** are found in the levels, turning in a column of warm light. Picking one up bolts it
  on at once (and refills your health). Limbs (fins, cutter, rotor, vanes, tether) are yours for
  good. Plating, extra emitters and halos draw **watts** from the core: 6 at first, 9 with the ARC
  CORE, so late in the game you cannot run everything and have to choose a build on the workbench.
- **Lumen** comes from motes, kills, cleared arenas and finished levels. It buys nodes in the
  **FILAMENT**, three wires of six nodes each: BEAM (guns), EDGE (blade and movement), GLOW
  (health, charges, color). A wire is bought from the bottom up. Respec is free.
- **Your own color cannot hurt you.** Enemy bolts are cyan or amber. Bolts of your color are
  swallowed and charge your skills; the other color bites. A shielded enemy shrugs off bolts of
  its shield's color: change color, or get close and cut.
- **Health.** A hit costs a cell, throws you back and gives you a moment of mercy. Enemies
  sometimes drop a cell; every cleared arena does. Pits, crushers, the mulcher and the surge kill outright.
- **Arenas.** The gates slam, the lights go down, waves pour from the hatches. The gates open
  when the last one is dead.
- **The lamps talk.** Each place has its own chorus; in the Cleanroom the only voice is the Warden's.
- The save is one file: `Saved/Profile.json` next to the game (progress, parts, nodes, bests, settings).

## The four places

1. **THE SUMP.** Where dead machines are thrown. Cold blue dark. You find the THRUSTER FINS, the
   CUTTER ARM, SCRAP PLATE and the SCATTER EMITTER; two arenas, a storm corridor and a brute.
2. **THE GLASSHOUSE.** The machine's garden, the one place that stayed lit: white steel, glass and
   green, daylight outside. Updrafts, stairs of light, a long glide over the lily tanks, and a
   mulcher that chases you out. LIFT ROTOR, GLIDE VANES, NOVA HALO, BULWARK PLATE.
3. **THE DATA CORE.** A tower of black glass and neon, climbed floor by floor: a tether climb, a
   locked vault, sockets, lifts, lasers, then a race up the shaft ahead of a rising surge.
   TETHER SPOOL, LANCE EMITTER, OVERDRIVE COIL, MIRROR PLATE, ARC CORE.
4. **THE CLEANROOM.** White, silent, guarded: laser grids, the guard, an airlock, and the Warden
   (three phases; the lights go out when it wakes). SWARM RACK.

Levels are text (legend in `Source/Spark/Public/SparkLevel.h`), drawn by `Tools/level1_gen.py` to
`Tools/level4_gen.py` into `Source/Spark/Private/Levels/LevelNN.inl`. Lines that start with `;`
are directives: `;arena x0 x1 y0 y1 wave|wave`, `;give x y augment_id`, `;say x y line_number`.
The story (panels, captions, every spoken line) is `Art/Story/story.json`.

## Start options

`-level=2` (1 to 4, straight into the level), `-progress=N` (a robot as it would be after N levels,
nothing saved), `-biome=N` (0 sump, 1 glasshouse, 2 data core, 3 cleanroom), `-nointro`,
`-allweapons`, `-energy=3`, `-hub -screen=menu|levels|workbench|settings|intro`, `-tour` (the
screens walk through themselves, for recordings).

How it was made and how to build it: see the [main README](../README.md).
