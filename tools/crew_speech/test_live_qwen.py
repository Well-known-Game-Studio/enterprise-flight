"""Exercise the streaming protocol without MLX, model weights or an audio device."""
import json
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import numpy as np

from live_qwen import PREBUFFER as GAIN_WINDOW, level, direction, speaker, performance_seed, projected_delivery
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

    def test_forecast_never_streams_and_yields_to_a_new_alert(self):
        self.job.unlink()
        predicted = self.request('3')
        def generate(row):
            yield BLOCK * 2
            self.assertFalse(predicted.with_suffix('.live').exists())
            (self.queue / ('0-' + 'B'*32 + '-' + 'C'*32 + '.job')).touch()
            yield BLOCK
        # A low-confidence prediction is dropped, not restarted every time
        # the foreground queue becomes quiet.
        with patch('worker.time.sleep') as throttle:
            self.assertIsNone(process(predicted, self.cache, generate))
            throttle.assert_called_once()
        self.assertFalse(self.target.exists())
        self.assertFalse(predicted.with_suffix('.part').exists())

    def test_requested_forecast_finishes_once(self):
        self.job.unlink()
        predicted = self.request('3')
        def generate(row):
            yield BLOCK * 2
            self.request('1')
            yield BLOCK
        with patch('worker.time.sleep') as throttle:
            process(predicted, self.cache, generate)
            throttle.assert_called_once()
        process(self.request('1'), self.cache, lambda _: self.fail('generated the same take twice'))
        self.assertEqual(self.target.read_bytes(), BLOCK * 3)

    def test_sampling_keeps_identity_and_leaves_impact_alone(self):
        def pilot(words, tone, act='acknowledgement'):
            return plan(dict(seed=3402795419, bank='f', species='Human', tone=tone,
                             style='steady', text=words, act=act))
        for words, tone, act, offset in [
                ('Holding course.', 'tense', 'acknowledgement', 3),
                ("It's jammed. Give me a second!", 'anxious', 'acknowledgement', 0),
                ("I can't hold this course much longer!", 'anxious', 'acknowledgement', 2),
                ("Steering restored. We're clear, Captain.", 'relieved', 'recovery', 3),
                ('Brace for impact!', 'urgent', 'warning', 0)]:
            line = pilot(words, tone, act)
            self.assertEqual(performance_seed(line), line.sample_seed + offset)
            self.assertEqual(performance_seed(line), performance_seed(pilot(words, tone, act)))
            self.assertEqual(speaker(line.voice.seed, line.voice.bank), 'Sohee')
            self.assertEqual(line.spoken, words)

    def test_projection_keeps_the_speaker_and_distinguishes_fear(self):
        for seed in (3402795419, 2291139593):
            row = dict(seed=seed, bank='f', species='Human', style='steady',
                       text="We're losing the signal.")
            for act in ('report', 'acknowledgement'):
                for take in range(4):
                    lines = [plan(dict(row, act=act, tone=tone, take=take))
                             for tone in ('tense', 'anxious', 'worried')]
                    self.assertEqual(lines[0].voice, lines[1].voice)
                    self.assertEqual(lines[0].spoken, lines[1].spoken)
                    self.assertEqual(len({direction(line) for line in lines}), 3)
                    for line in lines:
                        instruction, temperature = projected_delivery(line)
                        self.assertEqual(direction(line), instruction)
                        self.assertLessEqual(temperature, .75)
                        self.assertNotRegex(instruction.lower(), 'whisper|breath|sigh|quiet')
                        self.assertEqual(line.text, row['text'])

    def test_projected_report_matches_automatic_delivery(self):
        for seed in (3402795419, 2291139593):
            row = dict(seed=seed, bank='f', species='Human', style='steady', tone='anxious',
                       text="Captain, she's still coming. We're losing steering!")
            seeds, keys, settings = set(), set(), set()
            for take in range(4):
                auto = plan(dict(row, take=take))
                direct = plan(dict(row, take=take, act='report'))
                self.assertEqual(auto.delivery.act, 'report')
                self.assertNotEqual(auto.key, direct.key)
                self.assertEqual(performance_seed(auto), performance_seed(direct))
                seeds.add(performance_seed(auto))
                keys.add(auto.key)
                settings.add(projected_delivery(auto))
            self.assertEqual(len(seeds), 1)
            self.assertEqual(len(keys), 4)
            self.assertEqual(len(settings), 4)

    def test_projection_preserves_specialized_cues(self):
        for seed in (3402795419, 2291139593):
            for act, words in [('readout', 'Bearing 014.'), ('question', 'How long?'),
                               ('order', 'Raise shields.'), ('warning', 'Brace for impact!')]:
                line = plan(dict(seed=seed, bank='f', species='Human', style='steady',
                                 tone='anxious', text=words, act=act))
                self.assertIsNone(projected_delivery(line))
                self.assertEqual(performance_seed(line), line.sample_seed)

    def test_closing_reassurance_preserves_the_engineers_voice(self):
        base = dict(seed=1053093759, bank='m', species='Human', style='steady')
        order = plan(dict(base, tone='frustrated', act='order', text='Cut the power!'))
        reply = plan(dict(base, tone='calm', act='acknowledgement', text='Good. Keep her steady.'))
        self.assertEqual(order.voice, reply.voice)
        self.assertIsNone(projected_delivery(order))
        self.assertIn('conversational', direction(reply))
        self.assertEqual(projected_delivery(reply)[1], .48)
        self.assertEqual(performance_seed(reply), reply.sample_seed)

    def test_recovery_keeps_first_person_and_technical_reports_distinct(self):
        row = dict(seed=3402795419, bank='f', species='Human', tone='relieved',
                   style='steady', act='recovery')
        personal = plan(dict(row, text="I've got the helm back. We're clear."))
        status = plan(dict(row, text="Steering restored. We're clear, Captain."))
        self.assertEqual(personal.voice, status.voice)
        self.assertEqual(projected_delivery(personal), projected_delivery(status))
        self.assertEqual(performance_seed(personal), personal.sample_seed + 4)
        self.assertEqual(performance_seed(status), status.sample_seed + 3)

    def test_inferred_all_clear_matches_directed_take_and_keeps_retry(self):
        row = dict(seed=3402795419, bank='f', species='Human', tone='relieved',
                   style='steady', text="Steering restored. We're clear, Captain.")
        for take in range(4):
            inferred = plan(dict(row, take=take))
            directed = plan(dict(row, take=take, act='recovery'))
            self.assertNotEqual(inferred.key, directed.key)
            self.assertEqual(performance_seed(inferred), performance_seed(directed))
            self.assertEqual(performance_seed(plan(dict(row, take=take, retry=1))),
                             performance_seed(inferred) + 1)

    def test_recovery_buffers_a_second_block_only_for_normal_priority(self):
        self.payload = self.payload.replace('urgent', 'relieved').replace('Shields up!', 'All clear.')
        self.key = key_for(unpack(self.payload))
        for priority in ('1', '0'):
            job = self.request(priority)
            live = job.with_suffix('.live')

            def chunks(line):
                yield BLOCK * 2
                self.assertEqual(live.exists(), priority == '0' and sys.platform != 'win32')
                yield BLOCK * 2
                if sys.platform != 'win32':
                    self.assertEqual(live.read_bytes(), BLOCK * 4)

            process(job, self.cache, chunks)
            (self.cache / (self.key + '.pcm')).unlink()

    def test_addressed_question_and_grouped_bearing(self):
        row = dict(seed=2291139593, bank='f', species='Vulcan', style='precise', tone='calm')
        question = plan(dict(row, text='Helm, can you bring us any closer?'))
        bearing = plan(dict(row, text='Bearing 014, mark 006.'))
        self.assertIn('colleague', direction(question))
        self.assertIn('groups', direction(bearing))
        self.assertEqual(bearing.spoken, 'Bearing zero one four, mark zero zero six.')
        self.assertEqual(bearing.text, 'Bearing 014, mark 006.')
        self.assertIsNone(projected_delivery(plan(dict(row, text='Bearing 014.'))))
        self.assertIsNone(projected_delivery(plan(dict(row, tone='tense', text=question.text))))

    def test_slow_decoder_adds_reserve_only_for_routine_speech(self):
        for priority, seconds, immediate in [('1', .95, False), ('0', .95, True), ('1', .20, True)]:
            job = self.request(priority)
            live = job.with_suffix('.live')

            def chunks(line):
                yield BLOCK * 2
                self.assertEqual(live.exists(), immediate and sys.platform != 'win32')
                yield BLOCK * 2
                self.assertEqual(live.exists(), sys.platform != 'win32')

            with patch('worker.time.monotonic', side_effect=[0., seconds]):
                process(job, self.cache, chunks)
            self.assertEqual(self.target.read_bytes(), BLOCK * 4)
            self.target.unlink()

    def test_alert_and_confirmations_use_context(self):
        def cue(words, act='report'):
            return plan(dict(seed=3856566712, bank='m', species='Vulcan', tone='calm',
                             style='precise', text=words, act=act))
        alert = cue('Yellow alert. Shields up.')
        self.assertNotEqual(direction(alert), direction(cue('All decks secure.')))
        confirmed = cue('Shield power confirmed.', 'acknowledgement')
        self.assertNotEqual(direction(confirmed), direction(alert))
        self.assertEqual(alert.voice, confirmed.voice)
        self.assertEqual(alert.delivery.tone, 'calm')

    def test_truncated_cache_does_not_suppress_regeneration(self):
        for size in (0, 2, 9598, 9601, 1152002):
            self.target.write_bytes(b'\x01' * size)
            process(self.job, self.cache, lambda _: [BLOCK])
            self.assertEqual(self.target.read_bytes(), BLOCK)
        for size in (9600, 1152000):
            self.target.write_bytes(b'\x01' * size)
            process(self.job, self.cache, lambda _: self.fail('valid boundary clip regenerated'))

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
