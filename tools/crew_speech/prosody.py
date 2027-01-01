"""Controllable phoneme lengths and pitch for the pinned Kokoro v1.0 int8 export."""
import re

import numpy as np
import onnx
from onnx import TensorProto, helper
import onnxruntime as ort
from kokoro_onnx import Kokoro
from speech import normalize

# Relative syllable rate, pitch path in semitones, stress accent, punctuation duration,
# presence and level. Leave the actor's voice vector alone.
READINGS = {
    'calm':       (1.00, [0, .3, 0, -.2, -.8],       .45, 1.00,  .00, .123),
    'tense':      (1.12, [1.9, .5, 2., 1., .6],     1.1, .78,   .13, .135),
    'frustrated': (.99,  [2.8, -2.6, 2.9, .2, -3.8], 3.9, 1.45,  .49, .168),
    'worried':    (1.12, [2.1, 3.2, 1.8, 2., 1.7],  1.3, .94,   .15, .135),
    'anxious':    (1.13, [2.9, 5.4, 2.7, 3.8, 4.4],  1.4, 1.75,  .17, .116),
    'relieved':   (.89,  [1.5, .1, -1.2, -2, -2.6],  .35, 1.45, -.24, .105),
    'urgent':     (1.26, [4.9, 3.0, 5.1, 3.5, 1.1],  2.1, .42,   .56, .186),
}
# Tempo, expressiveness, pause length. Personality and species are independent.
STYLES = {'steady': (1., 1., 1.), 'precise': (.97, .73, 1.23),
          'warm': (.94, 1.14, 1.12), 'brisk': (1.09, .95, .70)}
PRONUNCIATION = {
    'khitomer': 'kˈɪtəmɚ', 'sorek': 'sˈɔːɹɛk', "t'lara": 'təlˈɑːɹə',
    'dahl': 'dˈɑːl', 'rhys': 'ɹˈiːs', 'klingon': 'klˈɪŋɡɒn',
    'phasers': 'fˈeɪzɚz', 'phaser': 'fˈeɪzɚ', 'lcars': 'ˈɛlkɑːɹz',
    'nacelle': 'nəsˈɛl', 'nacelles': 'nəsˈɛlz', 'romulan': 'ɹˈɒmjʊlən',
}
NAMES = re.compile(r"\b(" + '|'.join(map(re.escape, PRONUNCIATION)) + r")\b", re.I)


def phones_for(tokenizer, text, lang):
    parts = NAMES.split(normalize(text))
    result = []
    for i, part in enumerate(parts):
        if i % 2:
            result.append(PRONUNCIATION[part.lower()])
        elif part:
            if part[0].isspace():
                result.append(' ')
            if part.strip():
                result.append(tokenizer.phonemize(part.strip(), lang))
            if part[-1].isspace():
                result.append(' ')
    return tokenizer.known(' '.join(''.join(result).split()))


