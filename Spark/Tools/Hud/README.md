# HUD layout mock

`hud_mock.html` is a canvas copy of the paint code in `Source/Spark/Private/SSparkHud.cpp`
(same layout math, same helper names), for checking the layout without the engine.

1. Copy `Roboto-{Light,Regular,Medium,Bold}.ttf` from `Engine/Content/Slate/Fonts` next to the file.
2. Render a view at a resolution with headless Chromium:

       chromium --headless=new --allow-file-access-from-files --window-size=2560,1440 \
         --screenshot=out.png "file://$PWD/hud_mock.html?w=2560&h=1440&view=finish&amber=1"

Views:

| view | shows |
| --- | --- |
| `title`, `titleout` | the title, and the title leaving |
| `play` | the controls list, a notice, a flying mote, a dash refill |
| `plain` | the quiet HUD |
| `death` | the edge flicker |
| `combat` | an arena wave, a combo, a health cell shattering, a charge just ready, the lance charging (mouse) |
| `pad` | the stick reticle, a full lance, pad buttons on the skills, a weapon switch, the second page of controls |
| `boss` | the boss bar with its damage ghost, the last health cell, overdrive (`&hit=0.6` a phase hit, `&arena=1` with a wave) |
| `lockdown`, `clear`, `pickup`, `bossin`, `bossdown` | the big moments (`&t=0.1` for the time into each, in seconds) |
| `hints` | the first six rows of the controls list |
| `finish` | the end card (`&motes=24` for a perfect run, `&t=` for the time into it) |

`&has=dash,scatter,nova` shows the instrument for a robot with only those parts (`&has=none` is the bare
bulb a new game starts with; left out, it has everything). `&amber=1` switches the light, `&bright=1` puts a bright band behind the top row and `&chaos=1`
fills the screen with bolts and explosions, both to test legibility. `&health=1` sets the health.

When the C++ layout changes, change the mock with it.

## The screens: workbench, story intro, and the HUD's progression moments

`workbench_mock.html` is the same kind of copy for `SSparkWorkbench.cpp` and `SSparkIntro.cpp`, plus the
parts of the HUD that came with progression. Same fonts, same way to render:

    chromium --headless=new --allow-file-access-from-files --window-size=1920,1080 \
      --screenshot=out.png "file://$PWD/workbench_mock.html?w=1920&h=1080&view=filament&sel=7"

| view | shows |
| --- | --- |
| `augments` | the workbench's AUGMENTS tab (`&sel=3` the selected part, `&deny=1` a refused press, `&pad=1` pad buttons, `&fresh=1` a new game's bare bulb) |
| `filament` | the FILAMENT tab (`&sel=7` the selected node) |
| `respec` | the respec question over the tree |
| `card`, `intro` | the story intro: the level card, a panel with its caption (`&t=` seconds in, `&panel=2`, `&noart=1` without a picture, `&text=`) |
| `found` | the HUD when a part is found (`&sel=5` which, `&t=`, `&nowatts=1` when it could not go straight on) |
| `lamp` | the HUD when a lamp speaks, and the lumen counter with a "+N" |

The part drawings (the line art in the sockets) live in the mock as `const Glyphs = {...}`;
`node glyphs_to_cpp.js` writes them into `SSparkWorkbench.cpp`. Change them in the mock, then run it.
