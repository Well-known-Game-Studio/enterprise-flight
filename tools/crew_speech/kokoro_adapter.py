"""Kokoro adapter. Voice blending, phoneme timing and frequency contours."""
import re

import numpy as np
from breathing import breathe
from prosody import READINGS, performance_model, synthesize
from speech import RATE, Performance
import onnxruntime

onnxruntime.disable_telemetry_events()


BANKS = {
    'm': [('am_michael', 'am_echo'), ('am_fenrir', 'am_onyx'), ('bm_george', 'bm_daniel'),
          ('am_liam', 'am_michael'), ('bm_lewis', 'bm_fable'), ('am_echo', 'am_liam'),
          ('am_puck', 'am_michael'), ('am_onyx', 'am_eric')],
    'f': [('af_heart', 'af_kore'), ('bf_emma', 'bf_alice'), ('af_sarah', 'af_nova'),
          ('af_kore', 'af_jessica'), ('bf_lily', 'bf_emma'), ('af_bella', 'af_heart'),
          ('bf_isabella', 'bf_lily'), ('af_aoede', 'af_sarah')],
}
# Playback ratio, articulation speed, presence, secondary resonance depth and delay (ms).
SPECIES = {
    'Human': (1., 1., 0., 0., 0),
    'Vulcan': (.985, .934, .16, 0., 0),
    'Klingon': (.899, 1.095, -.24, .145, 11),
    'Andorian': (1.042, 1.003, .22, .105, 7),
    'Tellarite': (.935, 1.12, -.17, .075, 5),
    'Orion': (.967, 1.004, .08, 0., 0),
    'Romulan': (.973, .99, .19, .042, 9),
    'Caitian': (1.024, .97, .09, .094, 12),
}


def blend(seed, bank):
    # Six original pairs and two new pairs per pool. One quarter of seeds
    # select a new pair. Other assignments retain their previous voices.
    slot = (seed >> 1) % 6 if seed & 0b1100 else 6 + ((seed >> 1) & 1)
    a, b = BANKS[bank][slot]
    return a, b, .16 + .26 * ((seed >> 8) & 255) / 255


def render(model, seed, bank, species, tone, take, text, style='steady', delivery=None):
    """The seed belongs to a person. Neither emotional state nor text changes the blend."""
    bank = bank if bank in BANKS else ('f' if seed & 1 else 'm')
    a, b, share = blend(seed, bank)
    voice = (1 - share) * model.get_voice_style(a) + share * model.get_voice_style(b)
    pitch, pace, presence, double, delay = SPECIES.get(species, SPECIES['Human'])
    pitch *= .968 + .064 * ((seed >> 16) & 255) / 255
    pace *= .96 + .08 * ((seed >> 24) & 255) / 255
    _, _, _, _, emphasis, level = READINGS[tone]
    presence += emphasis
    if tone == 'urgent' and (delivery is None or delivery.act == 'warning'):
        text = re.sub(r'(?<=[a-z])(?<!Lt)(?<!Cmdr)(?<!Dr)\. (?=[A-Z])', '! ', text)
    elif tone == 'frustrated':
        text = text.replace(', ', '. ', 1)
    elif tone == 'anxious' and delivery is None:
        text = text.replace(', ', '... ', 1)
    elif take == 1:
        text = text.replace(', ', ' — ', 1)
    # Only the predictor side of the style vector changes. Keep decoder identity fixed.
    if tone in ('frustrated', 'urgent', 'anxious'):
        profile = {'m': ('am_fenrir', 'am_puck'), 'f': ('af_kore', 'af_heart')}[bank]
        energy = model.get_voice_style(profile[int(tone == 'anxious')])
        voice[..., 128:] += .48 * (energy[..., 128:] - voice[..., 128:])
    if tone in ('urgent', 'frustrated') and text.endswith('.') and (delivery is None or delivery.act in ('warning', 'order')):
        text = text[:-1] + '!'
    lang = 'en-gb' if a.startswith('b') else 'en-us'
    audio = synthesize(model, voice, text, lang, pace, tone, take, style, delivery)
    if not 500 < len(audio) <= RATE * 24 or not np.isfinite(audio).all():
        raise ValueError('bad synthesis')
    y = np.interp(np.arange(0., len(audio), pitch), np.arange(len(audio)), audio)
    y += presence * (y - np.convolve(y, np.ones(11) / 11, mode='same'))
    if double:
        lag = int(RATE * delay / 1000)
        offset = np.arange(len(y)) - lag - 5 * np.sin(2 * np.pi * 2.4 * np.arange(len(y)) / RATE)
        y += double * np.interp(offset, np.arange(len(y)), y, left=0)
    y[:240] *= np.linspace(0, 1, 240)
    y[-240:] *= np.linspace(1, 0, 240)
    rms = np.sqrt(np.mean(y ** 2))
    if rms < 1.e-5:
        raise ValueError('silent synthesis')
    if tone == 'relieved':
        y *= np.linspace(1.16, .73, len(y))
    pcm = (.89 * 32767 * np.tanh(y * (level / rms))).astype('<i2')
    return breathe(pcm, seed, text, tone, take)


def load(root):
    for name in ('kokoro.onnx', 'voices.bin'):
        if not (root / name).is_file():
            raise FileNotFoundError(f'{name} is missing from {root}')
    model = performance_model(root / 'kokoro.onnx', root / 'voices.bin')

    def synth(line: Performance):
        v, d = line.voice, line.delivery
        yield render(model, v.seed, v.bank, v.species, d.tone, line.take,
                     line.spoken, d.style, d).tobytes()
    synth.whole_line = True
    return synth