def controls(phones, tone, take, style, delivery=None):
    """Project the phrase contour onto each clause, with local accents on stressed vowels."""
    rate, path, accent, pause, _, _ = READINGS[tone]
    tempo, expression, spacing = STYLES[style]
    if delivery:
        rate, pause = delivery.tempo, delivery.pause
        # Keep the timbre unchanged. Ease large pitch excursions on routine reports.
        expression *= .68 + .32 * delivery.intensity
        accent *= .7 + .3 * delivery.intensity
    variation = (0, -1, 1, -.48)[take]
    lengths = np.ones(len(phones) + 2, dtype='f')
    pitch = np.zeros_like(lengths)
    for match in re.finditer(r'[^.,!?;:…]+', phones):
        start, end = match.start() + 1, match.end() + 1
        u = np.linspace(0, 1, end - start)
        curve = np.interp(u, np.linspace(0, 1, len(path)), path)
        pitch[start:end] = curve + variation * .83 * np.sin(2 * np.pi * u + take)
        if tone == 'anxious':
            pitch[start:end] += .55 * np.sin(17 * u)
            lengths[start:end] *= 1.16 - .33 * u
        elif tone == 'frustrated':
            lengths[start:end] *= 1.15 - .35 * u
        elif tone == 'relieved':
            lengths[start:end] *= .92 + .25 * u
        stress = [j + start + 1 for j, p in enumerate(match[0]) if p == 'ˈ']
        for k, j in enumerate(stress):
            focus = k == (take if tone == 'frustrated' else take - 1) % len(stress)
            pitch[j:j+2] += accent * (1.22 if focus else .68)
            lengths[j:j+2] *= 1 + (.21 if focus else .05) * accent * .66
    for i, p in enumerate(phones, 1):
        if p in ',.!?;:…':
            lengths[i] = pause * spacing * (1 + .18 * variation)
        elif p == ' ' and tone == 'urgent':
            lengths[i] = .75
    # Draw out a stressed objection and allow a catch between phrases in an anxious report.
    beats = [i for i, p in enumerate(phones, 1) if p == ' ']
    if len(beats) >= 5:
        if tone == 'anxious':
            lengths[beats[len(beats)//2]] = 6.
        if tone == 'frustrated':
            lengths[beats[1]] = 2.3
    if delivery and len(phones):
        # Place the final inflection on the last syllables, never on punctuation alone.
        end = len(phones.rstrip(' .,!?;:…')) + 1
        if delivery.ending == 'rise':
            # This voice model drops sharply on the final vowel. Dip just before
            # the stress, then lift through the vowel and leave time to hear it.
            start = max(1, end - 7)
            u = np.linspace(0., 1., end - start)
            pitch[start:end] = np.interp(u, [0., .25, .7, 1.], [-1., -2., 9., 9.]) / max(.55, expression)
            lengths[start:end] *= 1.15
        else:
            start = max(1, end - 10)
            target = -1.65 if delivery.ending == 'fall' else -.25
            u = np.linspace(0., 1., end - start)
            pitch[start:end] = (1-u) * pitch[start:end] + u * target
    # Smooth accents over neighboring phones before interpolation to acoustic frames.
    pitch = np.convolve(pitch, [.2, .6, .2], 'same') * max(expression, .55)
    return (rate * tempo * (1 + .05 * variation), lengths[None, :],
            np.exp2(np.clip(pitch, -4, 9 if delivery and delivery.ending == 'rise' else 6) / 12).astype('f')[None, :])


def performance_model(path, voices):
    """Extend the graph in memory. No additional weights or modified model on disk."""
    model = onnx.load(str(path))
    graph = model.graph
    lengths, frequency = '/encoder/Div_output_0', '/encoder/Squeeze_output_0'
    align = '/encoder/Cast_4_output_0'
    by_name = {out: i for i, node in enumerate(graph.node) for out in node.output}
    if not {lengths, frequency, align} <= by_name.keys():
        raise ValueError('Unexpected Kokoro export. Check the model against SHA256SUMS.')
    for name in ('timing', 'contour'):
        graph.input.append(helper.make_tensor_value_info(name, TensorProto.FLOAT, [1, 'sequence_length']))
    graph.initializer.append(helper.make_tensor('double_frames', TensorProto.FLOAT, [2], [1., 2.]))
    # Reuse the model's own phone-to-frame alignment. The F0 branch runs at twice
    # that rate. Adjust pitch before harmonic generation, keeping formants intact.
    make = helper.make_node
    position = by_name[frequency]
    graph.node[position].output[0] = 'base_frequency'
    for node in reversed([
        make('MatMul', ['contour', align], ['frame_curve']),
        make('Resize', ['frame_curve', '', 'double_frames'], ['f0_curve'], mode='linear'),
        make('Mul', ['base_frequency', 'f0_curve'], [frequency]),
    ]):
        graph.node.insert(position + 1, node)
    position = by_name[lengths]
    graph.node[position].output[0] = 'base_lengths'
    graph.node.insert(position + 1, make('Mul', ['base_lengths', 'timing'], [lengths]))
    options = ort.SessionOptions()
    options.intra_op_num_threads = 3
    options.add_session_config_entry('session.intra_op.allow_spinning', '0')
    session = ort.InferenceSession(model.SerializeToString(), sess_options=options, providers=['CPUExecutionProvider'])
    return Kokoro.from_session(session, str(voices))


def synthesize(model, voice, text, lang, pace, tone, take, style, delivery=None):
    phones = phones_for(model.tokenizer, text, lang)
    tokens = model.tokenizer.tokenize(phones)
    if not tokens:
        raise ValueError('empty pronunciation')
    speed, timing, contour = controls(phones, tone, take, style, delivery)
    feed = {'tokens': np.array([[0, *tokens, 0]], dtype=np.int64),
            'style': voice[min(len(voice), len(tokens))-1].astype('f'),
            'speed': np.array([pace * speed], dtype='f'), 'timing': timing, 'contour': contour}
    x = model.sess.run(['audio'], feed)[0].ravel()
    voiced = np.flatnonzero(abs(x) > .006)
    if not len(voiced):
        raise ValueError('silent performance')
    return x[max(0, voiced[0]-1080):voiced[-1]+2040]
