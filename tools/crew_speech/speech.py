"""Model-independent contract for bridge speech. No synthesis or device dependencies."""
from configparser import ConfigParser
from dataclasses import dataclass
from hashlib import md5
from importlib import import_module
from pathlib import Path
import re
from typing import Iterable, Protocol

RATE = 24000
TONES = {'calm', 'tense', 'worried', 'anxious', 'urgent', 'frustrated', 'relieved'}
STYLES = {'steady', 'warm', 'precise', 'brisk'}
ACTS = {'report', 'warning', 'order', 'question', 'readout', 'recovery', 'acknowledgement'}


@dataclass(frozen=True)
class Cadence:
    pace: float
    spacing: float
    presence: float


# Relative to the actor's normal speaking voice. Temperament and emotional
# state are separate, so two officers of the same species need not sound alike.
DIALECTS = {
    'Human': Cadence(1., 1., 0.),
    'Vulcan': Cadence(.976, 1.16, .08),
    'Klingon': Cadence(.944, .88, -.18),
    'Andorian': Cadence(1.032, .94, .15),
    'Tellarite': Cadence(.963, .82, -.12),
    'Orion': Cadence(.985, 1.08, -.05),
    'Romulan': Cadence(.99, 1.13, .13),
    'Caitian': Cadence(1.021, 1.08, .06),
}


@dataclass(frozen=True)
class Voice:
    seed: int
    bank: str
    species: str

    def cadence(self, act: str) -> Cadence:
        # Keep the emergency call immediate and digit groups evenly spaced.
        if act in ('warning', 'readout'):
            return DIALECTS['Human']
        base = DIALECTS.get(self.species, DIALECTS['Human'])
        # Different seed bits for each habit, independent of the casting bits.
        def offset(shift):
            return ((self.seed >> shift) & 255) / 127.5 - 1.
        return Cadence(base.pace * (1. + .031 * offset(12)),
                       base.spacing * (1. + .22 * offset(20)),
                       base.presence + .09 * offset(4))


@dataclass(frozen=True)
class Delivery:
    act: str
    tone: str
    style: str
    ending: str            # rise / fall / level
    tempo: float           # relative to this officer's natural speaking rate
    intensity: float       # 0..1, independent of mixer priority
    pause: float           # relative clause spacing


@dataclass(frozen=True)
class Performance:
    voice: Voice
    text: str              # verbatim caption
    spoken: str            # expanded ranks, headings, punctuation
    delivery: Delivery
    take: int
    key: str               # request identity within this adapter and revision
    sample_seed: int


class Adapter(Protocol):
    def __call__(self, line: Performance) -> Iterable[bytes]:
        """Yield consecutive blocks of 24 kHz mono signed little-endian PCM16.

        Set whole_line = True on the callable if the first block is the whole line. It is then kept even when
        the game has dropped the request meanwhile."""
        ...


def valid_clip_size(size):
    """Mono PCM16, 200 ms to 24 s. Keep in sync with BridgeSpeech::ValidSize."""
    return RATE * 2 // 5 <= size <= RATE * 48 and size % 2 == 0


def registry():
    config = ConfigParser(interpolation=None)
    config.read(Path(__file__).with_name('models.ini'), encoding='utf-8')
    return config


def load_adapter(name: str, root: Path) -> Adapter:
    # Executable code comes only from the trusted checkout, never from a speech job.
    config = registry()
    if name not in config.sections():
        raise ValueError('unregistered speech adapter')
    module = config[name]['Adapter']
    if not re.fullmatch('[a-z][a-z0-9_]*', module):
        raise ValueError('invalid adapter module')
    return import_module(module).load(root)


def key_for(row):
    fields = [row['seed'], row['bank'], row['species'], row['tone'], row['style'], row.get('take', 0), row['text']]
    if row.get('act', 'auto') != 'auto':
        fields.append(row['act'])
    return md5('\n'.join(map(str, fields)).encode('utf-8')).hexdigest().upper()


def unpack(payload):
    fields = payload.split('\n')
    if len(fields) not in (7, 8):
        raise ValueError('invalid speech request')
    seed, bank, species, tone, style, take, text = fields[:7]
    return dict(seed=int(seed), bank=bank, species=species, tone=tone, style=style,
                take=int(take), text=text, act=fields[7] if len(fields) == 8 else 'auto')


