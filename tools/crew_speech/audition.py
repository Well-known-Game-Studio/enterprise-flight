"""Produce an offline comparison page and four listening reels with the runtime renderer."""
import base64
import io
import json
import sys
import time
import zlib
from pathlib import Path

import numpy as np
import soundfile as sf

from worker import Kokoro, RATE, render


def officer(identity, bank):
    # FCrc::StrCrc32 uses four bytes per character for these ASCII roster identities.
    return zlib.crc32(identity.encode('utf-32-le')), bank


def programme():
    engineer = officer('Rhys Dahl|Human|Kyoto, Earth', 'm')
    presets = [
        ('Human', engineer), ('Vulcan', officer('Sorek|Vulcan|Vulcan', 'm')),
        ('Klingon', (0x80804f02, 'm')), ('Andorian', (0x80804f00, 'f')),
        ('Tellarite', (0x80804f04, 'm')), ('Orion', (0x80804f04, 'f')),
        ('Romulan', (0x80804f08, 'f')), ('Caitian', (0x80804f0a, 'f')),
    ]
    shields = 'Captain, the port shields are back online.'
    power = 'Captain, we need to reroute power to the shields.'
    yield 'Species', 'Eight crew members', shields, [(s, v, s, 'calm', 0) for s, v in presets]
    tones = ['calm', 'frustrated', 'anxious', 'urgent', 'relieved']
    readings = [(t.title(), engineer, 'Human', t, 0) for t in tones]
    readings.append(('Calm again', engineer, 'Human', 'calm', 2))
    yield 'Delivery', 'Rhys Dahl, six readings', power, readings
    yield 'Takes', 'Rhys Dahl, same state', shields, [
        (f'Take {i+1}', engineer, 'Human', 'calm', i) for i in range(3)]
    yield 'Processing', 'Same voice through each preset', shields, [
        (s, engineer, s, 'calm', 0) for s, _ in presets]


def main(root, out):
    out.mkdir(parents=True, exist_ok=True)
    model = Kokoro(str(root / 'kokoro.onnx'), str(root / 'voices.bin'))
    sections, sources, clips = [], [], {}
    for slug, title, line, rows in programme():
        sections.append(f'<section><h2>{title}</h2><p>“{line}”</p>')
        sequence = []
        for label, voice, species, tone, take in rows:
            key = (*voice, species, tone, take, line)
            if key not in clips:
                start = time.monotonic()
                x = render(model, *key)
                print(slug, label, len(x) / RATE, time.monotonic() - start, flush=True)
                assert abs(x).max() < 32767 and len(x) > 1.4 * RATE
                clips[key] = len(sources), x
                buf = io.BytesIO()
                sf.write(buf, x, RATE, format='WAV')
                sources.append(base64.b64encode(buf.getvalue()).decode())
            index, samples = clips[key]
            sequence.extend([samples, np.zeros(13500, dtype=np.int16)])
            sections.append(f'<button onclick="playLine(this,{index})">▶ {label}</button>')
        sections.append('</section>')
        sf.write(out / f'R153-{slug}.wav', np.concatenate(sequence), RATE)
    template = Path(__file__).with_suffix('.html').read_text(encoding='utf-8')
    html = template.replace('<!--SECTIONS-->', '\n'.join(sections)).replace('/*SAMPLES*/', json.dumps(sources))
    (out / 'R153-Voices.html').write_text(html, encoding='utf-8')


if __name__ == '__main__':
    if len(sys.argv) != 3:
        raise SystemExit('usage: audition.py VOICE_ROOT OUTPUT_DIRECTORY')
    main(*map(Path, sys.argv[1:]))
