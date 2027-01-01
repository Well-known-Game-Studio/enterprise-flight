"""Produce an offline comparison page and listening reels with the runtime renderer."""
import base64
import io
import json
import sys
import time
import zlib
from pathlib import Path

import numpy as np
import soundfile as sf

from speech import load_adapter, RATE, plan


def officer(identity, bank):
    # FCrc::StrCrc32 uses four bytes per character for these ASCII roster identities.
    return zlib.crc32(identity.encode('utf-32-le')), bank


def programme():
    engineer = officer('Rhys Dahl|Human|Luna, Tycho City', 'm')
    presets = [
        ('Human', engineer), ('Vulcan', officer('Sorek|Vulcan|Vulcan', 'm')),
        ('Klingon', (0x80804f02, 'm')), ('Andorian', (0x80804f00, 'f')),
        ('Tellarite', (0x80804f04, 'm')), ('Orion', (0x80804f04, 'f')),
        ('Romulan', (0x80804f08, 'f')), ('Caitian', (0x80804f0a, 'f')),
    ]
    shields = 'Captain, the port shields are back online.'
    power = 'Captain, we need to reroute power to the shields.'
    tones = ['calm', 'tense', 'anxious', 'frustrated', 'urgent', 'relieved']
    yield 'Delivery', 'Rhys Dahl, six readings', power, [
        (t.title(), engineer, 'Human', t, 0) for t in tones]
    yield 'Science', 'T’Lara, six readings', "Captain, I can see a way through the debris.", [
        (t.title(), officer("T'Lara|Vulcan|Vulcan", 'f'), 'Vulcan', t, 0) for t in tones]
    yield 'Personality', 'Same officer, four temperaments', power, [
        (s.title(), engineer, 'Human', 'calm', 0, s) for s in ('steady', 'brisk', 'precise', 'warm')]
    # Same recommendation expressed four ways, as on the engineering board.
    advice = [
        "The grid is stable, Captain. I'd save the coolant and keep the safety limits on.",
        "Grid stable. Maintain safety limits. Conserve coolant.",
        "We're steady, Captain. Let's keep the limits on and save our coolant.",
        "Grid's steady. Keep the limits on. Save the coolant.",
    ]
    yield 'Advice', 'Four replies to the same request', 'Engineering advice?', [
        (s.title(), engineer, 'Human', 'calm', 0, s, phrase)
        for s, phrase in zip(('steady', 'precise', 'warm', 'brisk'), advice)]
    yield 'Navigation', 'Pronunciation check', "Lt. Cmdr. Rhys Dahl, report to the bridge. Khitomer, bearing 014. Port phasers at 32%.", [
        ('Navigation', presets[1][1], 'Vulcan', 'calm', 0)]
    yield 'Takes', 'Rhys Dahl, same state', shields, [
        (f'Take {i+1}', engineer, 'Human', 'calm', i) for i in range(4)]
    yield 'Species', 'Eight crew members', shields, [(s, v, s, 'calm', 0) for s, v in presets]
    yield 'Processing', 'Same voice through each preset', shields, [
        (s, engineer, s, 'calm', 0) for s, _ in presets]


def main(root, out):
    out.mkdir(parents=True, exist_ok=True)
    render = load_adapter('kokoro', root)
    sections, sources, clips = [], [], {}
    for slug, title, line, rows in programme():
        sections.append(f'<section><h2>{title}</h2><p>“{line}”</p>')
        sequence = []
        for label, voice, species, tone, take, *options in rows:
            style = options[0] if options else 'steady'
            phrase = options[1] if len(options) > 1 else line
            key = (*voice, species, tone, take, phrase, style)
            if key not in clips:
                start = time.monotonic()
                request = plan(dict(seed=voice[0], bank=voice[1], species=species, tone=tone,
                                    take=take, text=phrase, style=style))
                x = np.frombuffer(b''.join(render(request)), dtype='<i2')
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
        sf.write(out / f'R154-{slug}.wav', np.concatenate(sequence), RATE)
    template = Path(__file__).with_suffix('.html').read_text(encoding='utf-8')
    html = template.replace('<!--SECTIONS-->', '\n'.join(sections)).replace('/*SAMPLES*/', json.dumps(sources))
    (out / 'R154-Voices.html').write_text(html, encoding='utf-8')


if __name__ == '__main__':
    if len(sys.argv) != 3:
        raise SystemExit('usage: audition.py VOICE_ROOT OUTPUT_DIRECTORY')
    main(*map(Path, sys.argv[1:]))
