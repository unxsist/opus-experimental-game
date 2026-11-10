# SPARK

A 2.5D platformer. You are a small light-bulb robot, the only light in a dead machine-world.
Wherever you go, the machine wakes up: lamps catch, strips glow in your color, gears start to turn.

Your light has two colors, cyan and amber. Light bridges are only solid in your color; light
barriers only let your color through. Run, wall-kick, dash and switch color in mid-air.

Unreal Engine 5.8, C++, everything built from text: code, editor scripts and Blender scripts.

## Play

Start `Spark.exe` from a packaged build.

| | Keyboard and mouse | Gamepad |
|---|---|---|
| Move and aim | W A S D or arrows | Left stick |
| Jump (hold for higher), wall-kick | Space | A |
| Glide (hold jump in the air) | Space | A |
| Dash (8 directions, aim with move) | Shift, K or left mouse | X or right trigger |
| Switch color | E, L or right mouse | Y or right bumper |
| Next level (on the end card) | Space | A |
| Restart the level | R | |
| Quit | Esc | Menu |

Tips:
- **Dash through enemies.** A dash is a beam of light: anything it passes through bursts, and the
  dash comes straight back. Chain kills without touching the ground to cross what you can't jump.
  Landing on an enemy from above also kills it and bounces you.
- **Glide.** Hold jump while falling and the fins spread.
- **Your own color cannot hurt you.** Turrets fire cyan and amber bolts in turn; the eye shows the
  next color as it charges. Match it and you swallow the bolt (and get your dash back).
- A dash also refills on the ground, at a crystal, on a spring pad and in an updraft.
- Light sockets open doors. If a door has several sockets, light them all before the first goes out.
- Saws and red lasers kill in any color. Brittle plates fall a moment after you step on them.
- The exit gate of a level with power cells stays shut until you carry them all.

Start options: `-level=2` starts at level 2. `-nointro` skips the opening zoom.

## Levels

1. **The Waking.** Cold blue. The basics, with company: mites, a sentry to dash through, saws, the
   piston hall, a wall-kick shaft, the void, a turret, the foundry.
2. **The Spire.** A violet night, and straight up. Spring pads, a brittle bridge under turret fire,
   a two-socket door across light bridges, a long glide, a lift, lasers, then a race up the shaft
   ahead of a rising surge: sentry chains, crumbling plates, a wall to kick, an updraft.
3. **The Ascent.** A green deep-sea night. Updrafts, light stairs, turrets, a crystal leap, and a
   chase: a giant gear wakes behind you.

Levels are text (legend in `Source/Spark/Public/SparkLevel.h`): `Tools/level_gen.py`,
`Tools/tower_gen.py` and `Tools/level3_gen.py` write `Source/Spark/Private/Levels/LevelNN.inl`.
`Tools/gym_gen.py` is a test course with one of everything.
