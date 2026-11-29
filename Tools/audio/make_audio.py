"""Leafline audio generator. Pure synthesis (numpy only), fixed seed.
Run: uv run --with numpy python Tools/audio/make_audio.py [outdir] [name ...]   (names: only those sounds, e.g. flies_hum)
Key of all tonal material: C major (chime, upgrade, milestone, day_end, pad)."""
import sys, wave, os
import numpy as np

SR = 48000
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "..", "Art", "Audio")
TAU = 2 * np.pi

def rng_for(name):
    return np.random.default_rng(abs(hash_str(name)) % (2**32))

def hash_str(s):
    h = 2166136261
    for c in s:
        h = ((h ^ ord(c)) * 16777619) & 0xFFFFFFFF
    return h

def N(sec): return int(round(sec * SR))
def tarr(n): return np.arange(n) / SR
def db(x): return 10 ** (x / 20)
def note(m): return 440.0 * 2 ** ((m - 69) / 12)   # midi -> Hz
C4, D4, E4, G4, A4, B4 = 60, 62, 64, 67, 69, 71

# ---------- circular (loop-safe) spectral tools ----------
def band(x, lo, hi, slope=4.0):
    """Smooth FFT band-pass (lo or hi may be None). Circular => loops stay seamless."""
    X = np.fft.rfft(x); f = np.fft.rfftfreq(len(x), 1 / SR); m = np.ones_like(f)
    if lo: m *= 1 / (1 + (lo / np.maximum(f, 1e-3)) ** (2 * slope))
    if hi: m *= 1 / (1 + (f / hi) ** (2 * slope))
    return np.fft.irfft(X * m, len(x))

def noise(n, r): return r.standard_normal(n)

def pink(n, r):
    X = np.fft.rfft(noise(n, r)); f = np.fft.rfftfreq(n, 1 / SR); f[0] = f[1]
    return np.fft.irfft(X / np.sqrt(f), n)

def slow(n, r, cutoff, lo=0.0, hi=1.0):
    """Slow random control signal in [lo,hi], circular."""
    x = band(noise(n, r), None, cutoff, 2)
    x = (x - x.min()) / (x.max() - x.min() + 1e-12)
    return lo + (hi - lo) * x

def norm(x, peak_db):
    return x * (db(peak_db) / (np.max(np.abs(x)) + 1e-12))

def fade(x, a=0.002, b=0.01):
    x = x.copy(); na, nb = N(a), N(b)
    x[:na] *= np.linspace(0, 1, na) if x.ndim == 1 else np.linspace(0, 1, na)[:, None]
    x[-nb:] *= np.linspace(1, 0, nb) if x.ndim == 1 else np.linspace(1, 0, nb)[:, None]
    return x

def env_ad(n, att, dec, curve=3.0):
    t = tarr(n); a = np.minimum(t / max(att, 1e-4), 1)
    return a * np.exp(-curve * np.maximum(t - att, 0) / dec)

def write(name, x, mono=True):
    x = np.asarray(x)
    assert np.max(np.abs(x)) <= 1.0, name
    pcm = (x * 32767).astype("<i2")
    ch = 1 if pcm.ndim == 1 else pcm.shape[1]
    with wave.open(os.path.join(OUT, name + ".wav"), "wb") as w:
        w.setnchannels(ch); w.setsampwidth(2); w.setframerate(SR); w.writeframes(pcm.tobytes())

def tone(freq, n, harm=(1.0,), ph=0.0):
    t = tarr(n); y = np.zeros(n)
    for k, a in enumerate(harm, 1):
        y += a * np.sin(TAU * freq * k * t + ph * k)
    return y

def bell(freq, dur, amp=1.0, bright=1.0):
    """Soft chime: harmonic-ish partials with slight inharmonic shimmer, each decaying at its own rate."""
    n = N(dur); t = tarr(n); y = np.zeros(n)
    parts = [(1.0, 1.0, 1.0), (2.0, 0.45 * bright, 0.7), (3.0, 0.22 * bright, 0.5),
             (4.17, 0.12 * bright, 0.32), (5.43, 0.06 * bright, 0.2), (1.003, 0.5, 1.0)]
    for r, a, d in parts:
        y += a * np.sin(TAU * freq * r * t) * np.exp(-t * 5.0 / (dur * d))
    y *= np.minimum(t / 0.003, 1)
    return amp * y

