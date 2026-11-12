"""Measures the WAVs written by render: levels per file and per cue, and spectrograms to look at.

    uv run --with numpy --with scipy --with matplotlib Tools/Audio/analyze.py <dir>
"""
import sys, wave, os
import numpy as np
from scipy import signal
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

d = sys.argv[1] if len(sys.argv) > 1 else "."

def load(name):
    with wave.open(os.path.join(d, name)) as w:
        rate = w.getframerate()
        x = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).astype(np.float64) / 32768.0
    return rate, x.reshape(-1, 2)

def db(v):
    return 20 * np.log10(max(v, 1e-9))

def kweight(x, rate):
    # ITU-R BS.1770 K-weighting (48 kHz coefficients)
    b1, a1 = [1.53512485958697, -2.69169618940638, 1.19839281085285], [1.0, -1.69065929318241, 0.73248077421585]
    b2, a2 = [1.0, -2.0, 1.0], [1.0, -1.99004745483398, 0.99007225036621]
    return signal.lfilter(b2, a2, signal.lfilter(b1, a1, x, axis=0), axis=0)

def lufs(x, rate):
    k = kweight(x, rate)
    block, hop = int(0.4 * rate), int(0.1 * rate)
    z = np.array([np.mean(k[i:i + block] ** 2, axis=0).sum() for i in range(0, len(k) - block, hop)])
    if len(z) == 0:
        return -99.0
    l = -0.691 + 10 * np.log10(np.maximum(z, 1e-12))
    gated = z[l > -70]
    if len(gated) == 0:
        return -99.0
    rel = -0.691 + 10 * np.log10(gated.mean()) - 10
    gated = z[l > rel]
    return -0.691 + 10 * np.log10(gated.mean()) if len(gated) else -99.0

def stats(x, rate):
    mono = x.mean(axis=1)
    peak = np.abs(x).max()
    rms = np.sqrt(np.mean(x ** 2))
    f, p = signal.welch(mono, rate, nperseg=4096)
    centroid = (f * p).sum() / max(p.sum(), 1e-20)
    lo = p[f < 120].sum() / max(p.sum(), 1e-20)
    corr = np.corrcoef(x[:, 0], x[:, 1])[0, 1] if x[:, 0].std() > 1e-7 and x[:, 1].std() > 1e-7 else 1.0
    return peak, rms, centroid, lo, corr

