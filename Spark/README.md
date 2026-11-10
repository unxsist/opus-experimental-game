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
| Dash (8 directions, aim with move) | Shift, K or left mouse | X or right trigger |
| Switch color | E, L or right mouse | Y or right bumper |
| Next level (on the end card) | Space | A |
| Restart the level | R | |
| Quit | Esc | Menu |

Tips: a dash refills when you land or touch a crystal. You can switch color in mid-air; do it
between two light bridges. Slide down a wall and jump to kick off it. Pistons kill only on the way
down. Fans carry you up.

Start options: `-level=2` starts at level 2. `-nointro` skips the opening zoom.

## Levels

1. **The Waking.** Gaps, light bridges and barriers, the piston hall, a wall-kick shaft, the void,
   the foundry.
2. **The Ascent.** A violet night. Updraft shafts, light stairs, a crystal leap, and a chase: a
   giant gear wakes behind you.

Levels are text: `Tools/level_gen.py` and `Tools/level2_gen.py` write
`Source/Spark/Private/Levels/LevelNN.inl`.