def place(buf, x, at):
    i = N(at); e = min(len(buf), i + len(x)); buf[i:e] += x[:e - i]

def stereo_from(l, r): return np.stack([l, r], 1)

def decor(x, r, width=0.35):
    """Cheap stereo: mix with a short-delayed, differently-filtered copy."""
    d = N(0.011 + 0.006 * r.random())
    return stereo_from(x + width * np.roll(x, d) * 0.0 + 0.0, x) if False else stereo_from(x, np.roll(x, d))

# ---------- winds ----------
GUST_HOWL = 0.6     # level of the gust's broad howl band (with the gust's swell envelope, up to 0.16)
GUST_HOWL_BAND = (350, 1500)
GUST_BODY = 2.0     # was 1.2 with the whistle; more body keeps the gust about as loud without it
GUST_PEAK_DB = -2.5  # the gust loop's peak after normalising (was -3.5: the tonal whistle carried loudness)

def wind_bed(sec, name, gust):
    r = rng_for(name); n = N(sec); chans = []
    for c in range(2):
        base = pink(n, r)
        if not gust:
            body = band(base, 250, 2800, 2)
            m = slow(n, r, 0.35, 0.25, 1.0) ** 1.5
            sh = band(noise(n, r), 3000, 9000, 2) * 0.08 * slow(n, r, 1.5, 0, 1) ** 2
            y = body * m * 1.0 + sh
            y *= 0.6 + 0.4 * slow(n, r, 0.12, 0, 1)
        else:
            rumble = band(base, 30, 220, 3) * 2.2
            body = band(base, 180, 1800, 2) * GUST_BODY
            m = slow(n, r, 0.45, 0.35, 1.0) ** 1.3
            # Howl, no whistle (owner, 15 Nov: "a bit less whistly"): broad noise 350 Hz - 1.5 kHz swelling with the gust
            # instead of the old sine sweeping 900-1600 Hz plus a 1-2.5 kHz band. The random draws keep their order (the
            # unused sweep draw stays), so the rumble and body move exactly as before.
            slow(n, r, 0.25, 0, 1)
            amp = slow(n, r, 0.5, 0, 1) ** 3 * 0.16
            whist = band(noise(n, r), *GUST_HOWL_BAND, 2) * GUST_HOWL * amp
            y = (rumble + body * m) * (0.55 + 0.45 * slow(n, r, 0.2, 0, 1)) + whist
        chans.append(y)
    s = stereo_from(*chans)
    return s

def wind_calm(): return norm(wind_bed(10, "calm", False), -9.0)
def wind_gust(): return norm(wind_bed(10, "gust", True), GUST_PEAK_DB)

def smoothenv(n, r, cutoff, shape=1.0):
    """Rectified, low-passed noise envelope in [0,1] (circular)."""
    x = np.abs(band(noise(n, r), None, cutoff, 2)); return (x / x.max()) ** shape

def leaves_rustle():
    r = rng_for("rv0"); n = N(10); chans = []
    for c in range(2):
        e = smoothenv(n, r, 25, 1.5) * slow(n, r, 0.5, 0.2, 1)
        y = band(noise(n, r), 2000, 9000, 2) * e
        y += band(noise(n, r), 4000, 12000, 2) * 0.3 * smoothenv(n, r, 80, 3)
        chans.append(y)
    return norm(stereo_from(*chans), -12.0)

def gust_warning():
    r = rng_for("warn"); n = N(2.6); t = tarr(n); y = np.zeros(n)
    base = noise(n, r)
    centres = [150, 300, 600, 1200, 2400]
    prog = t / t[-1]; cen = 120 * (2.0 ** (prog * 4.4))          # rises 120 Hz -> ~2.5 kHz
    for c in centres:
        b = band(base, c * 0.6, c * 1.5, 2)
        w = np.exp(-0.5 * (np.log2(cen / c) / 0.9) ** 2); y += b * w
    sw = (prog ** 2.2) * (1 - np.exp(-(1 - prog) * 20))
    y *= sw * (0.8 + 0.2 * slow(n, r, 6, 0, 1))
    y += band(noise(n, r), 25, 90, 3) * 0.6 * sw
    y = fade(y, 0.02, 0.12)
    return norm(y, -8.0)

