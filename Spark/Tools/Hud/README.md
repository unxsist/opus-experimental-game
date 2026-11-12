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

# Menu mock

`menu_mock.html` is the same for `Source/Spark/Private/SSparkMenu.cpp` (title, main menu, level
select, settings, pause). Same fonts next to the file, same way to render:

    chromium --headless=new --allow-file-access-from-files --window-size=1920,1080 \
      --screenshot=out.png "file://$PWD/menu_mock.html?w=1920&h=1080&view=settings&tab=1&row=0"

| view | shows | parameters |
| --- | --- | --- |
| `title` | the word, the poster lines, "press any key" | |
| `main` | the main menu | `sel=` the item, `progress=0` a fresh save (no CONTINUE), `keep=1` the word was already up |
| `levels` | the level cards | `sel=` the card, `cleared=` how many levels are open |
| `settings` | the settings | `tab=0..3` (3 is the controls page), `row=` the row (`-1` the tab bar) |
| `pause` | the pause screen over a frozen fight | `sel=` the item |

On any view: `t=` seconds since the screen arrived (the arrival is over by 2), `st=` seconds since
the selection moved, `out=0..1` how far it has left, `confirm=new` or `confirm=reset` with `csel=0|1`
the question on top, `pad=1` gamepad prompts, `contrast=1` the high-contrast setting, `amber=1`
the other light, `time=` the running clock (moves the motes and the letters' light).

The mock paints selections as on or off; the widget eases them (`HeatOf`). When the C++ changes,
change the mock with it.

# Checking the widgets without the engine

`check/check.sh` compiles `SSparkHud.cpp` and `SSparkMenu.cpp` against stand-in engine headers
(`check/stub/`) with clang, shadow warnings on. `check/check.sh run` also runs `check/menu_run.cpp`:
the menu driven by keyboard, gamepad and mouse, the `-tour` walk (it prints the states it visited),
other screen shapes and a storm of random input, under the sanitizers. A clean run says the code is
consistent with itself and with the game's own headers; it cannot say every engine call is spelled
the way the engine spells it. When a widget starts using an engine type the stubs do not know, add
it to `check/stub/CoreMinimal.h`.

`check/check.sh picture out.png settings 1920 1080 tab=1 row=0` goes one step further and shows what the
real paint code draws: `check/menu_dump.cpp` paints one frame of `SSparkMenu` through the stub engine,
which records every draw call (triangles, boxes, glyphs with Roboto's real advances), and
`check/replay.html` redraws them in headless Chromium over the same stand-in backdrops as the mock.
It needs the four `Roboto-*.ttf` files next to `replay.html`. Slate will differ in small things
(glyph rasterization, the box brush's corners), but layout, color and order are the code's own.
The mock is for designing; this is for checking that the C++ still says what the mock says.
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
