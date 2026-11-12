# Sound, offline

All of SPARK's sound is synthesized live by `Source/Spark/Private/SparkAudioDsp.h`, which has no
engine dependencies. These tools render it to WAV files and measure it on any machine with g++ and uv:

    Tools/Audio/render.sh [out_dir]      # default /tmp/spark-audio

It writes `ambience.wav`, `music.wav`, `cues.wav` (every cue alone, the robot's and the world's; times in `cues.txt`),
`play.wav` (a scripted two-minute run), `impulse.wav`, `stress.wav`, `combat.wav` (a scripted 60 s
arena fight), `boss.wav` (the boss, start to fall), `combat_music.wav` (the music alone, Combat
0 to 1), `hub.wav` (40 s of the hub with the screens' cues, two installs and two buys), `biomes.wav`
(the ambience alone in each of the four places, 15 s each from a fresh start), `workshop.wav` (the
hub's ambience alone) and `story.wav` (four story panels with typing, the start, a lamp speaking),
then prints peak, RMS, loudness (LUFS), spectral centroid and stereo correlation per file
and per cue, and saves a spectrogram next to each WAV (one per cue in `cues/`, one per ten seconds
of the fights). Per cue it also prints the loudest 400 ms (momentary LUFS), the share of energy
above 6 kHz, DC and the largest step between two samples.

Targets the mix was tuned to: output peaks under -1 dBFS even in `stress.wav`; the hall alone
around -32 LUFS; music alone around -28 LUFS; a busy run around -23 LUFS; the dash is the loudest
everyday cue (about -5 dBFS peak), the dash refill and wall slide the quietest.

The world's cues (enemies, traps, puzzles) were set against those: a kill is as loud as the dash
(-6 dBFS peak, and a dash straight through an enemy -4), a cell and a completed socket group sit
just above a run of motes, turret shots around -15 dBFS when near, the glide as quiet as the wall
slide. The surge is the grinder's voice with `FParams::Surge` set: centered, no teeth, about as
loud (-20 LUFS momentary at full level).

Combat was set against those. Everyday fire sits under the dash: a pulse shot -10 dBFS peak (nine
a second is -23 LUFS momentary, with 30 dB less energy above 6 kHz than below), the scatter gun -5,
a blade hit -7, a deflect -7, an enemy's hit a tick at -23, an enemy's shot -17 (a storm of sixteen
a second -27 LUFS). The big ones sit above it: the lance -4, a hurt -4 (and everything else ducks
for a quarter of a second), a barrel -4 (-16 LUFS), a slam -5 and a Nova -6, the boss's three moments
-3 to -5 (-13 to -14 LUFS). Explosions in a chain are tuned apart and thinned, and a slow compressor
(`FGlue`, threshold -14 dBFS RMS, above anything the quiet game reaches) leans on pile-ups before
the limiter: five barrels in half a second are -14 LUFS, peak -3 dBFS.

The combat music (`FParams::Combat`) alone runs from nothing to about -18 LUFS momentary at 1.0; a
fight at 0.7 to 0.8 with everything going is -16 to -14 LUFS, spikes to -12, and the boss a dB or so
more. With Combat at 0 and none of the new levels set, the renders are bit for bit what they were
before combat existed (`ambience.wav`, `music.wav`, `play.wav`): check that after any change to
the music or the mix.

The screens, the hub, the story and the places were set against all of that (`hub.wav`, `biomes.wav`,
`workshop.wav`, `story.wav`, and a third block in `stress.wav` from 18 s: every new cue piled onto the
boss's music, peak still -1.8 dBFS). The screens sit well under the game: a hover -36 dBFS peak, a
typing tick -34, press, back and open -22 to -25, deny -22, remove -19, buy -17, an install -14 (its
clunk; the ratchet and the hum are far below). A story panel is a deep hit at -10 to -12 (-19 to -20
LUFS momentary, most of it under 150 Hz), the start swell -9. The augment fanfare is the one that
may be as loud as a kill: -5 dBFS peak (a kill is -6), -15 LUFS momentary (an arena clearing is -16). A lumen
trickle is -29 to -31, a lamp's chirp -19 with its blips around -34, the mirror flash -9.

The hub alone (its pad, the pulse, the workshop's hum) runs around -25 LUFS; the workshop's hum
alone -40. The four places, ambience alone after the start fade: the sump -35 LUFS (centroid 150 Hz),
the glasshouse -34 (centroid 2.2 kHz: wind), the data core -38 (a hum, pips at 2.3 and 3.5 kHz), the
cleanroom -43 (a hush, and one line at 4.7 kHz about 25 dB under it). Each starts from silence
without a step (the last column of the place table is the largest sample step in the first second).
`FParams::MusicVolume` and `SfxVolume` (the player's sliders) work on the square of the slider and at
1 change nothing: with `Hub` 0, `Biome` 0 and both sliders at 1 the older renders are still bit for bit
what they were.

`replay.sh <audio.txt> <capture.mp4> <out.mp4>` gives a captured run its soundtrack from the script
the game writes with `-capture`. Cues are stored by their number in `ECue`, so new cues go at the
end of that enum; new levels go at the end of the `P` line (older scripts, which end at the grinder,
at the surge or at the skid, still play: what a line lacks stays 0, which is a level in the sump). The
line now ends with the hub (0 or 1) and the biome (0 to 3); the volume sliders are not written, the
replay is the reference mix. The script's clock is real time, so Overdrive's slow motion does not
make the soundtrack drift.
