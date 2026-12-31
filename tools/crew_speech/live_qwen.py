"""Optional Apple Silicon development worker. One model and one cast for the entire session."""
import os
from pathlib import Path
import re
import sys
import time

import numpy as np

if __name__ == '__main__':
    sys.path.insert(0, str(Path(__file__).resolve().parent))
from bank import DIRECTION, STYLE, key_for

RATE = 24000
PREBUFFER = 23040  # samples, two 480 ms chunks
LIMIT = 96 * 1024 * 1024


def speaker(seed, bank):
    # Never use rank, station, mood, text or take to choose the speaker.
    female = bank == 'f' or (bank == 'x' and seed & 1)
    return (('Vivian', 'Serena') if female else ('Aiden', 'Ryan'))[(seed >> 1) & 1]


def direction(row):
    tone = row['tone']
    if tone == 'tense' and row['style'] == 'steady':
        return 'Speak in English. A seasoned officer under pressure. Alert, controlled and clear. Articulate the whole report, even the final consonants.'
    if row['text'].startswith(('Standing down.', 'Condition green.', "We're standing down")):
        return 'Speak in English. The emergency has passed. Give the all clear with quiet relief. Still on duty, composed and clearly audible.'
    return 'Speak in English. ' + STYLE[row['style']] + ' ' + DIRECTION[tone]


def unpack(payload):
    seed, bank, species, tone, style, take, text = payload.split('\n', 6)
    if (not 0 < len(text) <= 240 or '\n' in text or bank not in ('m', 'f', 'x')
            or style not in STYLE or tone not in DIRECTION or take not in ('0', '1', '2', '3')):
        raise ValueError('bad line')
    return dict(seed=int(seed), bank=bank, species=species, tone=tone,
                style=style, take=int(take), text=text)


def level(parts, tone):
    """Use the existing prebuffer to estimate gain once, then preserve dynamics."""
    target = {'urgent': .17, 'frustrated': .155, 'anxious': .105, 'relieved': .11}.get(tone, .125)
    def initial_gain(audio):
        return float(np.clip(target / max(.001, np.std(audio)), 1.3, 4.2))

    start = []
    gain = None
    for block in parts:
        if not len(block):
            continue
        if gain is None:
            start.append(block)
            if sum(map(len, start)) < PREBUFFER:
                continue
            block = np.concatenate(start)
            gain = initial_gain(block)
            start.clear()
        yield (29000 * np.tanh(block * gain)).astype('<i2').tobytes()
    if start:
        block = np.concatenate(start)
        gain = initial_gain(block)
        yield (29000 * np.tanh(block * gain)).astype('<i2').tobytes()


def renderer(folder):
    os.environ['HF_HUB_OFFLINE'] = '1'
    os.environ['TOKENIZERS_PARALLELISM'] = 'false'
    import mlx.core as mx
    from mlx_audio.tts.utils import load_model
    model = load_model(str(folder.resolve()))

    def chunks(row):
        text = re.sub(r'\b014\b', 'zero one four', row['text']).replace('Khitomer', 'Kitomer')
        mx.random.seed(int(key_for(row)[:7], 16))
        parts = model.generate_custom_voice(text=text, language='English',
                    speaker=speaker(row['seed'], row['bank']), instruct=direction(row),
                    temperature=.73, max_tokens=min(250, 26+len(text)*2),
                    verbose=False, stream=True, streaming_interval=.48)
        for part in parts:
            y = np.asarray(part.audio, dtype='f').ravel()
            if part.sample_rate != RATE or not np.isfinite(y).all():
                raise ValueError('invalid audio')
            if len(y):
                yield y.copy()
    return lambda row: level(chunks(row), row['tone'])


def prune(cache):
    total = 0
    for clip in sorted(cache.glob('*.pcm'), key=lambda p: p.stat().st_mtime, reverse=True):
        total += clip.stat().st_size
        if total > LIMIT:
            clip.unlink(missing_ok=True)


def process(job, cache, render):
    """A job owns its partial file. Only a complete, valid utterance enters the cache."""
    row = unpack(job.read_text('utf-8-sig'))
    key = key_for(row)
    if key != job.stem[2:34]:
        raise ValueError('payload mismatch')
    target = cache / (key + '.pcm')
    if target.is_file() and 0 < target.stat().st_size <= RATE * 48 and not target.stat().st_size % 2:
        return
    warm = job.name.startswith('2-')
    temp = job.with_suffix('.part')
    live = job.with_suffix('.live')
    active = temp
    size = 0
    audible = False
    try:
        with temp.open('wb') as f:
            for block in render(row):
                if not job.exists():
                    return
                if warm and any(p.stem[2:34] != key for p in job.parent.glob('[01]-*.job')):
                    # Yield to real speech. Keep the prediction queued for the next idle period.
                    return 'defer'
                size += len(block)
                if len(block) % 2 or size > RATE * 48:
                    raise ValueError('invalid chunk')
                audible |= bool(np.any(np.abs(np.frombuffer(block, '<i2').astype('i')) > 200))
                f.write(block)
                if not warm and audible and size >= PREBUFFER * 2:
                    f.flush()
                    if active == temp:
                        # The open descriptor keeps appending to the renamed file on macOS.
                        os.replace(temp, live)
                        active = live
        if size < 9600 or not audible:
            raise ValueError('short or silent clip')
        if job.exists():
            os.replace(active, target)
            prune(cache)
    finally:
        live.unlink(missing_ok=True)
        temp.unlink(missing_ok=True)


def serve(root, queue):
    cache = queue.parent / 'clips'
    cache.mkdir(exist_ok=True)
    render = renderer(root / 'qwen')
    while queue.exists() and time.time() - (queue / 'alive').stat().st_mtime < 90:
        jobs = sorted(queue.glob('*.job'))
        if not jobs:
            time.sleep(.025)
            continue
        job = jobs[0]
        deferred = False
        try:
            if not re.fullmatch(r'[012]-[0-9A-F]{32}-[0-9A-F]{32}', job.stem):
                raise ValueError('bad job name')
            deferred = process(job, cache, render) == 'defer'
        except FileNotFoundError:
            pass
        except Exception as exc:
            if job.exists():
                job.with_suffix('.error').write_text(type(exc).__name__)
        finally:
            if not deferred:
                job.unlink(missing_ok=True)


if __name__ == '__main__':
    serve(Path(sys.argv[1]), Path(sys.argv[2]))