# ---------- feet / cutting ----------
def step(i):
    r = rng_for(f"step{i}"); n = N(0.03)
    t = tarr(n); f0 = 2200 + 1800 * r.random()
    y = band(noise(n, r), 1500, 7000, 2) * np.exp(-t / 0.0035)
    y += 0.5 * np.sin(TAU * f0 * t) * np.exp(-t / 0.002)
    y += 0.25 * band(noise(n, r), 300, 1200, 2) * np.exp(-t / 0.006)
    y *= np.minimum(t / 0.0005, 1)
    y = fade(y, 0.0004, 0.006)
    return norm(y, -26.0 + 2.5 * (r.random() - 0.5) * 2)

def cut_loop():
    r = rng_for("cv0"); n = N(1.5); t = tarr(n)
    ph = (6.0 * t) % 1.0                           # 9 slow saw strokes in 1.5 s -> seamless
    st = np.sin(np.pi * ph)
    y = band(noise(n, r), 600, 5000, 2) * st * (0.5 + 0.5 * smoothenv(n, r, 300, 1))
    return norm(y, -10.0)

def cut_done():
    r = rng_for("dv0"); n = N(0.6); t = tarr(n)
    y = band(noise(n, r), 1500, 9000, 2) * np.exp(-t / 0.08) * (0.3 + 0.7 * smoothenv(n, r, 400, 1)) * np.minimum(t / 0.006, 1)
    cr = np.zeros(n)
    for p in (r.random(40) ** 2 * N(0.3)).astype(int):
        ln = N(0.003); k = band(noise(ln, r), 2000, None, 2) * np.exp(-np.arange(ln) / (SR * 0.0007))
        cr[p:p + ln] += k[: len(cr[p:p + ln])] * (0.3 + r.random())
    return norm(fade(y + 0.6 * cr, 0.002, 0.05), -9.0)

def cut_clean():
    rng = rng_for("cut_clean")
    n = N(0.24)
    t = tarr(n)
    snap = band(noise(n, rng), 1200, 8500, 2) * env_ad(n, 0.0007, 0.023)
    stem = tone(1070, n, (1.0, 0.24, 0.11)) * env_ad(n, 0.001, 0.064)
    tip = bell(note(E4 + 24), 0.19, 0.12, 0.3)
    y = 0.65 * snap + 0.46 * stem
    place(y, tip, 0.031)
    return norm(fade(y, 0.0005, 0.027), -9.0)

def cut_refused():
    """A cut press that does nothing yet (the leaf not quite in reach): a soft, dry, low tick, well under the cut sound.
    A short damped knock (two partials) with a tiny papery click on top; 70 ms."""
    r = rng_for("cut_refused"); n = N(0.07); t = tarr(n)
    knock = np.sin(TAU * 560 * t) * np.exp(-t / 0.011) + 0.45 * np.sin(TAU * 1310 * t + 0.4) * np.exp(-t / 0.005)
    click = 0.5 * band(noise(n, r), 1800, 6000, 2) * np.exp(-t / 0.0022)
    y = (knock + click) * np.minimum(t / 0.0006, 1)
    return norm(fade(y, 0.0004, 0.02), -22.0)

# ---------- tonal one-shots ----------
def pickup():
    n = N(0.5); y = np.zeros(n)
    place(y, bell(note(G4 + 12), 0.4, 0.6, 0.4), 0.0)
    place(y, bell(note(C4 + 24), 0.4, 0.8, 0.4), 0.07)
    y += 0.05 * band(noise(n, rng_for("pick")), 1500, 5000, 2) * env_ad(n, 0.002, 0.04)
    return norm(fade(y, 0.001, 0.08), -13.0)

def warm_note(m, dur, amp=1.0):
    n = N(dur); t = tarr(n); f = note(m)
    y = (np.sin(TAU * f * t) + 0.35 * np.sin(TAU * 2 * f * t) + 0.12 * np.sin(TAU * 3 * f * t)
         + 0.2 * np.sin(TAU * f * 1.004 * t))
    return amp * y * (np.minimum(t / 0.02, 1)) * np.exp(-t * 4.0 / dur)

