"""Apple Silicon CustomVoice adapter. Only this module knows MLX or Qwen speaker IDs."""
from dataclasses import replace
import os
import re

import numpy as np

from speech import RATE, Cadence, Performance, key_for

# Ten 80 ms Qwen codec frames. Level and publish the first decoder result
# immediately instead of waiting for two six-frame blocks.
STREAM_INTERVAL = .80
PREBUFFER = int(RATE * STREAM_INTERVAL)
DIRECTION = {
    'calm': 'Calm and matter of fact. Give a concise routine status report.',
    'tense': 'You sense danger. Speak more quickly, guarded and alert, keeping your voice controlled.',
    'frustrated': 'Angry and impatient. Stress the demand sharply, through clenched teeth. Firm falling finish.',
    'worried': 'Concerned but in control. Project clearly, keep the report moving and stress the problem.',
    'anxious': 'Alarmed. Call out the danger quickly and clearly. Project your voice.',
    'urgent': 'Shout an urgent warning over a battle. Loud, fast, clear clipped commands. Lives are at risk!',
    'relieved': 'The danger just passed. Audible relief. Speak clearly at normal volume.',
}
STYLE = {'steady': 'Experienced professional.', 'precise': 'Precise and restrained.',
         'warm': 'Empathetic and warm.', 'brisk': 'Direct and terse.'}


def speaker(seed, bank):
    # Never use rank, station, mood, text or take to choose the speaker.
    female = bank == 'f' or (bank == 'x' and seed & 1)
    if female:
        return ('Vivian', 'Sohee')[(seed >> 1) & 1]
    pair = ('Aiden', 'Ryan') if seed & 8 else ('Uncle_Fu', 'Dylan')
    return pair[(seed >> 1) & 1]


def linked_reply(line: Performance):
    """A short pickup and its finding can share one breath. Preserve the caption."""
    d = line.delivery
    if d.act != 'acknowledgement' or d.tone != 'calm':
        return None
    lead, sep, body = line.spoken.partition('. ')
    if not sep or lead.lower() not in ('yes', 'confirmed', 'understood', 'aye', "i've got it"):
        return None
    if not re.fullmatch(r"[^.!?]{1,80}\.", body) or len(body.split()) > 10:
        return None
    # Lowercase known sentence openers only. Preserve names, I and acronyms.
    body = re.sub(r"^(It|We|The|They|Impulse|Sensor|Shield|Shields|Power|Engines)\b",
                  lambda m: m[0].lower(), body)
    return lead + ', ' + body


def personal_reply(line: Performance) -> bool:
    return bool(re.match(r"^(I|we)\b", line.spoken, re.I))


def performance_seed(line: Performance) -> int:
    """Sample the resolved performance once, irrespective of how it was requested."""
    d, voice = line.delivery, line.voice
    if not projected_delivery(line):
        return line.sample_seed
    # A scripted and an inferred act can have different wire keys. Keep the
    # cache contract and retry offset. Anchor projected takes to the same
    # draw so a second call doesn't suddenly change the officer's accent.
    directed = key_for(dict(seed=voice.seed, bank=voice.bank, species=voice.species,
                            tone=d.tone, style=d.style, take=0,
                            text=line.text, act=d.act))
    seed = int(directed[:7], 16) + line.sample_seed - int(line.key[:7], 16)
    if speaker(voice.seed, voice.bank) == 'Sohee':
        # Repeatable alternate draws for deliveries prone to stretching a
        # short response or swallowing a clause. No extra inference.
        if d.act == 'recovery':
            if '. ' in line.spoken:
                return seed + (4 if personal_reply(line) else 3)
            return seed + 1
        if d.act == 'acknowledgement':
            if d.tone == 'tense' and len(line.spoken.split()) <= 3:
                return seed + 3
            if d.tone == 'anxious' and '!' in line.spoken and not asking_for_help(line):
                return seed + 2
        if d.act == 'report' and d.tone == 'anxious' and '. ' in line.spoken:
            return seed + 2
    return seed


def asking_for_help(line: Performance):
    return bool(re.search(r"\b(give me|help me|need more time)\b", line.spoken, re.I))


STATION_ORDER = ('Speak in English. A senior officer. Give this order firmly, '
                 'in two short beats. Drop your pitch at the end.')
CONFIRMATION = ('Speak in English. A short, confident answer to the officer beside you. '
                'Clear, low and matter of fact.')


