# Sound, offline

All of SPARK's sound is synthesized live by `Source/Spark/Private/SparkAudioDsp.h`, which has no
engine dependencies. These tools render it to WAV files and measure it on any machine with g++ and uv:

    Tools/Audio/render.sh [out_dir]      # default /tmp/spark-audio

It writes `ambience.wav`, `music.wav`, `cues.wav` (every cue alone, the robot's and the world's; times in `cues.txt`),
`play.wav` (a scripted two-minute run), `impulse.wav` and `stress.wav`, then prints peak, RMS,
loudness (LUFS), spectral centroid and stereo correlation per file and per cue, and saves a
spectrogram next to each WAV (and one per cue in `cues/`).

Targets the mix was tuned to: output peaks under -1 dBFS even in `stress.wav`; the hall alone
around -32 LUFS; music alone around -28 LUFS; a busy run around -23 LUFS; the dash is the loudest
everyday cue (about -5 dBFS peak), the dash refill and wall slide the quietest.

The world's cues (enemies, traps, puzzles) were set against those: a kill is as loud as the dash
(-6 dBFS peak, and a dash straight through an enemy -4), a cell and a completed socket group sit
just above a run of motes, turret shots around -15 dBFS when near, the glide as quiet as the wall
slide. The surge is the grinder's voice with `FParams::Surge` set: centered, no teeth, about as
loud (-20 LUFS momentary at full level).

`replay.sh <audio.txt> <capture.mp4> <out.mp4>` gives a captured run its soundtrack from the script
the game writes with `-capture`. Cues are stored by their number in `ECue`, so new cues go at the
end of that enum; new levels go at the end of the `P` line (older scripts still play).