def send_home():
    n = N(0.9); y = np.zeros(n)
    place(y, warm_note(G4 + 12 - 12 + 12 - 12, 0.6, 0.7), 0.0)   # G4
    place(y, warm_note(E4 + 12, 0.7, 0.85), 0.12)                 # E5
    place(y, warm_note(C4 + 24, 0.7, 0.6), 0.26)                  # C6 (soft top)
    return norm(fade(y, 0.002, 0.08), -11.0)

def shift_whoosh():
    r = rng_for("whoosh"); n = N(1.0); t = tarr(n); p = t / t[-1]
    base = noise(n, r); y = np.zeros(n)
    cen = 350 * 2.0 ** (2.6 * np.sin(np.pi * p * 0.5 + 0.0) )         # up and plateau
    for c in [200, 450, 900, 1800, 3600]:
        y += band(base, c * 0.6, c * 1.5, 2) * np.exp(-0.5 * (np.log2(cen / c) / 0.8) ** 2)
    sw = np.sin(np.pi * p) ** 1.8
    y *= sw
    return norm(fade(y, 0.01, 0.1), -10.0)

def deposit():
    n = N(1.4); y = np.zeros(n)
    place(y, bell(note(C4 + 24), 1.4, 1.0), 0.0)                  # C6
    place(y, bell(note(G4 + 24), 1.0, 0.35, 0.6), 0.0)            # G6 shimmer
    return norm(fade(y, 0.0005, 0.2), -6.0)

def blown_off():
    r = rng_for("blown"); n = N(1.6); t = tarr(n); base = noise(n, r); y = np.zeros(n)
    # whip: bright burst rising fast, then falling with a doppler-like drop
    cen = np.where(t < 0.25, 400 * 2 ** (3.3 * t / 0.25), 3500 * 2 ** (-3.6 * (t - 0.25) / 1.35))
    for c in [150, 300, 600, 1200, 2400, 4800]:
        y += band(base, c * 0.6, c * 1.5, 2) * np.exp(-0.5 * (np.log2(cen / c) / 0.8) ** 2)
    env = np.where(t < 0.25, (t / 0.25) ** 1.5, np.exp(-(t - 0.25) / 0.5))
    y *= env
    y += band(noise(n, r), 40, 200, 3) * 0.5 * np.exp(-t / 0.5) * np.minimum(t / 0.1, 1)
    return norm(fade(y, 0.004, 0.2), -6.0)

def grip():
    r = rng_for("gv2"); n = N(1.2); t = tarr(n)
    f = 800 * (1 + 0.15 * slow(n, r, 3, -1, 1))
    ph = np.cumsum(TAU * f / SR); ph -= np.linspace(0, ph[-1] - TAU * round(ph[-1] / TAU), n)
    sq = sum(np.sin(k * ph) / k ** 1.3 for k in range(1, 7))
    am = (0.5 + 0.5 * np.sin(TAU * 18 * t)) ** 3 * slow(n, r, 4, 0.3, 1)
    y = band(sq, 400, 4000, 2) * am + 0.15 * band(noise(n, r), 1000, 4000, 2) * am
    return norm(y, -17.0)

def stamina_low():
    n = N(0.7); y = np.zeros(n)
    place(y, warm_note(E4 - 12 + 12, 0.35, 0.8), 0.0)         # E4
    place(y, warm_note(C4, 0.5, 0.8), 0.22)                   # C4
    y += 0.03 * band(noise(n, rng_for("stam")), 400, 2500, 2) * env_ad(n, 0.1, 0.4)
    return norm(fade(y, 0.004, 0.1), -17.0)

def ui_move():
    n = N(0.04); t = tarr(n)
    return norm(fade(np.sin(TAU * 1568 * t) * np.exp(-t / 0.008), 0.0005, 0.01), -18.0)

def ui_confirm():
    n = N(0.22); y = np.zeros(n)
    place(y, bell(note(C4 + 24), 0.15, 0.7, 0.3), 0); place(y, bell(note(G4 + 24), 0.18, 0.8, 0.3), 0.07)
    return norm(fade(y, 0.0005, 0.05), -13.0)

def ui_deny():
    n = N(0.2); y = np.zeros(n); t = tarr(n)
    for at, m in ((0, E4), (0.08, C4)):
        place(y, warm_note(m, 0.12, 0.8) , at)
    return norm(fade(y, 0.001, 0.05), -15.0)

