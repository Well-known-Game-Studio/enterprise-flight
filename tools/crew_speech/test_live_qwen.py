"""Exercise the streaming protocol without MLX, model weights or an audio device."""
import json
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

import numpy as np

from live_qwen import PREBUFFER as GAIN_WINDOW, level, direction, speaker
from speech import key_for, plan, unpack
from worker import PREBUFFER, process

BLOCK = b'\x02\x04' * (PREBUFFER // 2)


class LiveSpeech(unittest.TestCase):
    def setUp(self):
        work = TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.queue = Path(work.name)
        self.cache = self.queue / 'clips'
        self.cache.mkdir()
        self.payload = "17\nm\nHuman\nurgent\nsteady\n0\nShields up!"
        self.key = key_for(unpack(self.payload))
        self.target = self.cache / (self.key + '.pcm')
        self.job = self.request('0')
        self.live = self.job.with_suffix('.live')

    def request(self, priority):
        job = self.queue / (priority + '-' + self.key + '-' + 'A'*32 + '.job')
        job.write_text(self.payload)
        return job

    def test_ensemble_cast_survives_style_tone_and_take_changes(self):
        rows = json.loads(Path(__file__).with_name('drill.json').read_text())
        for row in rows:
            self.assertEqual(row['voice'], speaker(row['seed'], row['bank']))
        self.assertIn('relief', direction(plan(rows[14])))
        self.assertNotEqual(direction(plan(rows[4])), direction(plan(rows[14])))

    def test_casting_drill_and_restrained_warnings(self):
        rows = json.loads(Path(__file__).with_name('casting.json').read_text())
        for calm, urgent in zip(rows[:6], rows[6:]):
            self.assertEqual(plan(calm).voice, plan(urgent).voice)
            self.assertEqual(speaker(calm['seed'], calm['bank']), calm['voice'])
            self.assertEqual(plan(urgent).delivery.act, 'warning')
            if urgent['voice'] == 'Uncle_Fu':
                self.assertNotIn('Shout', direction(plan(urgent)))
                self.assertIn('controlled', direction(plan(urgent)))

    def test_gain_does_not_pump_or_boost_pauses(self):
        y = np.tile([-.08, .08], GAIN_WINDOW//4)
        result = list(level([y, y, y*.001, y], 'urgent'))
        self.assertEqual(result[0], result[-1]*2)
        self.assertLess(np.std(np.frombuffer(result[1], '<i2')), 8.)
        self.assertEqual(len(b''.join(level([y], 'urgent'))), 2*len(y))

    def test_publish_prefix_then_cache_once(self):
        def chunks(row):
            yield BLOCK
            self.assertFalse(self.live.exists())
            yield BLOCK
            if sys.platform != 'win32':
                self.assertEqual(self.live.read_bytes(), BLOCK * 2)
            self.assertFalse(self.target.exists())
            yield BLOCK
        process(self.job, self.cache, chunks)
        self.assertFalse(self.live.exists())
        self.assertEqual(self.target.read_bytes(), BLOCK * 3)
        process(self.job, self.cache, lambda r: self.fail('repeated inference'))

    def test_shutdown_discards_an_unfinished_stream(self):
        def chunks(line):
            yield BLOCK * 2
            raise SystemExit(0)

        with self.assertRaises(SystemExit):
            process(self.job, self.cache, chunks)
        self.assertFalse(self.live.exists())
        self.assertFalse(self.job.with_suffix('.part').exists())
        self.assertFalse(self.target.exists())

    def test_cancel_during_speech(self):
        def chunks(row):
            yield BLOCK * 2
            self.job.unlink()
            yield BLOCK
        process(self.job, self.cache, chunks)
        self.assertFalse(self.live.exists())
        self.assertFalse(self.target.exists())

    def test_preempt_unrelated_prediction_and_promote_matching_one(self):
        self.job.unlink()
        warm = self.request('2')
        other = self.queue / ('1-' + 'B'*32 + '-' + 'C'*32 + '.job')
        other.touch()
        self.assertEqual(process(warm, self.cache, lambda r: [BLOCK]), 'defer')
        self.assertFalse(self.target.exists())
        other.unlink()
        self.request('0')
        def chunks(row):
            yield BLOCK * 2
            self.assertFalse(warm.with_suffix('.live').exists())
        process(warm, self.cache, chunks)
        self.assertEqual(self.target.read_bytes(), BLOCK * 2)

    def test_failed_generation_cannot_poison_cache(self):
        for invalid in ([BLOCK*2, b'x'], [b'\0'*60000], [BLOCK*110]):
            with self.assertRaises(ValueError):
                process(self.job, self.cache, lambda r: invalid)
            self.assertFalse(self.target.exists())
            self.assertFalse(self.live.exists())
        self.job.write_text(self.payload + ' altered')
        with self.assertRaises(ValueError):
            process(self.job, self.cache, lambda r: [BLOCK])


if __name__ == '__main__':
    unittest.main()
