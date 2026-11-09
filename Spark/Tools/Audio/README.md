# Sound, offline

All of SPARK's sound is synthesized live by `Source/Spark/Private/SparkAudioDsp.h`, which has no
engine dependencies. These tools render it to WAV files and measure it on any machine with g++ and uv:

    Tools/Audio/render.sh [out_dir]      # default /tmp/spark-audio

It writes `ambience.wav`, `music.wav`, `cues.wav` (every robot cue alone; times in `cues.txt`),
`play.wav` (a scripted two-minute run), `impulse.wav` and `stress.wav`, then prints peak, RMS,
loudness (LUFS), spectral centroid and stereo correlation per file and per cue, and saves a
spectrogram next to each WAV (and one per cue in `cues/`).

Targets the mix was tuned to: output peaks under -1 dBFS even in `stress.wav`; the hall alone
around -32 LUFS; music alone around -28 LUFS; a busy run around -23 LUFS; the dash is the loudest
everyday cue (about -5 dBFS peak), the dash refill and wall slide the quietest.