def upgrade():
    n = N(2.0); y = np.zeros(n)
    for i, (at, m) in enumerate([(0, C4 + 12), (0.1, E4 + 12), (0.2, G4 + 12), (0.3, C4 + 24), (0.4, E4 + 24)]):
        place(y, bell(note(m), 0.9, 0.6), at)
    for m in (C4 + 24, E4 + 24, G4 + 24):
        place(y, bell(note(m), 1.5, 0.45, 0.5), 0.55)
    return norm(fade(y, 0.0005, 0.3), -8.0)

def milestone():
    n = N(3.4); y = np.zeros(n)
    for at, m in [(0, C4 + 12), (0.14, G4 + 12), (0.28, C4 + 24), (0.42, E4 + 24), (0.56, G4 + 24)]:
        place(y, bell(note(m), 1.2, 0.55), at)
    for m, v in ((C4 + 24, 0.55), (E4 + 24, 0.45), (G4 + 24, 0.45), (C4 + 36, 0.3), (C4 + 12, 0.5)):
        place(y, bell(note(m), 2.8, v, 0.6), 0.75)
    # light shimmer tail (a diffuse echo of the chord)
    for k, d in enumerate((0.19, 0.31, 0.47)):
        y += 0.0; y[N(d):] += 0.18 * y[: len(y) - N(d)] * (0.6 ** k)
    return norm(fade(y, 0.0005, 0.5), -7.0)

def day_end():
    n = N(4.0); y = np.zeros(n)
    for at, m in [(0.0, G4 + 12), (0.7, E4 + 12), (1.4, D4 + 12), (2.1, C4 + 12)]:
        place(y, bell(note(m), 1.6, 0.5, 0.35), at)
    t = tarr(n)
    for m in (C4 - 12, G4 - 12, E4, G4):
        y += 0.18 * np.sin(TAU * note(m) * t) * np.minimum(t / 0.8, 1) * np.minimum((4.0 - t) / 1.2, 1)
    return norm(fade(y, 0.002, 0.4), -10.0)

# ---------- pad (48 s loop: every partial is an integer number of cycles) ----------
def pad():
    dur = 48; n = N(dur); t = tarr(n); r = rng_for("pad"); q = 1.0 / dur
    def snap(f): return round(f / q) * q
    voices = [(C4 - 24, 1.0), (G4 - 24, 0.7), (E4 - 12, 0.5), (G4 - 12, 0.45), (D4, 0.3), (C4, 0.25)]   # Cadd9 colour
    L = np.zeros(n); R = np.zeros(n)
    for vi, (m, a) in enumerate(voices):
        f0 = snap(note(m))
        sw = 0.5 + 0.5 * np.sin(TAU * (t / dur * (1 + vi % 3)) + r.random() * TAU)       # slow swell, integer cycles
        for det, side in ((-0.25, 0), (0.25, 1)):
            for h, ha in enumerate((1, 0.35, 0.15, 0.07), 1):
                f = snap(f0 * h) + det * h * 0.6 // q * q if False else snap(f0 * h) + det * h
                f = round(f / q) * q
                s = np.sin(TAU * f * t + r.random() * TAU) * ha * a * (0.4 + 0.6 * sw)
                if side == 0: L += s * 0.8; R += s * 0.35
                else: R += s * 0.8; L += s * 0.35
    s = stereo_from(L, R)
    return norm(s, -14.0)

# ---------- bird (call and wing rush) ----------
def bird_call():
    """Four quick falling whistles of a small songbird (3-5 kHz, above the gust bed's < 2.5 kHz).
    Each note: exponential downward sweep, 45 Hz FM vibrato (+-700 Hz), pitch jitter between notes,
    a weak 2nd harmonic, a second 'syrinx' voice 18 Hz away, breath noise, soft attack. Variant E of the
    14 Nov second pass (lowest '8-bit' and highest 'bird chirping' readings of five)."""
    r = rng_for("bird_call_E"); n = N(0.8); y = np.zeros(n)
    notes = ((.03, 4800, 3500, .09, .7), (.17, 4600, 3300, .09, .9), (.31, 4300, 3000, .11, 1.0), (.48, 4000, 2800, .14, .8))
    for i, (at, f0, f1, dur, a) in enumerate(notes):
        j = 1 + 0.06 * (r.random() - 0.5) * 2
        m = N(dur); t = tarr(m); p = t / dur
        f = (f1 + (f0 - f1) * np.exp(-2.0 * p)) * j + 700 * np.sin(TAU * 45 * (1 + .15 * i) * t + r.random() * 6) * np.sin(np.pi * p)
        ph = np.cumsum(TAU * f / SR)
        s = np.sin(ph) + 0.05 * np.sin(2 * ph + .5)
        s += 0.45 * np.sin(np.cumsum(TAU * (f + 18) / SR))
        s += 0.2 * band(noise(m, r), 2500, 7000, 2)
        e = np.minimum(t / 0.006, 1) * np.minimum((dur - t) / 0.03, 1) * (0.7 + 0.3 * np.sin(np.pi * p))
        place(y, s * e * a, at)
    return norm(fade(y, 0.006, 0.05), -11.0)

