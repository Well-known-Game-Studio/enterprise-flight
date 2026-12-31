"""Local R155 voice renderer. Only runs when explicitly enabled in a development game."""
from pathlib import Path
import os
import re
import sys
import time

import numpy as np
# The game runs with -I. Import only the module beside this trusted script.
if __name__ == '__main__':
    sys.path.insert(0, str(Path(__file__).resolve().parent))
from breathing import breathe
from prosody import READINGS, STYLES, performance_model, synthesize
import onnxruntime

onnxruntime.disable_telemetry_events()

RATE = 24000
LIMIT = 96 * 1024 * 1024
BANKS = {
    'm': [('am_michael', 'am_echo'), ('am_fenrir', 'am_onyx'), ('bm_george', 'bm_daniel'),
          ('am_liam', 'am_michael'), ('bm_lewis', 'bm_fable'), ('am_echo', 'am_liam')],
    'f': [('af_heart', 'af_kore'), ('bf_emma', 'bf_alice'), ('af_sarah', 'af_nova'),
          ('af_kore', 'af_jessica'), ('bf_lily', 'bf_emma'), ('af_bella', 'af_heart')],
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


def render(model, seed, bank, species, tone, take, text, style='steady'):
    """The seed belongs to a person. Neither emotional state nor text changes the blend."""
    bank = bank if bank in BANKS else ('f' if seed & 1 else 'm')
    a, b = BANKS[bank][(seed >> 1) % len(BANKS[bank])]
    share = .16 + .26 * ((seed >> 8) & 255) / 255
    voice = (1 - share) * model.get_voice_style(a) + share * model.get_voice_style(b)
    pitch, pace, presence, double, delay = SPECIES.get(species, SPECIES['Human'])
    pitch *= .968 + .064 * ((seed >> 16) & 255) / 255
    pace *= .96 + .08 * ((seed >> 24) & 255) / 255
    _, _, _, _, emphasis, level = READINGS[tone]
    presence += emphasis
    if tone == 'urgent':
        text = re.sub(r'(?<=[a-z])(?<!Lt)(?<!Cmdr)(?<!Dr)\. (?=[A-Z])', '! ', text)
    elif tone == 'frustrated':
        text = text.replace(', ', '. ', 1)
    elif tone == 'anxious':
        text = text.replace(', ', '... ', 1)
    elif take == 1:
        text = text.replace(', ', ' — ', 1)
    # Only the predictor side of the style vector changes. Keep decoder identity fixed.
    if tone in ('frustrated', 'urgent', 'anxious'):
        profile = {'m': ('am_fenrir', 'am_puck'), 'f': ('af_kore', 'af_heart')}[bank]
        energy = model.get_voice_style(profile[int(tone == 'anxious')])
        voice[..., 128:] += .48 * (energy[..., 128:] - voice[..., 128:])
    if tone in ('urgent', 'frustrated') and text.endswith('.'):
        text = text[:-1] + '!'
    lang = 'en-gb' if a.startswith('b') else 'en-us'
    audio = synthesize(model, voice, text, lang, pace, tone, take, style)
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
    if tone == 'frustrated':
        y *= 1 + .09 * np.sin(np.arange(len(y)) * 2 * np.pi * 32 / RATE)
    pcm = (.89 * 32767 * np.tanh(y * (level / rms))).astype('<i2')
    return breathe(pcm, seed, text, tone, take)


def prune(cache):
    total = 0
    for path in sorted(cache.glob('*.pcm'), key=lambda p: p.stat().st_mtime, reverse=True):
        total += path.stat().st_size
        if total > LIMIT:
            path.unlink(missing_ok=True)


def serve(root, queue):
    cache = queue.parent / 'clips'
    cache.mkdir(exist_ok=True)
    model = performance_model(str(root / 'kokoro.onnx'), str(root / 'voices.bin'))
    while queue.exists() and time.time() - (queue / 'alive').stat().st_mtime < 90:
        jobs = sorted(queue.glob('*.job'))
        if not jobs:
            time.sleep(.025)
            continue
        job = jobs[0]
        try:
            if not re.fullmatch(r'[012]-[0-9a-fA-F]{32}', job.stem):
                raise ValueError('bad job name')
            target = cache / (job.stem[2:] + '.pcm')
            seed, bank, species, tone, style, take, text = job.read_text('utf-8-sig').split('\n', 6)
            if not 0 < len(text) <= 240 or style not in STYLES or take not in ('0', '1', '2', '3'):
                raise ValueError('bad line')
            # An urgent order can arrive while its warm-up job is finishing.
            if target.exists() and 0 < target.stat().st_size <= 48 * RATE and target.stat().st_size % 2 == 0:
                continue
            samples = render(model, int(seed), bank, species, tone, int(take), text, style)
            if not queue.exists():
                return
            temp = job.with_suffix('.part')
            temp.write_bytes(samples.tobytes())
            os.replace(temp, target)
            prune(cache)
        except FileNotFoundError:
            pass  # Superseded by an emergency, or this game has exited.
        except Exception as exc:
            if queue.exists():
                job.with_suffix('.error').write_text(type(exc).__name__)
        finally:
            job.unlink(missing_ok=True)


if __name__ == '__main__':
    serve(Path(sys.argv[1]), Path(sys.argv[2]))