# Use the same voice and delivery settings throughout a take. In particular,
# "breathless" and "sigh" directions can produce a gasp in place of a word.
CRISP_REPORT = ('Speak in English. A crisp, assertive report to the captain. '
                'Speak at a brisk conversational pace.')
FULL_VOICE = ('Speak in English. A confident officer. Give a short, firm and clear '
              'answer in a normal speaking voice.')


def reassurance(line: Performance) -> bool:
    d = line.delivery
    return d.act == 'acknowledgement' and (
        d.tone == 'relieved' or (d.tone == 'calm' and line.spoken.startswith('Good. ')))


def projected_delivery(line: Performance):
    base = projection(line)
    if base is None:
        return None
    instruction, temperature = base
    # Stay near the tested delivery. Multi-clause all-clears can lose the
    # second clause when the temperature changes, so vary only their timing.
    if line.delivery.act != 'recovery':
        temperature += (0., -.025, .015, -.045)[line.take]
    return instruction, temperature


def projection(line: Performance):
    """Return the tested instruction and sampling temperature together."""
    d = line.delivery
    actor = speaker(line.voice.seed, line.voice.bank)
    if actor == 'Vivian' and d.tone == 'calm':
        # Keep the address attached to the question. The generic rising
        # direction can turn the name alone into a startled exclamation.
        if d.act == 'question' and d.ending == 'rise' and re.match(
                r'(helm|tactical|engineering|science|operations|communications),', line.spoken, re.I):
            return ('Speak in English. Ask a colleague a quick professional question. '
                    'Keep the name short and lift the final word slightly.'), .65
        if d.act == 'readout' and re.search(r'\b(bearing|heading|course)\b.*\bmark\b', line.spoken, re.I):
            return ('Speak in English. Give a quick navigational report. Even tempo, clear and confident. '
                    'Read the numbers in groups.'), .65
    if actor == 'Ryan' and reassurance(line):
        return ('Speak in English. A professional officer. Reassure the pilot in a firm, '
                'conversational voice. A short, quick reply.'), .48
    if actor not in ('Sohee', 'Vivian'):
        return None
    if d.act == 'recovery':
        if actor == 'Sohee' and '. ' in line.spoken:
            return ('Speak in English. A professional pilot. Reassure the captain with a confident, '
                    'clear report in a natural conversational voice.'), .48
        return (CRISP_REPORT if actor == 'Sohee' else FULL_VOICE), .48
    # Leave questions, digit groups, alerts and explicit commands to their
    # own directors. A stressed officer still has to pronounce every bearing.
    if d.act not in ('report', 'acknowledgement'):
        return None
    if d.tone == 'worried':
        if actor == 'Sohee':
            return ('Speak in English. Sound worried. Give a quick, clear report at normal volume. '
                    'Emphasize the last word.'), .48
        return ('Speak in English. Rising urgency. A professional officer calling out a problem. '
                'Speak quickly and clearly.'), .65
    if actor == 'Sohee':
        if d.tone == 'tense':
            if d.act == 'acknowledgement':
                return CRISP_REPORT, .48
            return ('Speak in English. Give a firm, clipped response in a strong clear voice. '
                    'Controlled tension.'), .48
        if d.tone == 'anxious':
            return 'Speak in English. A clear, loud, urgent shout across a noisy room. Quick and direct!', .48
    elif d.tone == 'tense':
        return ('Speak in clear American English. A professional officer with a firm, resonant speaking voice. '
                'Alert and focused. Answer crisply with steady volume and a falling finish.'), .73
    elif d.tone == 'anxious':
        return ('Speak in English. Clear, strong voice. Project across the bridge. '
                'You are frightened. Raise your voice, speak urgently and stress the danger.'), .73
    return None


def direction(line: Performance):
    projected = projected_delivery(line)
    return projected[0] if projected else general_direction(line)


