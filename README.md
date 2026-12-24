# Code Rood and Spark

![Code Rood: a storm of the highest warning level over the bulb fields](docs/img/storm-code-rood.jpg)

Two games made one after the other in a week of November 2026, to see how far Unreal Engine 5.8 gets when nothing is
drawn or placed by hand. The code is C++, the models come out of Blender scripts, the levels are text files, the
materials are built by editor scripts, and all sound is computed while you play.

- **Code Rood** (this folder): you are a storm. Begin as a dust devil in a farm yard in the Dutch bulb region, grow
  through the weather warnings, Code Geel, Code Oranje, Code Rood, by tearing up tulip fields, bikes, hay bales,
  greenhouses, canal houses and windmills. A storm lives on what it eats: stop feeding and it dies out. Then the
  weather report adds up the damage.
- **[Spark](Spark/README.md)** (the folder `Spark/`): a fast side-view run-and-gun about a light bulb that builds itself
  into a war machine.

![Spark: the Glasshouse, the second of its four places](docs/img/spark-3-glasshouse.jpg)

## How it grew

**7 November 2026: the idea.** One page: a storm that grows by eating, as in Katamari Damacy, under the skies of the
old Dutch landscape painters. It is in [docs/DESIGN.md](docs/DESIGN.md), with far more in it than was built.

**8 November: a storm you can steer.** The pull of the vortex, thousands of things circling around you, a flat field
of blocks, and by the evening tulips, a windmill, farms and a weather report on the screen.

![A small storm reaches its first warning](docs/img/storm-code-geel.jpg)

**9 November: the opening shot, and a second game.** Code Rood got its look from high above the fields. Then Spark
began, as a platformer about a small lamp that wakes up a dark machine. Its light has two colours, and each colour
opens other paths.

![The first Spark: a small light between big gears](docs/img/spark-1-gears.jpg)

**10 November: Spark learns to fight.** The platformer became a run-and-gun, with arenas that lock and a guardian
at the end. The two colours stayed: bolts of your own colour cannot hurt you.

![The fight with the Warden](docs/img/spark-2-warden.jpg)

**12 November: four places and a workshop.** You now start with nothing and build the robot out of what you find.
Three new places, each with its own set of models, a workbench between the levels, and a story in painted panels.

![The workbench, where found parts are chosen](docs/img/spark-3-workbench.jpg)

## What works, and what doesn't yet

Code Rood is one region that you can play from dust devil to weather report. The other regions, water, fire, hail, the
season and the country fighting back are only in the design.

Spark can be played from the first level to the last, with saving, settings and a gamepad. It is one chapter; the
story leaves the door open for a second.

There is no download here, and neither game was built again for this publication. Both last changed in November 2026.

## Playing Code Rood

Start `CodeRood.exe` from a packaged build.

| | Keyboard and mouse | Gamepad |
|---|---|---|
| Move the storm | W A S D | Left stick |
| Look | Mouse | Right stick |
| Boost | Space or Shift | Left trigger |
| Throw debris | Left mouse | Right trigger |
| New storm (on the results screen) | Left mouse | Right trigger |
| Developer line | F1 | |
| Quit | Esc | Menu |

Tips: tulip fields are your first food. Anything lighter than your lift limit gets taken; heavy
things bump you. Throwing spends debris to break things you can't lift yet.

## Build

You need Unreal Engine 5.8 on Windows with the C++ workload of Visual Studio. The `Content` folder is not in the
repository, because scripts make it:

1. `Tools/Assets/fetch_polyhaven.py` downloads the free textures and props, `Tools/Blender/normalize_models.py`
   prepares them, and `Art/Blender/build_all.py` builds the Dutch models (Blender 4.5; the results are in `Art/Export`).
2. Build `CodeRood.uproject` (or `Spark/Spark.uproject`).
3. Run `Tools/Editor/build_materials.py` and `Tools/Editor/import_meshes.py` in the editor's Python.

How it works inside: [docs/TECH.md](docs/TECH.md).

## Credits and licence

Where every asset comes from is in [docs/ASSETS.md](docs/ASSETS.md). Textures and some props: [Poly Haven](https://polyhaven.com)
(CC0). Typeface: Roboto (Apache 2.0). Spark's story panels were painted by an image model, from renders of the game's
own models. Everything else was made for these games. No licence chosen yet: all rights reserved.

The history was tidied before publishing: times and working notes were left out.
