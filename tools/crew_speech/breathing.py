"""Brief, deterministic unvoiced aspiration in a pause. Speech stays sample-aligned."""
import zlib

import numpy as np

RATE = 24000


def breathe(samples, seed, text, tone, take):
    """Leave urgent words, short acknowledgments and most routine calls untouched."""
    if tone == 'urgent' or len(samples) < RATE * 1.85:
        return samples
    rng = np.random.default_rng(zlib.crc32(f'{seed}/{take}/{text}'.encode()))
    if tone not in ('anxious', 'relieved') and rng.random() >= {'frustrated': .55, 'tense': .35}.get(tone, .11):
        return samples
    # Find a genuine interior pause. Stay clear of the beginning and end of the call.
    hop = RATE // 100
    frames = samples[:len(samples)//hop*hop].astype('f').reshape(-1, hop) / 32768.
    quiet = np.max(abs(frames), axis=1) < .024
    quiet[:38] = False
    quiet[-40:] = False
    edges = np.flatnonzero(np.diff(np.r_[0, quiet, 0])).reshape(-1, 2)
    windows = [(b-a, a, b) for a, b in edges if b-a >= 14]
    if not windows:
        return samples
    span, _, end = max(windows)
    n = min(span-2, int(rng.integers(16, 28))) * hop
    at = (end-1)*hop - n
    # Airflow through an open mouth. Broad formants and a slow change in air pressure.
    freq = np.fft.rfftfreq(n, 1/RATE)
    def band(center, width):
        return np.exp(-.5 * ((freq - center) / width)**2)
    shift = .88 + .23 * ((seed >> 16) & 255)/255
    shape = band(780*shift, 215) + .47*band(1540*shift, 310) + .22*band(2950*shift, 670)
    air = np.fft.irfft(np.fft.rfft(rng.normal(size=n)) * shape, n)
    air /= max(1.e-6, np.std(air))
    t = np.linspace(0., 1., n)
    if tone == 'relieved':
        t = 1.-t
    envelope = np.sin(np.pi*t)**1.35 * (.45 + t) * np.interp(t, np.linspace(0, 1, 7), rng.uniform(.72, 1.22, 7))
    out = samples.copy()
    gain = .011 if tone == 'anxious' else .008 if tone == 'relieved' else .006
    out[at:at+n] = np.clip(out[at:at+n] + (32767 * gain) * envelope * air, -32767, 32767)
    return out
