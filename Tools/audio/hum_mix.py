# F1: offline stems of the in-game mix at the code volumes (no capture: the game's -game run cannot pick an output
# device). Hum: mono loop, flat attenuation (bHumCarries), equal-power centre pan 0.707 per channel, volume from
# the game's curve. Beds: 2D stereo loops at their volumes. Steps: 2D one-shots at 0.18, one every 18 cm at 200 cm/s.
# usage: hum_mix.py ART OUT kind [args]
#   hum   D VOL REF MAX P [PITCH] [SHARE]   -> curve min(1,(REF/d)^P) * fade over last 30% before MAX
#   calm | gust | gustwarn | steps
#   add OUT_A IN1 IN2 ...                    -> sum of wavs
import sys, wave, numpy as np
A, out, kind = sys.argv[1], sys.argv[2], sys.argv[3]
SR = 48000; N = SR * 10
def rd(n):
    w = wave.open(n if n.endswith('.wav') else f"{A}/{n}.wav"); ch = w.getnchannels()
    x = np.frombuffer(w.readframes(w.getnframes()), np.int16).astype(np.float32) / 32768
    x = x.reshape(-1, ch)
    return x if ch == 2 else np.repeat(x, 2, axis=1) * 0.7071
def loop(x, n=N): return np.tile(x, (n // len(x) + 1, 1))[:n]
def resample(x, p):
    idx = np.arange(0, len(x) - 1, p); return np.stack([np.interp(idx, np.arange(len(x)), x[:, c]) for c in (0, 1)], 1)
mix = np.zeros((N, 2), np.float32)
if kind == 'hum':
    d, vol, R, M, P = (float(v) for v in sys.argv[4:9])
    pitch = float(sys.argv[9]) if len(sys.argv) > 9 else 1.0; share = float(sys.argv[10]) if len(sys.argv) > 10 else 1.0
    d *= 100; R *= 100; M *= 100
    g = min(1.0, (R / max(d, 1)) ** P) * min(1.0, max(0.0, (M - d) / (0.3 * M)))
    v = min(vol * g, 4.0) * share
    h = rd("flies_hum")
    if pitch != 1.0: h = resample(h, pitch)
    off = int(float(__import__("os").environ.get("OFFSET", "0")) * SR); h = np.roll(h, -off, axis=0)
    mix += loop(h) * v
    print(f"hum d={d/100:.1f} m gain {g:.3f} vol {v:.3f} ({20*np.log10(max(v,1e-6)):.1f} dB)")
elif kind == 'calm':   # music on (default): calm 0.125, rustle 0.047, music_a 0.25
    for n, v in (("wind_calm_loop", 0.125), ("leaves_rustle_loop", 0.047), ("music_a", 0.25)): mix += loop(rd(n)) * v
elif kind == 'calmnomusic':
    for n, v in (("wind_calm_loop", 0.125), ("leaves_rustle_loop", 0.047)): mix += loop(rd(n)) * v
elif kind == 'gust':   # the gust loop alone at full strength (GustVolume 0.97)
    mix += loop(rd("wind_gust_loop")) * 0.97
elif kind == 'gustbed':  # full gust: gust 0.97, calm 0.12, rustle 0.47, music 0.25
    for n, v in (("wind_gust_loop", 0.97), ("wind_calm_loop", 0.12), ("leaves_rustle_loop", 0.47), ("music_a", 0.25)): mix += loop(rd(n)) * v
elif kind == 'gustwarn':
    x = rd("gust_warning") * 0.55; mix = x.copy(); N = len(x)
elif kind == 'steps':
    rng = np.random.default_rng(1); t = 0.0
    while t < 9.9:
        s = resample(rd(f"step_0{rng.integers(1,7)}"), rng.uniform(0.9, 1.1)) * 0.18
        i = int(t * SR); n = min(len(s), N - i); mix[i:i+n] += s[:n]; t += 0.09
elif kind == 'add':
    xs = [rd(p) for p in sys.argv[4:]]; n = min(len(x) for x in xs); mix = sum(x[:n] for x in xs)
peak = np.abs(mix).max(); print(f"{out}: peak {20*np.log10(max(peak,1e-9)):.1f} dBFS")
w = wave.open(out, 'wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR)
w.writeframes((np.clip(mix, -1, 1) * 32767).astype(np.int16).tobytes()); w.close()
