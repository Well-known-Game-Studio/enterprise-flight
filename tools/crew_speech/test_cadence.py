"""Exercise officer traits and streaming continuity without loading weights."""
from dataclasses import replace
import unittest

import numpy as np

from live_qwen import PREBUFFER as GAIN_WINDOW, STREAM_INTERVAL, level, shape, speaker
from speech import DIALECTS, RATE, Voice, plan
from worker import PREBUFFER


class TestCadence(unittest.TestCase):
    def test_persistent_habits_and_fallback(self):
        row = dict(seed=0x12345678, bank='x', species='Vulcan', tone='calm',
                   style='precise', text='A ship. Closing fast.')
        normal = plan(row)
        anxious = plan(dict(row, take=3, tone='anxious', text='Hull pressure falling.'))
        self.assertEqual(normal.voice.cadence('report'), anxious.voice.cadence('report'))
        self.assertNotEqual(normal.delivery, anxious.delivery)
        self.assertNotEqual(normal.delivery, plan(dict(row, seed=0x13445678)).delivery)
        self.assertEqual(plan(dict(row, species='Unknown')).delivery,
                         plan(dict(row, species='Human')).delivery)
        for act in ('warning', 'readout'):
            self.assertEqual(plan(dict(row, act=act)).delivery,
                             plan(dict(row, act=act, seed=5, species='Klingon')).delivery)

    def test_preset_coverage(self):
        self.assertEqual({speaker(i, 'x') for i in range(16)},
                         {'Sohee', 'Vivian', 'Ryan', 'Aiden', 'Uncle_Fu', 'Dylan'})
        for seed in range(16):
            self.assertEqual(speaker(seed, 'x'), speaker(seed, 'f' if seed & 1 else 'm'))

    def test_stream_matches_single_block_and_preserves_boundaries(self):
        pcm = (np.sin(np.arange(RATE) * .07) * 26000).astype('<i2')
        pcm[3000:8400] = 0
        results = set()
        for species in DIALECTS:
            habit = Voice(77, 'm', species).cadence('report')
            whole = b''.join(shape([pcm.tobytes()], habit))
            many = (a.tobytes() for a in np.split(pcm, [1, 12, 479, 1018, 4210, 8271, 23521]))
            self.assertEqual(whole, b''.join(shape(many, habit)))
            results.add(whole)
        self.assertEqual(len(results), len(DIALECTS))

    def test_first_prefix_ready_without_extra_inference_step(self):
        self.assertEqual(GAIN_WINDOW, int(STREAM_INTERVAL * RATE))
        def parts():
            yield np.sin(np.arange(GAIN_WINDOW) * .07) * .06
            self.fail('Waited for another block')
        for species in DIALECTS:
            habit = Voice(0xffffffff, 'm', species).cadence('report')
            self.assertGreaterEqual(len(next(shape(level(parts(), 'tense'), habit))), PREBUFFER * 2)

    def test_quiet_gaps_only(self):
        audio = np.full(RATE, 4200, '<i2')
        audio[6000:18000] = 0
        base = DIALECTS['Human']
        self.assertEqual(b''.join(shape([audio.tobytes()], base)), audio.tobytes())
        longer = b''.join(shape([audio.tobytes()], replace(base, spacing=1.25)))
        self.assertAlmostEqual(len(longer)/2, RATE + .25 * RATE * .42, delta=RATE*.012)
