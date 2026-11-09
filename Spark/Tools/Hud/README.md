# HUD layout mock

`hud_mock.html` is a canvas copy of the paint code in `Source/Spark/Private/SSparkHud.cpp`
(same layout math, same helper names), for checking the layout without the engine.

1. Copy `Roboto-{Light,Regular,Medium,Bold}.ttf` from `Engine/Content/Slate/Fonts` next to the file.
2. Render a view at a resolution with headless Chromium:

       chromium --headless=new --allow-file-access-from-files --window-size=2560,1440 \
         --screenshot=out.png "file://$PWD/hud_mock.html?w=2560&h=1440&view=finish&amber=1"

Views: `title`, `titleout`, `play` (hints, a notice, a flying mote, a dash refill), `plain`, `death`,
`finish` (`&motes=24` for a perfect run). `&amber=1` switches the light, `&bright=1` puts a bright
band behind the top row to test legibility.

When the C++ layout changes, change the mock with it.