def bird_pass():
    """Soft wing rush ~0.55 s: feathery band noise with a wing-beat flutter, passing by (pitch eases down)."""
    r = rng_for("bird_pass"); n = N(0.6); t = tarr(n); p = t / t[-1]; base = noise(n, r); y = np.zeros(n)
    cen = 2600 * 2.0 ** (-0.9 * p)                                  # eases down as it passes
    for c in [500, 900, 1600, 2800, 5000]:
        y += band(base, c * 0.6, c * 1.5, 2) * np.exp(-0.5 * (np.log2(cen / c) / 1.1) ** 2)
    flut = 0.72 + 0.28 * np.sin(TAU * (11 + 3 * p) * t + 0.5)      # wing beats
    y *= flut * np.sin(np.pi * p) ** 2.2
    y += 0.25 * band(noise(n, r), 150, 450, 2) * np.sin(np.pi * p) ** 2   # soft air body
    return norm(fade(y, 0.02, 0.12), -10.0)

def flies_hum():
    """The hum of a swarm of small flies (N3), a 4 s loop. Twelve buzzing voices at 190 to 260 Hz, rich in harmonics,
    each with its own quick, irregular wobble in pitch and loudness (as each fly darts about). Every frequency and
    modulation completes whole cycles over the loop, so it repeats without a seam. earshot (27 Nov): ranked "a swarm
    of small flies buzzing, a thin high insect hum" z +4.7 (strong), sounds most like "a bee flying by" (z +4.2)."""
    r = rng_for("fb"); L = 4.0; n = N(L); t = tarr(n); y = np.zeros(n)
    for k in range(12):
        f0 = round(r.uniform(190.0, 260.0) * L) / L
        phase = TAU * f0 * t
        for _ in range(3):
            m = int(r.integers(16, 60)); dev = r.uniform(0.01, 0.03) * f0; ph = r.uniform(0, TAU)
            # integral of dev * sin(2 pi m t / L + ph): whole cycles over the loop, so the phase closes
            phase -= dev * L / m * (np.cos(TAU * m * t / L + ph) - np.cos(ph))
        amp = np.ones(n)
        nA = int(r.integers(2, 12)); amp *= 0.65 + 0.35 * np.sin(TAU * nA * t / L + r.uniform(0, TAU))
        nS = int(r.integers(1, 4)); amp *= 0.35 + 0.65 * np.sin(TAU * nS * t / L + r.uniform(0, TAU)) ** 2
        v = np.zeros(n)
        for h in range(1, 25):
            v += np.sin(h * phase) / h ** 0.9
        y += v * amp * r.uniform(0.5, 1.0)
    y = band(y, 200, 6000, 3)
    return norm(y, -12.0)

