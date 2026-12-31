"""Apple Silicon CustomVoice adapter. Only this module knows MLX or Qwen speaker IDs."""
import os

import numpy as np

from speech import RATE, Performance

PREBUFFER = 23040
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


def speaker(seed, bank):
    # Never use rank, station, mood, text or take to choose the speaker.
    female = bank == 'f' or (bank == 'x' and seed & 1)
    return (('Vivian', 'Sohee') if female else ('Aiden', 'Ryan'))[(seed >> 1) & 1]


def direction(line: Performance):
    d = line.delivery
    if d.act == 'question':
        if d.ending == 'rise':
            return 'Speak in English. A genuine question. Check what you heard, with a small upward inflection at the end.'
        return 'Speak in English. Ask for information directly. Finish with a falling tone.'
    if d.act == 'warning' and d.intensity >= .95:
        # Preserve the tested impact call, including the style prefix and seed.
        return 'Speak in English. ' + STYLE[d.style] + ' ' + DIRECTION['urgent']
    if d.act == 'report' and d.tone == 'urgent':
        return 'Speak in English. An urgent update for your team. Project clearly, quick and confident, with a decisive finish.'
    if d.act == 'recovery':
        return 'Speak in English. The emergency has passed. Give the all clear with quiet relief. Still on duty, composed and clearly audible.'
    if d.act == 'order' and d.tone == 'frustrated':
        return 'Speak in English. Frustrated but professional. Fast, firm and clear. No shouting, speak in one breath.'
    if d.act == 'order':
        return 'Speak in English. ' + STYLE[d.style] + ' Give a clear direct order. Stress the action. Firm falling finish.'
    if d.act == 'readout':
        if d.tone == 'tense':
            return 'Speak in English. ' + STYLE['precise'] + ' ' + DIRECTION['tense']
        return 'Speak in English. Even tempo, measured and precise. Read every digit clearly.'
    if d.tone == 'tense' and d.style == 'steady':
        if speaker(line.voice.seed, line.voice.bank) == 'Sohee':
            return 'Speak in English. ' + STYLE['precise'] + ' ' + DIRECTION['tense']
        return 'Speak in English. A seasoned officer under pressure. Alert, controlled and clear. Articulate the whole report, even the final consonants.'
    if d.tone == 'anxious':
        return 'Speak in English. Urgent and afraid. You are losing control. Fast but clear.'
    if d.tone == 'calm' and d.style == 'precise':
        return 'Speak in English. Professional and calm. Lower your voice slightly at the end of the statement.'
    return 'Speak in English. ' + STYLE[d.style] + ' ' + DIRECTION[d.tone]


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


def load(root):
    os.environ['HF_HUB_OFFLINE'] = '1'
    os.environ['TOKENIZERS_PARALLELISM'] = 'false'
    import mlx.core as mx
    from mlx_audio.tts.utils import load_model
    # Older bank commands supplied the model directory itself.
    folder = root / 'qwen' if (root / 'qwen').is_dir() else root
    model = load_model(str(folder.resolve()))

    def chunks(line):
        text = line.spoken.replace('Khitomer', 'Kitomer')
        mx.random.seed(line.sample_seed)
        parts = model.generate_custom_voice(text=text, language='English',
                    speaker=speaker(line.voice.seed, line.voice.bank), instruct=direction(line),
                    temperature=.73, max_tokens=min(250, 26+len(text)*2),
                    verbose=False, stream=True, streaming_interval=.48)
        for part in parts:
            y = np.asarray(part.audio, dtype='f').ravel()
            if part.sample_rate != RATE or not np.isfinite(y).all():
                raise ValueError('invalid audio')
            if len(y):
                yield y.copy()
    return lambda line: level(chunks(line), line.delivery.tone)
