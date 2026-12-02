"""Jelly Drift audio generator.

Synthesises every sound and music track in the game from scratch so the whole
soundscape shares one palette: a dark, bioluminescent deep sea.

  * music_menu.wav       slow drone, glass celesta, distant whale song
  * music_deep_sea.wav   soft heartbeat pulse, glowing arpeggios, bubble hats
  * sfx_flap.wav         jellyfish bell contraction (water push, bloop, bubbles)
  * sfx_pearl.wav        pearl chime
  * sfx_milestone.wav    every 10 pearls: rising sparkle
  * sfx_crash.wav        soft gel impact dissolving into bubbles
  * sfx_gameover.wav     descending glass sting over a fading pad
  * sfx_ui_click.wav     bubble pop
  * sfx_ui_hover.wav     water-drop bloop
  * sfx_start.wav        sonar ping and dive whoosh
  * sfx_puffer.wav / sfx_squid.wav / sfx_debris.wav   hazard cues

Needs numpy:   py -3 tools/gen_audio.py
Music loops are rendered circularly (reverb/delay tails wrap to the start), so they
loop seamlessly.
"""

import os
import wave

import numpy as np

SR = 44100
OUT = os.path.normpath(os.path.join(os.path.dirname(__file__), "..", "assets", "audio"))
rng = np.random.default_rng(20261201)
TAU = 2.0 * np.pi


# ----------------------------------------------------------------------------
# Basic building blocks
# ----------------------------------------------------------------------------
def mtof(m):
    return 440.0 * 2.0 ** ((np.asarray(m, dtype=float) - 69.0) / 12.0)


def samples(dur):
    return int(round(dur * SR))


def tvec(n):
    return np.arange(n) / SR


def osc(freq, n, phase=0.0):
    """Sine oscillator; freq may be a scalar or a per-sample array."""
    f = np.broadcast_to(np.asarray(freq, dtype=float), (n,))
    ph = phase + TAU * np.cumsum(f) / SR
    return np.sin(ph)


def sweep(f0, f1, n, curve="exp"):
    u = np.linspace(0.0, 1.0, n)
    if curve == "exp":
        return f0 * (f1 / f0) ** u
    return f0 + (f1 - f0) * u


def env_ar(n, attack, decay):
    """Fast linear attack, exponential decay (decay = time constant)."""
    t = tvec(n)
    a = np.clip(t / max(attack, 1e-4), 0.0, 1.0)
    return a * np.exp(-np.maximum(t - attack, 0.0) / decay)


