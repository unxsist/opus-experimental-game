# CODE ROOD

**You are a storm.** You begin as a dust devil spinning petals in a Dutch tulip field. You end as the
biggest tornado the Netherlands has ever seen, carrying windmills, greenhouses, cows and forty
thousand bicycles across a photoreal country under skies straight out of a Golden Age painting.

The title is the Dutch weather service's highest warning: *code rood*, code red. Getting the
country to declare it is the goal of every storm.

Single-player, third-person storm camera, Unreal Engine 5.8, Windows.

---

## Why this game

- **Beautiful.** The Netherlands is flat, so the sky is two thirds of every frame. Ruisdael and Van
  Goyen built a whole art movement on that. UE5's volumetric clouds, Lumen and Megascans can render
  it photoreal: low horizons, towering cumulonimbus, shafts of light on mirror-flat polder water,
  bands of tulip color, glowing greenhouses at night. No human faces anywhere (everyone evacuated).
- **Fun.** The Katamari growth loop is one of the most proven pleasures in games: take small
  things, get bigger, take bigger things. A tornado makes it physical and spectacular: everything you
  own orbits you, visible, and you can throw it.
- **Its own.** Small to big, chaos on purpose, physics toys, satire with heart, a living world and a
  Dutch setting. And no characters to model or animate.
- **Clippable.** A tornado sucking up an Amsterdam bike rack is a ten-second clip anyone understands.

## Pillars

1. **Growth you can see.** Your debris cloud is your size, health, score and ammo. The camera pulls
   back as you grow; the jumps between tiers are the game's big moments.
2. **Everything reacts.** Petals, roof tiles, cows, greenhouse glass, windmill sails: everything is
   pulled, lifted, spun, flung or shattered. Comedy comes from photoreal seriousness meeting chaos.
3. **Ruisdael skies.** Beauty first, every shot. Crisp and clean: no film grain, no muddy filters.
   Dramatic but readable.
4. **Weather is a system.** Water, fire, sand, hail, lightning and warm air interact. Combos create
   states (waterspout, firenado) the player discovers. Immersive-sim thinking, applied to weather.
5. **Satire with heart.** The nation responds: NOS weather broadcasts, KNMI warning codes, sirens,
   Rijkswaterstaat countermeasures, deadpan news tickers. Nobody gets hurt.

## The storm (core loop)

One storm is one run of 8 to 15 minutes.

1. **Spawn** as a dust devil on a warm afternoon. Lift petals, leaves, hay, garden chairs.
2. **Grow.** You can lift anything whose mass is below your strength threshold. Bigger things bump
   you and knock debris loose (the Katamari rule). Absorbed mass raises strength and radius.
3. **Climb the warning codes.** Each tier unlocks a new class of objects and a camera pull-back:

   | Tier | Name | Feel | Lifts |
   |---|---|---|---|
   | 0 | Stofhoos (dust devil) | playful, darting | petals, leaves, litter, garden furniture |
   | 1 | Code Geel | a real tornado forms | bikes, fences, sheep, roof tiles, sheds |
   | 2 | Code Oranje | dangerous | cows, cars, trees, caravans, greenhouse panes |
   | 3 | Code Rood | catastrophic | barns, houses, windmill sails, boats |
   | 4 | Windkracht 12 (secret) | biblical | windmills, church towers, a whole greenhouse complex |

4. **Feed on energy.** A storm needs warm, moist air. Energy drains over time and refills over warm
   land and heat sources (greenhouses are warm; a burning barn is very warm). Cold sea drains you
   but supplies water. Energy shapes your route.
5. **Throw.** Spend orbiting debris as a volley at a target to break things too big to lift. Broken
   pieces are liftable. Spend mass to gain more mass: the core risk and reward.
6. **Die gloriously.** When energy runs out, the storm collapses and drops everything it carries.
   The results are an NOS weather broadcast: your path on the weather map, damage in euros, the
   name the KNMI gives you, records and headlines.

### Elements (absorb to change state)

- **Water** (canals, lakes, the sea): waterspout. Heavier hits, puts out fire, drains faster.
- **Fire** (a burning barn, lightning strike): firenado. Ignites fields and sheds; spectacular at
  night.
- **Sand** (dunes, beach): sandblast. Abrades, blinds the countermeasures, gold-tinted funnel.
- **Hail** (cold front): ice. Shatters glass at range.
- **Lightning** (charge from the supercell above you): a strike on command.

Elements combine and conflict (water kills fire; fire plus sand turns glass molten). Discovering
the interactions is part of the fun.

### The Netherlands fights back (later milestones)

KNMI escalates warnings. Rijkswaterstaat deploys storm surge barriers, wind turbines that sap your
energy unless you rip them out, and cloud-seeding planes. The Maeslantkering closing is a set piece.

### The season (persistence)

A campaign is a storm season. The country map remembers every path: flattened fields, missing
windmills and scattered bikes persist between storms. Each storm earns Storm Traits (warm core,
hail heart, wider eye wall) that change how the next storm plays. Headline goals per region
("Lift the Kinderdijk windmills", "Empty the bike racks at Amsterdam Centraal") give each storm a
purpose.

## Regions

1. **Bollenstreek.** Tulip fields, a village with a church, greenhouses, one windmill, a farm with
   cows. The vertical slice.
2. **Polderland.** A Kinderdijk-style row of windmills, dikes, canals, cows.
3. **Westland.** A glass sea of greenhouses, glowing orange at night.
4. **The coast.** Dunes, beach, the North Sea: waterspouts and sand.
5. **Amsterdam.** The canal ring: canal houses, houseboats, bridges, bikes. The finale.
6. **Delta Works.** The Netherlands' last line of defense against the water. The secret ending.

## Camera and controls

- Third-person storm camera hovering near the funnel. Distance and FOV scale with storm size.
- Move with WASD or the stick. The storm has momentum, a little drift, and a boost that burns energy.
- Aim and throw debris volleys. Hold to suck harder in a cone.
- Slow-motion on big impacts (sparingly).
- **Chaser cam** (later): replays rendered as shaky phone footage from a fleeing farmer's car. This
  is the photoreal "is this real?" trick that made Unrecord and Bodycam go viral, used for replays
  and clips.

## Audio

- The storm is the instrument: a low roar that grows with size, debris clatter, glass, wood, metal,
  cows. Spatial and heavy.
- Music: driving dark synth that layers up per warning tier, generated locally (ACE-Step).
- The broadcast: a deadpan weather-presenter sting (instrumental, no voice for now).

## Art direction: Ruisdael skies

- Low horizons. Two thirds sky. Volumetric cumulonimbus with hard golden light breaking through.
- Polder water as mirrors. Tulip fields as stripes of saturated color against grey-green land.
- Weather sells everything: rain curtains, wet roads, wind on grass, dust skirts at the funnel base.
- Time of day per storm: golden afternoon, stormy dusk, night with lightning and greenhouse glow.
- Reference painters: Jacob van Ruisdael, Jan van Goyen, Hendrick Avercamp (for winter, maybe).
- Hard rules: no film grain, no vignette mud, no flat UI. The UI is the NOS/KNMI broadcast language:
  crisp, confident, premium.

## Vertical slice (the target)

One storm in the Bollenstreek, dust devil to Code Rood in about 10 minutes, golden-hour into
stormy dusk. Tulip fields, a village, greenhouses, a windmill, a farm, bikes. Water and fire
elements. The NOS broadcast results screen. Music and full storm audio. Runs at a locked 60 fps at
1440p with no shader or streaming stutter.