def general_direction(line: Performance):
    d = line.delivery
    actor = speaker(line.voice.seed, line.voice.bank)
    if d.act == 'report' and d.tone == 'calm':
        if line.spoken.lower().startswith('yellow alert'):
            return STATION_ORDER
        if line.spoken.lower().startswith('power balanced'):
            return CONFIRMATION
        if actor == 'Dylan':
            return ('Speak in English. Give a concise update to your captain. Normal room volume. '
                    'Stress the finding. Steady voice.')
        if actor == 'Uncle_Fu':
            return ('Speak in English. A professional officer reporting a problem. '
                    'Calm, direct, normal conversational volume.')
    if d.act == 'acknowledgement':
        if d.tone == 'calm' and line.spoken.lower().endswith(' confirmed.'):
            return CONFIRMATION
        if reassurance(line):
            return ('Speak in English. Calm reassurance. A quick approving word, '
                    'then a clear, firm instruction at normal speaking volume.')
        if d.tone == 'worried':
            return 'Speak in English. ' + DIRECTION['worried']
        if d.tone == 'anxious' and asking_for_help(line):
            return ('Speak in English. Your voice is strained. Shout back a short, desperate reply '
                    'across the room. You need help now.')
        if d.tone == 'anxious':
            return 'Speak in English. Urgent and afraid. You are losing control. Fast but clear.'
        if d.tone in ('tense', 'urgent'):
            return 'Speak in English. Answer your colleague quickly, under pressure. Firm, projected and clear.'
        if actor == 'Sohee':
            return 'Speak in English. Alert, firm and professional. Speak quickly, giving a short status update to your team.'
        if actor == 'Vivian' and linked_reply(line):
            if line.spoken.startswith('Yes. '):
                return ('Speak in English. Report to the captain in one smooth sentence. '
                        'Calm and conversational, with a firm falling finish.')
            return ('Speak in English. Clear American English. A crisp and confident reply, '
                    'in one breath. Emphasize the new information and finish low.')
        if actor == 'Vivian':
            return ('Speak in English. A professional officer giving a concise, matter-of-fact '
                    'report to the captain. Natural conversational pace.')
        return 'Speak in English. Answer a colleague beside you. Brief and natural, in one breath with a confident falling finish.'
    if d.act == 'question':
        if d.ending == 'rise':
            return 'Speak in English. A genuine question. Check what you heard, with a small upward inflection at the end.'
        return 'Speak in English. Ask for information directly. Finish with a falling tone.'
    if d.act == 'warning' and d.intensity >= .95:
        # Asking this preset to shout can sustain the first word for seconds.
        if actor == 'Uncle_Fu':
            return ('Speak in English. A professional officer. Deliver a short urgent command '
                    'quickly and clearly. Firm, controlled voice.')
        # Keep the bearing attached to the hazard. A separate brace order
        # needs a stronger break between the two beats.
        if re.search(r"\b(port|starboard|aft|astern|dead ahead)\b", line.spoken, re.I) and not re.search(
                r"\b(brace|impact)\b", line.spoken, re.I):
            return ('Speak in English. Alarmed! Call out the threat and immediately give its direction. '
                    'Project clearly across a noisy room.')
        # Preserve the tested impact call, including the style prefix and seed.
        return 'Speak in English. ' + STYLE[d.style] + ' ' + DIRECTION['urgent']
    if d.act == 'report' and d.tone == 'urgent':
        return 'Speak in English. An urgent update for your team. Project clearly, quick and confident, with a decisive finish.'
    if d.act == 'recovery':
        return 'Speak in English. The emergency has passed. Give the all clear with audible relief. Still on duty, composed and clearly audible.'
    if d.act == 'order' and d.tone == 'frustrated' and '!' in line.spoken:
        return ('Speak in English. A short, sharp order under fire. Angry but controlled. '
                'Stress the first verb and project clearly.')
    if d.act == 'order' and d.tone in ('tense', 'urgent'):
        if re.match(r'(helm|tactical|engineering|science|operations|communications),', line.spoken, re.I):
            return STATION_ORDER
        return ('Speak in English. Issue a direct urgent order to your team. '
                'Stress the action. Clipped, clear and firm.')
    if d.act == 'order' and d.tone == 'frustrated':
        return 'Speak in English. Frustrated but professional. Fast, firm and clear. No shouting, speak in one breath.'
    if d.act == 'order':
        return 'Speak in English. ' + STYLE[d.style] + ' Give a clear direct order. Stress the action. Firm falling finish.'
    if d.act == 'readout':
        if d.tone == 'tense':
            return 'Speak in English. ' + STYLE['precise'] + ' ' + DIRECTION['tense']
        return 'Speak in English. Even tempo, measured and precise. Read every digit clearly.'
    if d.tone == 'tense' and d.style == 'steady':
        return 'Speak in English. A seasoned officer under pressure. Alert, controlled and clear. Articulate the whole report, even the final consonants.'
    if d.tone == 'anxious':
        return 'Speak in English. Urgent and afraid. You are losing control. Fast but clear.'
    if d.tone == 'calm' and d.style == 'steady' and actor == 'Ryan':
        return ('Speak in English. A professional officer giving a concise, matter-of-fact '
                'report to the captain. Natural conversational pace.')
    if d.tone == 'calm' and d.style == 'precise':
        if actor == 'Vivian' and line.spoken.count('.') == 1:
            return ('Speak in English. Report to the captain in one smooth sentence. '
                    'Calm and conversational, with a firm falling finish.')
        return 'Speak in English. Professional and calm. Lower your voice slightly at the end of the statement.'
    return 'Speak in English. ' + STYLE[d.style] + ' ' + DIRECTION[d.tone]