def env_swell(n, attack, release):
    """Smooth raised-cosine fade in and fade out (for pads)."""
    e = np.ones(n)
    na, nr = min(samples(attack), n // 2), min(samples(release), n // 2)
    if na > 0:
        e[:na] = 0.5 - 0.5 * np.cos(np.linspace(0, np.pi, na))
    if nr > 0:
        e[-nr:] *= 0.5 + 0.5 * np.cos(np.linspace(0, np.pi, nr))
    return e


def fft_filter(x, lo=None, hi=None, order=2, circular=False):
    """Zero-phase Butterworth-shaped filter in the frequency domain.
    circular=True keeps the length (perfect for loops); otherwise the signal is
    padded so nothing wraps around."""
    x = np.asarray(x, dtype=float)
    pad = 0 if circular else samples(0.25)
    n = x.shape[-1] + pad
    X = np.fft.rfft(x, n=n, axis=-1)
    f = np.fft.rfftfreq(n, 1.0 / SR)
    H = np.ones_like(f)
    if hi is not None:
        H *= 1.0 / np.sqrt(1.0 + (f / hi) ** (2 * order))
    if lo is not None:
        H *= 1.0 / np.sqrt(1.0 + (lo / np.maximum(f, 1e-3)) ** (2 * order))
    y = np.fft.irfft(X * H, n=n, axis=-1)
    return y[..., : x.shape[-1]]


def svf(x, fc, q=0.7, mode="band"):
    """Chamberlin state-variable filter with a time-varying cutoff (short SFX only)."""
    n = len(x)
    fc = np.broadcast_to(np.asarray(fc, dtype=float), (n,))
    f = 2.0 * np.sin(np.pi * np.minimum(fc, SR / 6.5) / SR)
    damp = 1.0 / q
    low = band = 0.0
    out = np.empty(n)
    for i in range(n):
        high = x[i] - low - damp * band
        band += f[i] * high
        low += f[i] * band
        out[i] = band if mode == "band" else (low if mode == "low" else high)
    return out


def noise(n):
    return rng.standard_normal(n)


def brown(n):
    """Periodic brown noise (1/f^2 power) built in the frequency domain so it loops cleanly."""
    X = np.fft.rfft(rng.standard_normal(n))
    f = np.fft.rfftfreq(n, 1.0 / SR)
    X *= 1.0 / np.maximum(f, 20.0)
    b = np.fft.irfft(X, n=n)
    return b / (np.max(np.abs(b)) + 1e-9)


def pan2(x, p):
    """Equal-power pan, p in [-1, 1]."""
    a = (p + 1.0) * np.pi / 4.0
    return np.vstack([x * np.cos(a), x * np.sin(a)])


def add_at(buf, sig, start, wrap=False):
    """Mix sig into buf (mono or stereo) at sample index start."""
    sig = np.atleast_2d(sig) if buf.ndim == 2 else sig
    L = buf.shape[-1]
    n = sig.shape[-1]
    start = int(start)
    if wrap:
        idx = (start + np.arange(n)) % L
        if buf.ndim == 2:
            for c in range(buf.shape[0]):
                np.add.at(buf[c], idx, sig[c % sig.shape[0]])
        else:
            np.add.at(buf, idx, sig)
        return
    if start >= L:
        return
    end = min(L, start + n)
    if buf.ndim == 2:
        buf[:, start:end] += sig[:, : end - start]
    else:
        buf[start:end] += sig[: end - start]


def make_ir(dur, decay, damp_hz=2500.0, predelay=0.015, seed=1):
    """Dark, watery reverb impulse response (highs die faster than lows)."""
    r = np.random.default_rng(seed)
    n = samples(dur)
    t = tvec(n)
    w = r.standard_normal(n)
    low = fft_filter(w, hi=damp_hz, order=1)
    high = w - low
    ir = low * np.exp(-t / decay) + 0.5 * high * np.exp(-t / (decay * 0.3))
    pd = samples(predelay)
    ir = np.concatenate([np.zeros(pd), ir])[:n]
    ir[pd: pd + samples(0.01)] *= np.linspace(0, 1, samples(0.01))
    return ir / np.sqrt(np.sum(ir ** 2))


def reverb(x, wet, dur=2.5, decay=0.9, damp_hz=2500.0, circular=False):
    """Stereo reverb. x mono -> stereo out. circular=True for seamless loops."""
    mono = x.ndim == 1
    src = np.vstack([x, x]) if mono else x
    irs = [make_ir(dur, decay, damp_hz, seed=11), make_ir(dur, decay, damp_hz, seed=29)]
    out = np.empty_like(src) if circular else np.zeros((2, src.shape[1] + samples(dur)))
    for c in range(2):
        if circular:
            L = src.shape[1]
            ir = np.zeros(L)
            ir[: min(L, len(irs[c]))] = irs[c][:L]
            y = np.fft.irfft(np.fft.rfft(src[c]) * np.fft.rfft(ir), n=L)
            out[c] = src[c] * (1.0 - wet) + y * wet
        else:
            n = src.shape[1] + len(irs[c])
            y = np.fft.irfft(np.fft.rfft(src[c], n) * np.fft.rfft(irs[c], n), n)
            out[c, : src.shape[1]] += src[c] * (1.0 - wet)
            out[c] += y[: out.shape[1]] * wet
    return out


def pingpong(x, delay_s, fb, mix, taps=6):
    """Circular stereo ping-pong delay for loop buses (x is stereo)."""
    d = samples(delay_s)
    mono = 0.5 * (x[0] + x[1])
    out = x.copy()
    g = mix
    for k in range(1, taps + 1):
        ch = (k + 1) % 2
        out[ch] += np.roll(mono, k * d) * g
        g *= fb
    return out


def trim_silence(x, thresh=1e-4):
    a = np.max(np.abs(np.atleast_2d(x)), axis=0)
    idx = np.nonzero(a > thresh)[0]
    end = idx[-1] + samples(0.01) if len(idx) else len(a)
    return x[..., :end]


def fade_tail(x, dur=0.04):
    n = min(samples(dur), x.shape[-1])
    x = x.copy()
    x[..., -n:] *= np.linspace(1, 0, n)
    return x


def write_wav(name, x, peak=0.89):
    x = np.asarray(x, dtype=float)
    x = x / (np.max(np.abs(x)) + 1e-12) * peak
    data = np.clip(np.round(x * 32767), -32768, 32767).astype("<i2")
    ch = 1 if data.ndim == 1 else data.shape[0]
    frames = data if ch == 1 else data.T.reshape(-1)
    path = os.path.join(OUT, name)
    with wave.open(path, "wb") as w:
        w.setnchannels(ch)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(frames.tobytes())
    print(f"  {name:22s} {ch}ch {data.shape[-1] / SR:6.2f}s")


# ----------------------------------------------------------------------------
# Instruments
# ----------------------------------------------------------------------------
def bubble(f0=None, dur=None, level=1.0):
    """Single rising bubble 'blip' (a resonating air pocket rises in pitch)."""
    f0 = f0 if f0 is not None else rng.uniform(700, 2200)
    dur = dur if dur is not None else rng.uniform(0.025, 0.06)
    n = samples(dur)
    f = f0 * (1.0 + 1.4 * np.linspace(0, 1, n) ** 1.6)
    e = env_ar(n, 0.002, dur * 0.35)
    return osc(f, n) * e * level


def glass_bell(freq, dur=1.6, decay=0.55, bright=1.6, ratio=3.5):
    """Soft FM 'glass celesta' - the glow of bioluminescence."""
    n = samples(dur)
    t = tvec(n)
    idx = bright * np.exp(-t / (decay * 0.22))
    mod = idx * np.sin(TAU * freq * ratio * t)
    car = np.sin(TAU * freq * t + mod)
    shimmer = 0.18 * np.sin(TAU * freq * 2.76 * t) * np.exp(-t / (decay * 0.25))
    sub = 0.25 * np.sin(TAU * freq * 0.5 * t) * np.exp(-t / (decay * 1.4))
    e = np.clip(t / 0.003, 0, 1) * np.exp(-t / decay)
    return (car + shimmer + sub) * e


def pad_note(freq, dur, attack=1.2, release=1.5, detune=7.0, harmonics=6, seed=0):
    """Warm, slowly breathing pad voice. Returns stereo (2, n)."""
    n = samples(dur)
    t = tvec(n)
    r = np.random.default_rng(seed)
    out = np.zeros((2, n))
    for c, cents in enumerate((-detune, detune)):
        drift = 1.0 + (3.0 / 1200.0) * np.sin(TAU * r.uniform(0.1, 0.22) * t + r.uniform(0, TAU))
        f = freq * 2 ** (cents / 1200.0) * drift
        ph = TAU * np.cumsum(f) / SR + r.uniform(0, TAU)
        v = np.zeros(n)
        for k in range(1, harmonics + 1):
            if freq * k > 6000:
                break
            v += np.sin(k * ph) / (k ** 2.0)
        swell = 0.85 + 0.15 * np.sin(TAU * r.uniform(0.15, 0.3) * t + r.uniform(0, TAU))
        out[c] = v * swell
    return out * env_swell(n, attack, release)


def sub_hit(freq, dur=0.9, decay=0.38):
    n = samples(dur)
    t = tvec(n)
    v = np.sin(TAU * freq * t) + 0.3 * np.sin(TAU * freq * 2 * t)
    return v * np.clip(t / 0.012, 0, 1) * np.exp(-t / decay)


def soft_kick(dur=0.5):
    n = samples(dur)
    f = 42.0 + 85.0 * np.exp(-tvec(n) / 0.035)
    v = osc(f, n) * env_ar(n, 0.003, 0.17)
    return fft_filter(v, hi=900.0)


def sonar_ping(freq=1320.0, dur=1.6):
    n = samples(dur)
    t = tvec(n)
    v = np.sin(TAU * freq * t) + 0.25 * np.sin(TAU * freq * 1.5 * t) * np.exp(-t / 0.08)
    return v * np.clip(t / 0.004, 0, 1) * np.exp(-t / 0.28)


def whale_call(dur=3.2, base=190.0, shape=(1.0, 1.65, 1.25, 0.9), seed=0):
    """Distant whale song: gliding, vibrato'd, formant-filtered moan."""
    r = np.random.default_rng(seed)
    n = samples(dur)
    t = tvec(n)
    pts = np.array(shape) * base
    xs = np.linspace(0, 1, len(pts))
    u = np.linspace(0, 1, n)
    f = np.exp(np.interp(u, xs, np.log(pts)))
    vib = 1.0 + 0.012 * np.sin(TAU * 4.6 * t) * np.clip(t / 0.8, 0, 1)
    ph = TAU * np.cumsum(f * vib) / SR
    v = np.zeros(n)
    for k, a in ((1, 1.0), (2, 0.45), (3, 0.22), (4, 0.1)):
        v += a * np.sin(k * ph)
    breath = fft_filter(r.standard_normal(n), lo=300, hi=1200) * 0.08
    v = fft_filter(v + breath, hi=1400.0)
    return v * env_swell(n, dur * 0.3, dur * 0.45)


def lead_line(notes, bpm, total_beats, glide=0.07, level=1.0):
    """Soft legato sine lead with portamento + delayed vibrato. notes=[(beat, beats, midi)]"""
    spb = 60.0 / bpm
    n = samples(total_beats * spb)
    freq = np.zeros(n)
    amp = np.zeros(n)
    prev_f = None
    for beat, length, m in notes:
        s, e = samples(beat * spb), min(n, samples((beat + length) * spb))
        f = float(mtof(m))
        seg = np.full(e - s, f)
        g = min(samples(glide), e - s)
        if prev_f is not None and g > 0:
            seg[:g] = prev_f * (f / prev_f) ** np.linspace(0, 1, g)
        tt = tvec(e - s)
        vib = 1.0 + 0.006 * np.sin(TAU * 5.2 * tt) * np.clip((tt - 0.25) / 0.4, 0, 1)
        freq[s:e] = seg * vib
        na = min(samples(0.05), e - s)
        nr = min(samples(0.09), e - s)
        a = np.ones(e - s) * (0.9 if length < 1 else 1.0)
        a[:na] *= np.linspace(0.55, 1.0, na)
        a[-nr:] *= np.linspace(1.0, 0.7, nr)
        amp[s:e] = a
        prev_f = f
    # smooth amplitude so gaps fade instead of clicking
    k = samples(0.03)
    amp = np.convolve(amp, np.ones(k) / k, mode="same")
    freq[freq == 0] = 220.0
    ph = TAU * np.cumsum(freq) / SR
    v = np.sin(ph) + 0.18 * np.sin(2 * ph) + 0.05 * np.sin(3 * ph)
    return v * amp * level


# ----------------------------------------------------------------------------
# Music
# ----------------------------------------------------------------------------
def render_gameplay():
    """'Current Drift' - 16 bars @ 90 BPM in D dorian, seamless loop."""
    bpm = 90.0
    spb = 60.0 / bpm
    bars = 16
    L = samples(bars * 4 * spb)
    beat = lambda b: samples(b * spb)

    chords = [  # (bass midi, pad voicing)
        (38, [50, 53, 57, 60, 64]),   # Dm9
        (34, [46, 50, 53, 57, 60]),   # Bbmaj9
        (41, [48, 53, 57, 60, 64]),   # Fmaj7
        (36, [48, 52, 55, 57, 62]),   # C6/9
    ]

    pads = np.zeros((2, L))
    bass = np.zeros(L)
    drums = np.zeros(L)
    hats = np.zeros((2, L))
    arp = np.zeros((2, L))
    lead = np.zeros(L)
    fx = np.zeros(L)

    for bar in range(bars):
        root, voicing = chords[(bar // 2) % 4]
        start_b = bar * 4
        # Pads: one long note per chord (2 bars), overlapping so changes breathe
        if bar % 2 == 0:
            for i, m in enumerate(voicing):
                v = pad_note(float(mtof(m)), 8 * spb + 1.4, attack=1.1, release=1.6, seed=bar * 7 + i)
                add_at(pads, v * (0.9 if i else 1.0), beat(start_b) - samples(0.3), wrap=True)
        # Sub-bass "heartbeat of the deep": dum ... da-dum
        for b, lvl in ((0.0, 1.0), (1.5, 0.55), (2.5, 0.8)):
            add_at(bass, sub_hit(float(mtof(root))) * lvl, beat(start_b + b), wrap=True)
        # Muffled pulse on 1 and 3, little pickup at the end of each phrase
        for b in (0.0, 2.0):
            add_at(drums, soft_kick(), beat(start_b + b), wrap=True)
        if bar % 4 == 3:
            add_at(drums, soft_kick() * 0.5, beat(start_b + 3.5), wrap=True)
        # Bubble 'hats' on swung 8ths, a few extra 16ths
        for e8 in range(8):
            b = start_b + e8 * 0.5 + (0.08 if e8 % 2 else 0.0)
            lvl = 0.55 if e8 % 2 else 0.3
            p = rng.uniform(-0.6, 0.6)
            add_at(hats, pan2(bubble(rng.uniform(1600, 3200), level=lvl), p), beat(b), wrap=True)
            if rng.random() < 0.22:
                add_at(hats, pan2(bubble(rng.uniform(2200, 4200), level=0.25), -p), beat(b + 0.25), wrap=True)
        # Glowing arpeggio (enters gently, fuller in the second half)
        tones = [m + 24 for m in voicing[1:]]
        pattern = [0, 1, 2, 3, 2, 1, 3, 2] if bar % 2 == 0 else [1, 2, 3, 2, 0, 2, 1, 3]
        arp_lvl = 0.45 + 0.55 * min(1.0, bar / 8.0)
        for e8, idx in enumerate(pattern):
            m = tones[idx] - (12 if (bar % 4 == 1 and e8 >= 4) else 0)
            v = glass_bell(float(mtof(m)), dur=1.3, decay=0.42, bright=1.2) * arp_lvl * (1.0 if e8 % 2 == 0 else 0.7)
            add_at(arp, pan2(v, 0.35 if e8 % 2 else -0.35), beat(start_b + e8 * 0.5), wrap=True)

    # Lead melody over the second half
    melody = [
        (0, 1.5, 69), (1.5, 0.5, 72), (2, 2.5, 74), (4.5, 0.5, 76), (5, 1.5, 77), (6.5, 0.5, 76), (7, 1, 74),
        (8, 1.5, 74), (9.5, 0.5, 72), (10, 3, 77), (13, 0.5, 76), (13.5, 0.5, 74), (14, 2, 72),
        (16, 1.5, 69), (17.5, 0.5, 72), (18, 2, 76), (20, 1.5, 79), (21.5, 0.5, 77), (22, 2, 76),
        (24, 3, 74), (27, 1, 72), (28, 2, 67), (30, 1.8, 69),
    ]
    line = lead_line(melody, bpm, 32)
    add_at(lead, line, beat(32), wrap=True)
    # Soft echo of the melody an octave lower in the first half (call & answer)
    echo = lead_line([(b, l, m - 12) for b, l, m in melody[:13]], bpm, 16) * 0.45
    add_at(lead, echo, beat(8), wrap=True)

    # Distant sonar pings mark the phrases
    for b in (0, 16, 32, 48):
        add_at(fx, sonar_ping(1320.0) * 0.5, beat(b + 0.02), wrap=True)

    # Water bed: slow, rolling current
    t = tvec(L)
    Ldur = L / SR
    bed = fft_filter(brown(L), hi=380.0, circular=True)
    bed *= 0.75 + 0.25 * np.sin(TAU * (3.0 / Ldur) * t)
    bed = np.vstack([bed, np.roll(bed, samples(0.37))])

    # Buses
    pads = fft_filter(pads, hi=1900.0, circular=True)
    pads = reverb(pads, wet=0.45, dur=4.0, decay=1.6, damp_hz=1800, circular=True)
    arp = pingpong(arp, delay_s=spb * 0.75, fb=0.42, mix=0.38)
    arp = fft_filter(arp, lo=350.0, hi=7000.0, circular=True)
    arp = reverb(arp, wet=0.5, dur=3.5, decay=1.3, damp_hz=3000, circular=True)
    lead = reverb(fft_filter(lead, hi=2600, circular=True), wet=0.45, dur=4.0, decay=1.5, circular=True)
    fx = reverb(fft_filter(fx, lo=500, circular=True), wet=0.85, dur=4.0, decay=1.8, damp_hz=2200, circular=True)
    hats = reverb(hats, wet=0.35, dur=2.0, decay=0.6, circular=True)
    bass = fft_filter(bass, hi=260.0, circular=True)
    drums = fft_filter(drums, hi=700.0, circular=True)

    mix = (pads * 0.42 + arp * 0.20 + lead * 0.17 + fx * 0.10
           + hats * 0.16 + np.vstack([bass, bass]) * 0.42 + np.vstack([drums, drums]) * 0.40 + bed * 0.10)
    mix = np.tanh(mix / (np.max(np.abs(mix)) + 1e-9) * 1.25)
    write_wav("music_deep_sea.wav", mix, peak=0.86)


def render_menu():
    """'Abyss Lullaby' - 8 bars @ 63 BPM, D minor, seamless loop."""
    bpm = 63.0
    spb = 60.0 / bpm
    L = samples(32 * spb)
    beat = lambda b: samples(b * spb)
    chords = [
        (26, [50, 57, 60, 64, 65]),   # Dm(add9)
        (22, [46, 53, 57, 60, 62]),   # Bbmaj7
        (19, [43, 50, 53, 57, 58]),   # Gm9 (no 3rd doubled)
        (21, [45, 50, 52, 57, 60]),   # Asus4 -> drifts home
    ]
    pads = np.zeros((2, L))
    drone = np.zeros(L)
    bells = np.zeros((2, L))
    whales = np.zeros((2, L))
    bubbles = np.zeros((2, L))
    fx = np.zeros(L)

    for ci, (root, voicing) in enumerate(chords):
        sb = ci * 8
        for i, m in enumerate(voicing):
            v = pad_note(float(mtof(m)), 8 * spb + 3.0, attack=2.6, release=3.0, detune=9.0, seed=100 + ci * 7 + i)
            add_at(pads, v, beat(sb) - samples(1.2), wrap=True)
        d = pad_note(float(mtof(root + 12)), 8 * spb + 3.0, attack=2.5, release=3.0, detune=4.0, harmonics=3, seed=ci)
        add_at(drone, d[0] + d[1], beat(sb) - samples(1.2), wrap=True)

    melody = [
        (0, 2, 74), (2, 1, 69), (3, 1, 72), (4, 3, 76), (7, 1, 74),
        (8, 2, 77), (10, 1, 74), (11, 1, 69), (12, 4, 72),
        (16, 2, 70), (18, 1, 74), (19, 1, 77), (20, 3, 81), (23, 1, 79),
        (24, 2, 76), (26, 2, 74), (28, 4, 69),
    ]
    for i, (b, length, m) in enumerate(melody):
        v = glass_bell(float(mtof(m)), dur=3.0, decay=1.1, bright=1.4, ratio=3.5)
        add_at(bells, pan2(v, -0.25 + 0.5 * (i % 2)), beat(b), wrap=True)
        if length >= 2:  # a soft octave-up sparkle answers the long notes
            v2 = glass_bell(float(mtof(m + 12)), dur=2.0, decay=0.6, bright=0.9) * 0.3
            add_at(bells, pan2(v2, 0.5 - (i % 2)), beat(b + 0.5), wrap=True)

    add_at(whales, pan2(whale_call(3.6, 180.0, (1.0, 1.6, 1.3, 0.85), seed=3), -0.5), beat(9), wrap=True)
    add_at(whales, pan2(whale_call(4.2, 130.0, (1.2, 1.0, 1.45, 1.1, 0.8), seed=8), 0.55), beat(25), wrap=True)

    for _ in range(46):
        b = rng.uniform(0, 32)
        p = rng.uniform(-0.8, 0.8)
        burst = rng.integers(1, 4)
        for k in range(burst):
            add_at(bubbles, pan2(bubble(rng.uniform(500, 1800), level=rng.uniform(0.2, 0.5)), p),
                   beat(b) + samples(k * rng.uniform(0.04, 0.12)), wrap=True)

    for b in (4, 20):
        add_at(fx, sonar_ping(990.0, 2.0) * 0.6, beat(b), wrap=True)

    t = tvec(L)
    Ldur = L / SR
    bed = fft_filter(brown(L), hi=300.0, circular=True)
    bed *= 0.7 + 0.3 * np.sin(TAU * (2.0 / Ldur) * t)
    bed = np.vstack([bed, np.roll(bed, samples(0.53))])

    pads = reverb(fft_filter(pads, hi=1500.0, circular=True), wet=0.55, dur=5.0, decay=2.2, damp_hz=1500, circular=True)
    drone = fft_filter(drone, hi=220.0, circular=True)
    bells = pingpong(bells, delay_s=spb * 1.5, fb=0.4, mix=0.3)
    bells = reverb(fft_filter(bells, lo=250.0, circular=True), wet=0.6, dur=5.0, decay=2.0, damp_hz=2600, circular=True)
    whales = reverb(whales, wet=0.75, dur=5.0, decay=2.4, damp_hz=1200, circular=True)
    bubbles = reverb(bubbles, wet=0.5, dur=2.5, decay=0.9, circular=True)
    fx = reverb(fft_filter(fx, lo=500, circular=True), wet=0.9, dur=5.0, decay=2.2, damp_hz=2000, circular=True)

    mix = (pads * 0.45 + np.vstack([drone, drone]) * 0.30 + bells * 0.30 + whales * 0.26
           + bubbles * 0.10 + fx * 0.08 + bed * 0.14)
    mix = np.tanh(mix / (np.max(np.abs(mix)) + 1e-9) * 1.15)
    write_wav("music_menu.wav", mix, peak=0.84)


# ----------------------------------------------------------------------------
# Sound effects
# ----------------------------------------------------------------------------
def finish(x, wet=0.2, dur=1.2, decay=0.4, damp=3000.0, stereo=False):
    y = reverb(x, wet=wet, dur=dur, decay=decay, damp_hz=damp)
    y = y if stereo else 0.5 * (y[0] + y[1])
    return fade_tail(trim_silence(y, 8e-4 * np.max(np.abs(y))))


def sfx_flap():
    n = samples(0.45)
    t = tvec(n)
    # water pushed out of the bell: resonant noise swell
    fc = 260.0 + 300.0 * np.sin(np.pi * np.clip(t / 0.22, 0, 1)) ** 2
    push = svf(noise(n), fc, q=2.2) * env_ar(n, 0.025, 0.08)
    # body of the bell: soft low thump
    thump = osc(sweep(150, 60, n), n) * env_ar(n, 0.004, 0.055)
    # the "bloop" of the jelly contracting
    bloop = osc(60 + sweep(200, 340, n), n) * env_ar(n, 0.01, 0.07) * 0.35
    x = push * 1.1 + thump * 0.8 + bloop
    for at in (0.07, 0.13, 0.2):
        add_at(x, bubble(rng.uniform(900, 1700), level=0.16), samples(at + rng.uniform(-0.01, 0.01)))
    x = fft_filter(x, lo=45, hi=4500)
    write_wav("sfx_flap.wav", finish(x, wet=0.16, dur=0.6, decay=0.18), peak=0.86)


def sfx_score():
    x = np.zeros(samples(1.4))
    add_at(x, glass_bell(float(mtof(86)), dur=1.3, decay=0.38, bright=1.3), 0)          # D6
    add_at(x, glass_bell(float(mtof(93)), dur=1.2, decay=0.32, bright=1.0) * 0.7, samples(0.065))  # A6
    n = samples(0.6)
    t = tvec(n)
    sparkle = np.sin(TAU * 4700 * t) * np.exp(-t / 0.12) * (0.5 + 0.5 * np.sin(TAU * 23 * t)) * 0.12
    add_at(x, sparkle, samples(0.05))
    add_at(x, bubble(1300, 0.04, level=0.2), 0)
    write_wav("sfx_pearl.wav", finish(x, wet=0.32, dur=1.6, decay=0.5, damp=4500), peak=0.84)


def sfx_milestone():
    x = np.zeros(samples(2.2))
    scale = [74, 77, 79, 81, 84, 86, 89, 93]   # D minor pentatonic run upward
    for i, m in enumerate(scale):
        add_at(x, glass_bell(float(mtof(m)), dur=1.4, decay=0.45, bright=1.1) * (0.6 + 0.05 * i), samples(i * 0.055))
    for m in (62, 69, 74):
        pad = pad_note(float(mtof(m)), 1.8, attack=0.05, release=1.3, harmonics=4, seed=m)
        add_at(x, 0.12 * (pad[0] + pad[1]), 0)
    for i in range(10):
        add_at(x, bubble(rng.uniform(1200, 3000), level=0.12), samples(0.1 + i * 0.07))
    write_wav("sfx_milestone.wav", finish(x, wet=0.38, dur=2.0, decay=0.7, damp=5000), peak=0.82)


def sfx_crash():
    n = samples(1.9)
    t = tvec(n)
    x = np.zeros(n)
    # soft impact against something in the dark
    add_at(x, osc(sweep(100, 36, samples(0.4)), samples(0.4)) * env_ar(samples(0.4), 0.003, 0.11), 0)
    add_at(x, fft_filter(noise(samples(0.05)), hi=700) * env_ar(samples(0.05), 0.001, 0.012) * 0.8, 0)
    # wobbly gel squelch
    m = samples(0.5)
    tm = tvec(m)
    f = sweep(400, 120, m) * (1.0 + 0.16 * np.sin(TAU * 14.0 * tm))
    squelch = osc(f, m) * env_ar(m, 0.006, 0.13)
    squish = svf(noise(m), sweep(900, 260, m), q=3.0) * env_ar(m, 0.004, 0.09) * 0.9
    add_at(x, (squelch * 0.6 + squish), samples(0.015))
    # dissolving: fizz of tiny bubbles thinning out
    for _ in range(46):
        at = 0.12 + rng.exponential(0.35)
        if at > 1.6:
            continue
        lvl = 0.28 * np.exp(-at / 0.6) * rng.uniform(0.5, 1.0)
        add_at(x, bubble(rng.uniform(800, 3600), level=lvl), samples(at))
    hiss = fft_filter(noise(n), lo=3000, hi=7000) * np.clip((t - 0.08) / 0.1, 0, 1) * np.exp(-t / 0.4) * 0.07
    x += hiss
    # a faint, sinking glass tone
    g = glass_bell(float(mtof(62)), dur=1.4, decay=0.6, bright=0.7) * 0.22
    add_at(x, g, samples(0.06))
    write_wav("sfx_crash.wav", finish(fft_filter(x, lo=30), wet=0.3, dur=1.6, decay=0.55, damp=2500), peak=0.88)


def sfx_gameover():
    x = np.zeros((2, samples(4.6)))
    for m in (50, 53, 57, 62):
        add_at(x, pad_note(float(mtof(m)), 3.8, attack=0.4, release=2.8, detune=8.0, harmonics=5, seed=m) * 0.35, 0)
    add_at(x, np.vstack([sub_hit(float(mtof(38)), 1.6, 0.6)] * 2) * 0.6, 0)
    for i, (at, m) in enumerate(((0.0, 81), (0.32, 77), (0.64, 74), (1.15, 69))):
        v = glass_bell(float(mtof(m)), dur=2.8, decay=0.7 if i < 3 else 1.3, bright=1.3)
        add_at(x, pan2(v * (0.75 if i < 3 else 0.9), (-0.3, 0.3, -0.15, 0.0)[i]), samples(at))
    for _ in range(14):
        at = rng.uniform(1.3, 3.2)
        add_at(x, pan2(bubble(rng.uniform(500, 1400), level=rng.uniform(0.1, 0.25)), rng.uniform(-0.7, 0.7)), samples(at))
    y = reverb(fft_filter(x, hi=6000), wet=0.42, dur=3.5, decay=1.3, damp_hz=2400)
    write_wav("sfx_gameover.wav", fade_tail(trim_silence(y, 1e-3 * np.max(np.abs(y))), 0.3), peak=0.82)


def sfx_ui_click():
    n = samples(0.09)
    x = osc(sweep(480, 1650, n), n) * env_ar(n, 0.001, 0.022)
    click = np.zeros(n)
    click[: samples(0.003)] = fft_filter(noise(samples(0.003)), lo=2500) * 0.3
    write_wav("sfx_ui_click.wav", finish(x + click, wet=0.18, dur=0.5, decay=0.12), peak=0.8)


def sfx_ui_hover():
    n = samples(0.08)
    x = osc(sweep(620, 980, n), n) * env_ar(n, 0.004, 0.025)
    write_wav("sfx_ui_hover.wav", finish(x, wet=0.2, dur=0.5, decay=0.12), peak=0.6)


def sfx_start():
    n = samples(1.6)
    t = tvec(n)
    x = np.pad(sonar_ping(1240.0, 1.5), (0, n - samples(1.5))) * 0.55
    dive = svf(noise(n), sweep(2200, 180, n), q=1.4) * env_ar(n, 0.05, 0.35) * 0.9
    x += dive
    for i in range(12):
        add_at(x, bubble(rng.uniform(700, 2400), level=0.22 * np.exp(-i / 8)), samples(0.05 + i * 0.045 + rng.uniform(0, 0.02)))
    x += osc(sweep(90, 45, n), n) * env_ar(n, 0.02, 0.2) * 0.4
    write_wav("sfx_start.wav", finish(x, wet=0.35, dur=1.8, decay=0.7, damp=2500), peak=0.84)


def sfx_puffer():
    n = samples(0.36)
    t = tvec(n)
    f = sweep(170, 430, n) * (1.0 + 0.05 * np.sin(TAU * 32 * t))
    x = osc(f, n) * env_swell(n, 0.05, 0.18) * 0.7
    x += svf(noise(n), sweep(400, 1100, n), q=2.5) * env_swell(n, 0.04, 0.2) * 0.6
    add_at(x, bubble(900, 0.05, 0.3), samples(0.28))
    write_wav("sfx_puffer.wav", finish(x, wet=0.2, dur=0.7, decay=0.18), peak=0.8)


def sfx_squid():
    n = samples(0.28)
    x = fft_filter(noise(n), lo=200, hi=1300) * env_ar(n, 0.008, 0.06)
    x += osc(sweep(140, 80, n), n) * env_ar(n, 0.004, 0.04) * 0.5
    write_wav("sfx_squid.wav", finish(x, wet=0.2, dur=0.6, decay=0.15), peak=0.75)


def sfx_debris():
    n = samples(0.75)
    t = tvec(n)
    x = osc(sweep(115, 70, n), n) * env_ar(n, 0.002, 0.09)
    for f, d, a in ((233, 0.07, 0.5), (417, 0.05, 0.35), (689, 0.035, 0.25)):   # hollow metal knock
        x += np.sin(TAU * f * t) * env_ar(n, 0.001, d) * a
    x += fft_filter(noise(n), lo=200, hi=1800) * env_ar(n, 0.01, 0.22) * 0.35   # silt puff
    x = fft_filter(x, hi=2200)
    write_wav("sfx_debris.wav", finish(x, wet=0.25, dur=0.9, decay=0.3, damp=1600), peak=0.84)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    print("Generating Jelly Drift audio ->", OUT)
    for fn in (sfx_flap, sfx_score, sfx_milestone, sfx_crash, sfx_gameover, sfx_ui_click, sfx_ui_hover,
               sfx_start, sfx_puffer, sfx_squid, sfx_debris, render_menu, render_gameplay):
        fn()
    print("Done.")