def puffball_pop_cork():
    """The first puffball_pop (N2), replaced on 28 Nov by the softer take now called puffball_pop; kept for reference,
    not written by default. 0.6 s: a soft cork-like pop (a body sliding from 520 to 300 Hz over about 25 ms, gone
    in 50 ms) and then the spores breathing out (airy noise centred near 900 Hz, easing down to 450 Hz, swelling over
    20 ms and fading over 0.2 s). Peak -9 dBFS like cut_done. earshot (28 Nov), picked from seven candidates (plain
    noise bursts read "a snare hit" z +5 and more, with "gunshot" and "explosion" strong): describe "a snare hit" z +4.4
    (nearest), "a wooden block hit" +3.0, "a cork pop" +2.6 (plausible), "a bubble pop" +2.3, "a gunshot" +2.25 (weak);
    AudioSet top label "Burst, pop"; match "a soft pop, like a cork popping" weak (z +2.0, the best of the seven);
    measure -27.7 LUFS, true peak -9.0 dBTP, attack 3 ms, decay 240 ms."""
    r = rng_for("pe"); n = N(0.6); t = tarr(n); p = t / t[-1]
    f = 300 + 220 * np.exp(-t / 0.025)
    pop = np.sin(TAU * np.cumsum(f) / SR) * env_ad(n, 0.002, 0.05, 3.0)
    air = pink(n, r); breath = np.zeros(n)
    cen = 900 * 0.5 ** p                                               # the exhale darkens as it fades
    for c in [250, 450, 800, 1300, 2200]:
        breath += band(air, c * 0.65, c * 1.5, 2) * np.exp(-0.5 * (np.log2(cen / c) / 0.9) ** 2)
    breath *= env_ad(n, 0.02, 0.2, 2.0)
    pk = lambda x: x / (np.max(np.abs(x)) + 1e-12)
    y = pk(pop) + 0.45 * pk(breath)
    return norm(fade(y, 0.002, 0.08), -9.0)

def puffball_pop():
    """A puffball bursting (N2), the overseer's choice of 28 Nov (it was puffball_pop_soft, the best of 23 softer takes;
    none put "a puff of air" or "a cork pop" above "a snare hit"). A bubble-like chirp rising 600 -> 1100 Hz (10 ms onset,
    gone in 40 ms) and an airy puff after it (band noise centred 1.2 kHz easing to 600 Hz, nothing under 300 Hz, 30 ms
    in, 0.25 s out). earshot: match "a puff of air" strong z +3.2 (would rank #3 of 322, after "a snare hit" +3.4 and "a
    snare roll" +3.2), "a fast whoosh" +3.2, "a gunshot" +1.8 (no match), "a cork pop" +1.5; attack 8 ms, decay 361 ms,
    brightness 1.7 kHz. (Taking the highs out made it worse: muffled low bursts read "a gunshot" z +2.8 to +4.0.)
    Level: peak -13 dBFS, set to the first take's loudness (at -9 it measured -23.9 LUFS, 3.8 dB over the old -27.7);
    with the in-game volumes (the pop 0.9, cut_clean and the deposit chime 0.7) its first 0.24 s sit between cut_clean
    and the deposit chime (see Art/Audio/README.md)."""
    r = rng_for("p5a"); n = N(0.6); t = tarr(n)
    f = 600 + 500 * (1 - np.exp(-t / 0.02))
    pop = np.sin(TAU * np.cumsum(f) / SR) * env_ad(n, 0.010, 0.04, 3.0)
    p = t / t[-1]
    air = pink(n, r); breath = np.zeros(n)
    cen = 1200 * 0.5 ** p
    for c in [450, 750, 1200, 1900, 3000]:
        breath += band(air, c * 0.65, c * 1.5, 2) * np.exp(-0.5 * (np.log2(cen / c) / 0.9) ** 2)
    breath = band(breath * env_ad(n, 0.03, 0.25, 2.0), 300, None, 3)
    pk = lambda x: x / (np.max(np.abs(x)) + 1e-12)
    return norm(fade(pk(pop) + 0.8 * pk(breath), 0.003, 0.08), -13.0)

def puff_launch():
    """The puff shot leaving the ant (N2b): a soft springy pop, no noise. A rounded body that springs up from 140 to 380 Hz
    (time constant 50 ms) with a damped 11 Hz wobble in pitch (the spring), 15 ms onset, gone in about 0.1 s. 0.35 s, peak
    -15 dBFS (under puffball_pop: it plays at the ant). earshot (28 Nov, the best of four takes): nearest "a bubble pop"
    z +3.7 (strong), "a cork pop" +3.0, "a liquid bloop" +3.0, "a snare hit" +1.4 (no match: the first take, with an
    airy breath, read "a snare hit" +4.3); "a soft springy pop" itself +0.7 in every take (no such entry reads near)."""
    n = N(0.35); t = tarr(n)
    spring = np.exp(-t / 0.06) * np.sin(TAU * 11 * t)
    f = 140 + 240 * (1 - np.exp(-t / 0.05)) * (1 + 0.35 * spring)
    body = np.sin(TAU * np.cumsum(f) / SR) * env_ad(n, 0.015, 0.10, 3.0)
    return norm(fade(body, 0.006, 0.06), -15.0)