def level(parts, tone):
    """Use the existing prebuffer to estimate gain once, then preserve dynamics."""
    target = {'urgent': .17, 'frustrated': .155, 'anxious': .14, 'relieved': .12}.get(tone, .125)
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


def shape(parts, habit: Cadence):
    """Apply the officer's cadence to a continuous stream of levelled PCM."""
    if habit == Cadence(1., 1., 0.):
        yield from parts
        return
    # Use fixed analysis frames regardless of the model's chunk boundaries.
    # Only expand or contract sustained gaps. Keep breaths and stop consonants.
    frame = RATE // 50
    rest = np.empty(0, dtype='<i2')
    previous = filtered = phase = quiet = 0
    started = False

    def render(samples):
        nonlocal previous, filtered, phase, quiet, started
        x = samples.astype(float)
        if np.max(np.abs(x)) >= 150:
            quiet = 0
            started = True
        elif started:
            quiet += 1
        step = habit.pace if quiet <= 4 else 1. / habit.spacing
        # Interpolate from the last real sample. Carry fractional position
        # across every frame, even at a change of speed.
        positions = np.arange(phase, len(x), step)
        phase += len(positions) * step - len(x)
        wave = np.concatenate(([previous], x))
        previous = x[-1]
        wave[1:] += habit.presence * np.diff(wave)
        wave[0], filtered = filtered, wave[-1]
        y = np.interp(positions, np.arange(len(wave)), wave)
        return np.clip(y, -32767, 32767).astype('<i2').tobytes()

    for block in parts:
        data = np.concatenate((rest, np.frombuffer(block, '<i2')))
        end = len(data) // frame * frame
        rest = data[end:].copy()
        if end:
            yield b''.join(render(data[i:i+frame]) for i in range(0, end, frame))
    if len(rest):
        tail = render(rest)
        if tail:
            yield tail


def load(root):
    os.environ['HF_HUB_OFFLINE'] = '1'
    os.environ['TOKENIZERS_PARALLELISM'] = 'false'
    import mlx.core as mx
    from mlx_audio.tts.utils import load_model
    # Older bank commands supplied the model directory itself.
    folder = root / 'qwen' if (root / 'qwen').is_dir() else root
    model = load_model(str(folder.resolve()))

    def chunks(line):
        text = (linked_reply(line) or line.spoken).replace('Khitomer', 'Kitomer')
        delivery = projected_delivery(line)
        instruction, temperature = delivery or (general_direction(line), .73)
        mx.random.seed(performance_seed(line))
        parts = model.generate_custom_voice(text=text, language='English',
                    speaker=speaker(line.voice.seed, line.voice.bank), instruct=instruction,
                    temperature=temperature, max_tokens=min(250, 26+len(text)*2),
                    verbose=False, stream=True, streaming_interval=STREAM_INTERVAL)
        for part in parts:
            y = np.asarray(part.audio, dtype='f').ravel()
            if part.sample_rate != RATE or not np.isfinite(y).all():
                raise ValueError('invalid audio')
            if len(y):
                yield y.copy()

    def synth(line):
        parts = level(chunks(line), line.delivery.tone)
        habit = line.voice.cadence(line.delivery.act)
        if line.delivery.act == 'acknowledgement':
            habit = replace(habit, spacing=max(.68, min(.9, line.delivery.pause)))
        elif line.delivery.act == 'recovery' and speaker(line.voice.seed, line.voice.bank) == 'Sohee':
            # Shorten long silences between clauses in the all-clear.
            habit = replace(habit, spacing=.56)
        if line.delivery.act == 'recovery' and line.take and projection(line):
            habit = replace(habit, pace=habit.pace * (1., 1.012, .985, 1.019)[line.take],
                            spacing=habit.spacing * (1., .90, 1.13, 1.05)[line.take])
        return shape(parts, habit)
    return synth