def interpret(text, tone):
    if text.endswith('?'):
        return 'question'
    if tone == 'urgent' and re.search(r'\b(?:brace|incoming|collision|impact|red alert)\b', text, re.I):
        return 'warning'
    if re.search(r'\b(bearing|heading|course)\s+\d', text, re.I):
        return 'readout'
    if tone == 'relieved':
        return 'recovery'
    # Don't mistake a tactical status ("Fire on deck ...") for a firing order.
    command = re.sub(r'^(?:helm|tactical|engineering|science|operations|communications),\s*', '', text, flags=re.I)
    if re.match(r'(?:I need |Raise |Lower |Divert |Route |Engage |Disengage |Hold |Cut |Switch |'
                r'Reverse |Stand by\b|Hard (?:to )?(?:port|starboard)\b|Fire(?:[.!]|$| (?:phasers|torpedo(?:es)?|at|when)\b))',
                command, re.I):
        return 'order'
    if tone == 'urgent' and re.search(r'\b(torpedo(?:es)?|overload)\b', text, re.I):
        return 'warning'
    return 'report'


def plan(row) -> Performance:
    voice = Voice(row['seed'], row['bank'], row['species'])
    text, take = row['text'], row.get('take', 0)
    tone, style = row['tone'], row['style']
    act = row.get('act', 'auto')
    if (voice.bank not in ('m', 'f', 'x') or not 0 <= voice.seed < 2**32 or take not in range(4)
            or not text.strip() or len(text) > 240 or any(c in text + voice.species for c in '\r\n\x00')
            or tone not in TONES or style not in STYLES):
        raise ValueError('invalid speech request')
    if act == 'auto':
        act = interpret(text, tone)
    if act not in ACTS:
        raise ValueError('unknown speech act')
    # Emotional state colours the report. A technical readout still needs clear digits.
    tempo, intensity, pause = {
        'calm': (1., .35, 1.), 'tense': (1.07, .55, .88),
        'worried': (1.08, .62, .91), 'anxious': (1.09, .68, .94), 'urgent': (1.16, .86, .73),
        'frustrated': (1.02, .71, .92), 'relieved': (.97, .38, 1.08)
    }[tone]
    ending = 'fall'
    if act == 'question':
        ending = 'fall' if re.match(r'^(who|what|where|when|why|how)\b', text, re.I) else 'rise'
    elif act == 'readout':
        ending, tempo, intensity, pause = 'level', .97, min(.48, intensity), 1.06
    elif act == 'warning':
        intensity = 1. if tone == 'urgent' else max(.65, intensity)
    elif act == 'acknowledgement':
        # Retain the speaker's state but finish a reply in a single short beat.
        tempo, intensity, pause = min(1.13, tempo*1.055), min(.7, intensity), .74
    elif act == 'recovery':
        intensity = min(intensity, .45)
    elif act == 'report' and tone == 'calm':
        intensity = .30
    habit = voice.cadence(act)
    delivery = Delivery(act, tone, style, ending, tempo * habit.pace, intensity, pause * habit.spacing)
    spoken = normalize(text).strip()
    if act == 'question':
        spoken = spoken.rstrip('.!')
        if not spoken.endswith('?'):
            spoken += '?'
    elif spoken.endswith('?'):
        spoken = spoken.rstrip('?') + '.'
    elif not spoken.endswith(('.', '!')):
        spoken += '.'
    key = key_for(row)
    return Performance(voice, text, spoken, delivery, take, key,
                       int(key[:7], 16) + row.get('retry', 0))


DIGITS = 'zero one two three four five six seven eight nine'.split()


def normalize(text):
    text = text.replace('’', "'")
    text = re.sub(r'\bLt\.\s*Cmdr\.', 'Lieutenant Commander', text, flags=re.I)
    text = re.sub(r'\bCmdr\.', 'Commander', text, flags=re.I)
    text = re.sub(r'\bLt\.', 'Lieutenant', text, flags=re.I)
    text = re.sub(r'\bU\.?S\.?S\.?\s+', 'U S S ', text)
    def digits(value):
        return ' '.join(DIGITS[int(n)] for n in value)

    text = re.sub(r'\b(NCC|NX)[- ]([0-9]+)(?:-([A-Z]))?\b',
                  lambda m: ' '.join(m[1]) + ' ' + digits(m[2]) +
                  (' ' + m[3] if m[3] else ''), text)
    text = re.sub(r'\b(EPS|RCS|EVA|ECM|EMH)\b', lambda m: ' '.join(m[1]), text)
    text = re.sub(r'\b(bearing|heading|course) ([0-9]{3})\b(?:(,? mark )([0-9]{1,3})\b)?',
                  lambda m: m[1] + ' ' + digits(m[2]) + (m[3] + digits(m[4]) if m[3] else ''),
                  text, flags=re.I)
    text = re.sub(r'\b(warp(?: factor)?) ([0-9])(?:\.([0-9]+))?\b(?!\.[0-9])',
                  lambda m: m[1] + ' ' + digits(m[2]) + (' point ' + digits(m[3]) if m[3] else ''),
                  text, flags=re.I)
    return re.sub(r'(?<=\d)%', ' percent', text)