def bird_alarm():
    """The bird startled by a puff shot (N2b): a short alarm, higher and more broken than bird_call. Seven quick harsh
    chips (5.2 to 6.6 kHz, 18 to 34 ms, each falling a little), at uneven gaps, roughened by a 70 Hz flutter and breath
    noise, louder in the middle. 0.5 s, peak -11 dBFS like bird_call."""
    r = rng_for("bird_alarm"); n = N(0.5); y = np.zeros(n)
    at = 0.01
    for i in range(7):
        dur = r.uniform(0.018, 0.034); m = N(dur); t = tarr(m); p = t / dur
        f0 = r.uniform(5600, 6600); f = f0 * (1 - 0.18 * p) + 300 * np.sin(TAU * 90 * t)
        ph = np.cumsum(TAU * f / SR)
        s = np.sin(ph) + 0.35 * np.sin(2 * ph + 0.3) + 0.3 * band(noise(m, r), 3500, 9000, 2)
        s *= 0.6 + 0.4 * np.sign(np.sin(TAU * 70 * t))          # the flutter: broken, rasping
        e = np.minimum(t / 0.003, 1) * np.minimum((dur - t) / 0.008, 1)
        a = 0.6 + 0.4 * np.sin(np.pi * (i + 0.5) / 7)
        place(y, s * e * a, at)
        at += dur + r.uniform(0.02, 0.06)
        if at > 0.45: break
    return norm(fade(y, 0.003, 0.03), -11.0)

def puffball_breath():
    """A whole puffball breathing out its spores (N2c): a very soft "pff". 0.55 s of breathy air (pink noise in bands round
    a centre easing from 1.6 kHz to 800 Hz, 350 Hz to 3.5 kHz), swelling in and out (sin^2), no onset. Peak -24 dBFS,
    played at BreathVolume 0.12 and only within about 12 m (PlayOneShotAtRange): under a footstep (step_01 peaks -27 dBFS,
    played at 0.18). earshot (29 Nov, the best of four takes): "a short swish" z +4.0 (strong), "a fast whoosh" +3.6, "a
    quick swipe" +3.6; "a snare hit" +2.1 (the first take, with a quick onset and a lip, read "a snare hit" +4.1)."""
    r = rng_for("bb"); n = N(0.55); t = tarr(n); p = t / t[-1]
    air = pink(n, r); y = np.zeros(n)
    cen = 1600 * (800 / 1600) ** p
    for c in [500, 800, 1300, 2000, 3200]:
        y += band(air, c * 0.7, c * 1.4, 2) * np.exp(-0.5 * (np.log2(cen / c) / 0.9) ** 2)
    y = band(y, 350, 3500, 3) * np.sin(np.pi * np.minimum(t / 0.55, 1)) ** 2
    return norm(fade(y, 0.01, 0.08), -24.0)

# ---------- main ----------
def main():
    os.makedirs(OUT, exist_ok=True)
    only = [a for a in sys.argv[2:]]
    if only:
        for name in only:
            write(name, globals()[name]())
        print("done ->", os.path.abspath(OUT), only)
        return
    write("wind_calm_loop", wind_calm()); write("wind_gust_loop", wind_gust())
    write("gust_warning", gust_warning()); write("leaves_rustle_loop", leaves_rustle())
    for i in range(1, 7): write(f"step_{i:02d}", step(i))
    for fn in (cut_loop, cut_done, cut_clean, cut_refused, pickup, send_home, shift_whoosh, deposit, blown_off, grip, stamina_low,
               ui_move, ui_confirm, ui_deny, upgrade, milestone, day_end):
        write(fn.__name__, fn())
    write("ambient_pad_loop", pad())
    write("bird_call", bird_call()); write("bird_pass", bird_pass())
    write("flies_hum", flies_hum())
    write("puffball_pop", puffball_pop())
    write("puff_launch", puff_launch()); write("bird_alarm", bird_alarm())
    write("puffball_breath", puffball_breath())
    print("done ->", os.path.abspath(OUT))

if __name__ == "__main__":
    main()
