"""Offline audition and optional exact-line audio bank for the Unreal bridge."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import time

import numpy as np

DIRECTION = {
    'calm': 'Calm and matter of fact. Give a concise routine status report.',
    'tense': 'You sense danger. Speak more quickly, guarded and alert, keeping your voice controlled.',
    'frustrated': 'Angry and impatient. Stress the demand sharply, through clenched teeth. Firm falling finish.',
    'anxious': 'Frightened, breath catching, slightly trembling. Speak quickly, trying to stay professional.',
    'urgent': 'Shout an urgent warning over a battle. Loud, fast, clear clipped commands. Lives are at risk!',
    'relieved': 'The danger just passed. Sound exhausted and deeply relieved, softer, slowing down with a gentle sigh.',
}
STYLE = {'steady': 'Experienced professional.', 'precise': 'Precise and restrained.',
         'warm': 'Empathetic and warm.', 'brisk': 'Direct and terse.'}


def key_for(row):
    fields = [row['seed'], row['bank'], row['species'], row['tone'], row['style'], row.get('take', 0), row['text']]
    return hashlib.md5('\n'.join(map(str, fields)).encode('utf-8')).hexdigest().upper()


def qwen_renderer(folder):
    import mlx.core as mx
    from mlx_audio.tts.utils import load_model

    model = load_model(str(folder.resolve()))

    def render(row):
        tone = row['tone']
        prompt = 'Speak in English. ' + STYLE[row['style']] + ' ' + DIRECTION[tone]
        text = row['text'].replace('014', 'zero one four').replace('Khitomer', 'Kitomer')
        mx.random.seed(int(key_for(row)[:7], 16) + row.get('retry', 0))
        parts = list(model.generate_custom_voice(text=text, language='English',
                     speaker=row['voice'], instruct=prompt, temperature=.73,
                     max_tokens=min(250, 26+len(text)*2), verbose=False))
        if not parts or any(p.sample_rate != 24000 for p in parts):
            raise ValueError('expected a 24 kHz performance')
        y = np.concatenate([np.asarray(p.audio, dtype='f').ravel() for p in parts])
        active = np.flatnonzero(abs(y) > .008)
        if not len(active) or not np.all(np.isfinite(y)):
            raise ValueError('invalid audio')
        y = y[max(0,active[0]-1200):active[-1]+2200].copy()
        y[:240] *= np.linspace(0, 1, 240)
        y[-240:] *= np.linspace(1, 0, 240)
        level = {'urgent': .17, 'frustrated': .15, 'relieved': .10, 'anxious': .11}.get(tone, .12)
        pcm = (29000 * np.tanh(y * (level / np.std(y)))).astype('<i2')
        # Qwen generates breaths as part of the performance. Do not layer a second one.
        return pcm
    return render


def kokoro_renderer(folder):
    from worker import performance_model, render
    model = performance_model(folder/'kokoro.onnx', folder/'voices.bin')
    return lambda r: render(model, r['seed'], r['bank'], r['species'], r['tone'],
                            r.get('take', 0), r['text'], r['style'])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('engine', choices=('kokoro', 'qwen'))
    parser.add_argument('model', type=Path)
    parser.add_argument('lines', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--only', nargs='+', type=int)
    args = parser.parse_args()
    rows = json.loads(args.lines.read_text(encoding='utf-8'))
    args.output.mkdir(exist_ok=True, parents=True)
    start = time.perf_counter()
    synth = (qwen_renderer if args.engine == 'qwen' else kokoro_renderer)(args.model)
    print('Loaded in', round(time.perf_counter()-start, 3), flush=True)
    for i in args.only if args.only is not None else range(len(rows)):
        row = rows[i]
        key = key_for(row)
        start = time.perf_counter()
        pcm = synth(row)
        if not 4800 < len(pcm) <= 24*24000 or pcm.dtype != np.dtype('<i2'):
            raise ValueError('invalid bank clip')
        temp = args.output / (key+'.part')
        temp.write_bytes(pcm.tobytes())
        os.replace(temp, args.output / (key+'.pcm'))
        print(i, key, round(time.perf_counter()-start, 3), round(len(pcm)/24000, 3), row['tone'], flush=True)


if __name__ == '__main__':
    main()