def spectrogram(x, rate, path, title, t0=0.0, fmax=12000, width=16):
    mono = x.mean(axis=1)
    n = 2048 if len(mono) > rate * 4 else 512
    f, t, s = signal.spectrogram(mono, rate, nperseg=n, noverlap=n * 3 // 4, window="hann")
    fig, ax = plt.subplots(2, 1, figsize=(width, 7), gridspec_kw={"height_ratios": [3, 1]})
    ax[0].pcolormesh(t + t0, f, 10 * np.log10(s + 1e-14), vmin=-125, vmax=-35, cmap="magma", shading="auto")
    ax[0].set_yscale("symlog", linthresh=200); ax[0].set_ylim(30, fmax); ax[0].set_title(title)
    ax[0].set_yticks([50, 100, 200, 500, 1000, 2000, 5000, 10000]); ax[0].set_yticklabels(["50", "100", "200", "500", "1k", "2k", "5k", "10k"])
    tt = np.arange(len(x)) / rate + t0
    ax[1].plot(tt, x[:, 0], lw=0.3, color="#2cc6ff"); ax[1].plot(tt, x[:, 1], lw=0.3, color="#ff8a2a", alpha=0.7)
    ax[1].set_ylim(-1, 1); ax[1].set_xlim(tt[0], tt[-1]); ax[0].set_xlim(tt[0], tt[-1])
    fig.tight_layout(); fig.savefig(path, dpi=70); plt.close(fig)

print(f"{'file':<22}{'peak dBFS':>10}{'rms dBFS':>10}{'LUFS':>8}{'centroid':>10}{'<120Hz':>8}{'L/R corr':>9}")
for name in ["ambience.wav", "music.wav", "cues.wav", "play.wav", "impulse.wav", "stress.wav", "combat.wav", "boss.wav", "combat_music.wav", "hub.wav", "biomes.wav", "workshop.wav", "story.wav"]:
    if not os.path.exists(os.path.join(d, name)):
        continue
    rate, x = load(name)
    peak, rms, centroid, lo, corr = stats(x[rate * 3:], rate)
    print(f"{name:<22}{db(peak):>10.1f}{db(rms):>10.1f}{lufs(x[rate * 3:], rate):>8.1f}{centroid:>10.0f}{lo:>8.2f}{corr:>9.2f}")
    spectrogram(x, rate, os.path.join(d, name.replace(".wav", ".png")), name)

def momentary(x, rate, hop=0.1):
    """Momentary loudness (400 ms windows), LUFS."""
    k = kweight(x, rate)
    block, step = int(0.4 * rate), int(hop * rate)
    z = np.array([np.mean(k[i:i + block] ** 2, axis=0).sum() for i in range(0, len(k) - block, step)])
    return -0.691 + 10 * np.log10(np.maximum(z, 1e-12))

def band_share(x, rate, lo_hz, hi_hz=None):
    f, p = signal.welch(x.mean(axis=1), rate, nperseg=4096)
    sel = (f >= lo_hz) if hi_hz is None else ((f >= lo_hz) & (f < hi_hz))
    return 10 * np.log10(max(p[sel].sum(), 1e-20) / max(p.sum(), 1e-20))

def health(x):
    """DC offset, and the largest jump between two samples (a click shows as a jump near full scale)."""
    return np.abs(x.mean(axis=0)).max(), np.abs(np.diff(x, axis=0)).max()

# The fights: loudness over time (the busiest moments should sit around -16..-14 LUFS momentary),
# how much of the energy is above 6 kHz (harshness), DC and clicks.
for name in ["combat.wav", "boss.wav", "combat_music.wav", "stress.wav", "hub.wav", "story.wav"]:
    if not os.path.exists(os.path.join(d, name)):
        continue
    rate, x = load(name)
    m = momentary(x, rate)
    per = [m[i:i + 20].max() for i in range(0, len(m), 20)]
    dc, jump = health(x)
    print(f"\n{name}: momentary max {m.max():.1f} LUFS, 95th percentile {np.percentile(m, 95):.1f}, median {np.median(m):.1f}; above 6 kHz {band_share(x, rate, 6000):.1f} dB of the total; "
          f"DC {dc:.5f}; largest sample step {jump:.3f}; peak {db(np.abs(x).max()):.2f} dBFS")
    print("  momentary max per 2 s:", " ".join(f"{v:.0f}" for v in per))
    if name != "stress.wav":
        for t0 in range(0, int(len(x) / rate), 10):
            seg = x[t0 * rate:(t0 + 10) * rate]
            spectrogram(seg, rate, os.path.join(d, name.replace(".wav", f"_{t0:02d}.png")), f"{name} {t0}..{t0 + 10} s", t0=t0, fmax=16000)

# The four places, each 15 s from a fresh start: level and color once the start fade has settled,
# and the first second on its own (the fade must come up without a step).
if os.path.exists(os.path.join(d, "biomes.wav")):
    rate, x = load("biomes.wav")
    print(f"\n{'place':<12}{'peak dBFS':>10}{'rms dBFS':>10}{'LUFS':>8}{'centroid':>10}{'<120Hz':>8}{'>2k dB':>8}{'>6k dB':>8}{'L/R corr':>9}{'DC':>9}{'step':>7}{'1st s step':>11}{'1st s peak':>11}")
    for i, place in enumerate(["sump", "glasshouse", "datacore", "cleanroom"]):
        seg = x[i * 15 * rate:(i + 1) * 15 * rate]
        body = seg[3 * rate:]
        peak, rms, centroid, lo, corr = stats(body, rate)
        dc, jump = health(body)
        first = seg[:rate]
        print(f"{place:<12}{db(peak):>10.1f}{db(rms):>10.1f}{lufs(body, rate):>8.1f}{centroid:>10.0f}{lo:>8.2f}{band_share(body, rate, 2000):>8.1f}{band_share(body, rate, 6000):>8.1f}{corr:>9.2f}{dc:>9.5f}{jump:>7.3f}"
              f"{np.abs(np.diff(first, axis=0)).max():>11.4f}{db(np.abs(first).max()):>11.1f}")
        spectrogram(seg, rate, os.path.join(d, f"biome_{i}_{place}.png"), f"{place}: ambience alone, 15 s from the start", fmax=16000)

rate, x = load("cues.wav")
print(f"\n{'cue':<20}{'peak dBFS':>10}{'rms dBFS':>10}{'centroid':>10}{'t60-ish':>9}{'mom LUFS':>9}{'>6k dB':>8}{'DC':>9}{'step':>7}")
os.makedirs(os.path.join(d, "cues"), exist_ok=True)
for line in open(os.path.join(d, "cues.txt")):
    name, start, length = line.split()
    a, b = int(float(start) * rate), int((float(start) + float(length)) * rate)
    seg = x[a:b]
    peak, rms, centroid, lo, corr = stats(seg, rate)
    # time until the short-term level has fallen 60 dB below its peak (or the segment ends)
    env = np.sqrt(signal.convolve(seg.mean(axis=1) ** 2, np.ones(960) / 960, mode="same"))
    top = env.argmax()
    below = np.nonzero(env[top:] < env[top] * 1e-3)[0]
    tail = below[0] / rate if len(below) else float("nan")
    dc, jump = health(seg)
    print(f"{name:<20}{db(peak):>10.1f}{db(rms):>10.1f}{centroid:>10.0f}{tail:>9.2f}{momentary(seg, rate, 0.05).max() if len(seg) > 0.45 * rate else -99:>9.1f}{band_share(seg, rate, 6000):>8.1f}{dc:>9.5f}{jump:>7.3f}")
    spectrogram(seg[: int(min(float(length), 2.5) * rate)], rate, os.path.join(d, "cues", name + ".png"), name, fmax=16000, width=9)

# Windowed loudness of the run: how much the level moves.
rate, x = load("play.wav")
win = rate * 3
levels = [db(np.sqrt(np.mean(x[i:i + win] ** 2))) for i in range(0, len(x) - win, win)]
print("\nplay.wav rms per 3 s:", " ".join(f"{l:.0f}" for l in levels))
rate, x = load("ambience.wav")
levels = [db(np.sqrt(np.mean(x[i:i + win] ** 2))) for i in range(0, len(x) - win, win)]
print("ambience.wav rms per 3 s:", " ".join(f"{l:.0f}" for l in levels))
