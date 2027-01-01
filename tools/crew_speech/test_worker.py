"""Run with the local voice environment. No model weights or sound device required."""
import io
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import numpy as np

import worker
import kokoro_adapter as kokoro
from speech import key_for, unpack
from breathing import breathe
from prosody import controls, normalize, READINGS
from audition import officer


class TestBridgeRenderer(unittest.TestCase):
    def test_blend_coverage(self):
        for bank, pairs in kokoro.BANKS.items():
            # Include all combinations of the old six-way and new bit selections.
            seen = [kokoro.blend(i, bank)[:2] for i in range(48)]
            self.assertEqual(set(seen), set(pairs))
            self.assertEqual({seen.count(pair) for pair in pairs}, {6})

    def test_blend_is_stable(self):
        class TestModel:
            def get_voice_style(self, name):
                return np.full((1, 256), float(sum(map(ord, name))))

        def fake(model, voice, text, lang, pace, tone, take, style, delivery):
            blends.append((voice[0, 0], lang, voice[0, 128]))
            speed, _, _ = controls('kˈæptən, ʃˈiːldz.', tone, take, style)
            return .15 * np.sin(np.arange(int(kokoro.RATE / (pace * speed))) * .052)

        synth_patch = patch.object(kokoro, 'synthesize', side_effect=fake)
        synth_patch.start()
        self.addCleanup(synth_patch.stop)
        blends = []
        voice = officer('Rhys Dahl|Human|Kyoto, Earth', 'm')
        self.assertEqual(voice[0], 4183764033)
        model = TestModel()

        def synth(tone='calm', take=0, species='Human'):
            x = kokoro.render(model, *voice, species, tone, take, 'Captain, the shields are back online.')
            self.assertTrue(0 < np.max(np.abs(x)) < 32767)
            return x.tobytes()

        self.assertEqual(synth(), synth())
        self.assertEqual(len({synth(take=i) for i in range(4)}), 4)
        self.assertEqual(len({synth(tone=t) for t in kokoro.READINGS}), len(kokoro.READINGS))
        self.assertEqual(len({synth(species=s) for s in kokoro.SPECIES}), 8)
        self.assertEqual(synth(), synth(species='Unlisted'))
        self.assertEqual(len({b[:2] for b in blends}), 1)
        self.assertGreater(len({b[2] for b in blends}), 1)

    def test_answers_wait_for_questions_and_yield_to_alerts(self):
        with TemporaryDirectory() as directory:
            root = Path(directory)
            def queue(name, timestamp):
                p = root / (name + '.job')
                p.touch()
                worker.os.utime(p, (timestamp, timestamp))
                return p
            prediction = queue('3-A', 99)
            warm = queue('2-1', 100)
            question = queue('1-F', 101)
            answer = queue('1-0', 102)
            alert = queue('0-Z', 103)
            for expected in (alert, question, answer, warm, prediction):
                self.assertEqual(worker.next_job(root), expected)
                expected.unlink()
            self.assertIsNone(worker.next_job(root))

    def test_emergency_first_and_no_duplicate_inference(self):
        with TemporaryDirectory() as directory:
            root = Path(directory)
            queue = root / 'session'
            queue.mkdir()
            alive = queue / 'alive'
            alive.touch()
            played = []

            def render(line):
                played.append(line.text)
                yield np.full(7000, 500, '<i2').tobytes()

            for priority, text in [('1', 'Routine'), ('2', 'Alert'), ('0', 'Alert')]:
                payload = '12\nm\nVulcan\nurgent\nsteady\n0\n' + text
                key = key_for(unpack(payload))
                path = queue / (priority + '-' + key + '-' + 'A'*32 + '.job')
                path.write_text(payload, encoding='utf-8')
            with patch.object(worker, 'load_adapter', return_value=render), \
                    patch.object(worker.time, 'sleep', side_effect=lambda _: worker.os.utime(alive, (1, 1))):
                worker.serve(root, queue, 'unused')
            self.assertEqual(played, ['Alert', 'Routine'])
            self.assertEqual(list(queue.glob('*.job')), [])
            self.assertEqual(len(list((root / 'clips').glob('*.pcm'))), 2)

    def test_prediction_backoff_does_not_delay_an_emergency(self):
        with TemporaryDirectory() as directory:
            root = Path(directory)
            queue = root / 'session'
            queue.mkdir()
            alive = queue / 'alive'
            alive.touch()
            elapsed = 0.
            starts = {}

            def enqueue(priority, words):
                payload = '12\nm\nVulcan\ncalm\nsteady\n0\n' + words
                key = key_for(unpack(payload))
                (queue / (priority + '-' + key + '-' + 'A'*32 + '.job')).write_text(payload)

            def render(line):
                starts[line.text] = elapsed
                yield np.full(7000, 500, '<i2').tobytes()

            def advance(seconds):
                nonlocal elapsed
                if elapsed == 0.:
                    enqueue('0', 'Alert')
                elapsed += seconds
                if elapsed > 1. or not list(queue.glob('*.job')):
                    worker.os.utime(alive, (1, 1))

            enqueue('1', 'Direct')
            enqueue('3', 'Possible')
            with patch.object(worker, 'load_adapter', return_value=render), \
                    patch.object(worker.time, 'sleep', side_effect=advance), \
                    patch.object(worker.time, 'monotonic', side_effect=lambda: elapsed):
                worker.serve(root, queue, 'unused')
            self.assertEqual(list(starts), ['Direct', 'Alert', 'Possible'])
            self.assertLess(starts['Alert'], .1)
            self.assertGreaterEqual(starts['Possible'] - starts['Alert'], .4)

    def test_finished_line_is_kept(self):
        """Kokoro makes a line in one go: dropped or displaced meanwhile, it is there when it is asked for again."""
        with TemporaryDirectory() as directory:
            root = Path(directory)
            cache = root / 'clips'
            cache.mkdir()
            sound = np.full(7000, 500, '<i2').tobytes()

            def enqueue(priority, words):
                payload = '12\nm\nVulcan\ncalm\nsteady\n0\n' + words
                key = key_for(unpack(payload))
                path = root / (priority + '-' + key + '-' + 'A'*32 + '.job')
                path.write_text(payload)
                return path, cache / (key + '.pcm')

            for whole in (True, False):
                for priority in ('1', '3'):
                    job, clip = enqueue(priority, f'Line {whole} {priority}')

                    def render(line):
                        if priority == '1':
                            job.unlink()
                        else:
                            enqueue('0', 'Alert')
                        yield sound
                    render.whole_line = whole
                    self.assertIsNone(worker.process(job, cache, render))
                    self.assertEqual(clip.exists(), whole)
                    for left in root.glob('*.*'):
                        self.assertEqual(left.suffix, '.job')
                        left.unlink()

    def test_kokoro_says_that_it_makes_whole_lines(self):
        with TemporaryDirectory() as directory, patch.object(kokoro, 'performance_model'):
            root = Path(directory)
            with self.assertRaisesRegex(FileNotFoundError, 'kokoro.onnx is missing from'):
                kokoro.load(root)
            (root / 'kokoro.onnx').touch()
            with self.assertRaisesRegex(FileNotFoundError, 'voices.bin is missing from'):
                kokoro.load(root)
            (root / 'voices.bin').touch()
            self.assertTrue(kokoro.load(root).whole_line)

    def test_reason_and_locked_files(self):
        """A line that fails says why. A file that something else holds for a moment does not end the voices."""
        with TemporaryDirectory() as directory:
            root = Path(directory)
            queue = root / 'session'
            queue.mkdir()
            alive = queue / 'alive'
            alive.touch()
            made = []

            def enqueue(words):
                payload = '12\nm\nVulcan\ncalm\nsteady\n0\n' + words
                path = queue / ('1-' + key_for(unpack(payload)) + '-' + 'A'*32 + '.job')
                path.write_text(payload)
                return path

            def render(line):
                made.append(line.text)
                if line.text == 'Bad':
                    raise ValueError('bad synthesis')
                if line.text == 'Dropped':
                    dropped.unlink()
                    raise ValueError('nobody asks')
                yield np.full(7000, 500, '<i2').tobytes()

            bad = enqueue('Bad')
            dropped = enqueue('Dropped')
            good = enqueue('Good')
            held = {'stat': 3, 'unlink': 3, 'replace': 3}
            real = {'stat': Path.stat, 'unlink': Path.unlink, 'replace': worker.os.replace}

            def busy(what, applies):
                def call(path, *args, **kwargs):
                    if applies(path) and held[what]:
                        held[what] -= 1
                        raise PermissionError(what)
                    return real[what](path, *args, **kwargs)
                return call

            def wait(_):
                if not list(queue.glob('*.job')):
                    worker.os.utime(alive, (1, 1))

            log = io.StringIO()
            with patch.object(worker, 'load_adapter', return_value=render), \
                    patch.object(worker.time, 'sleep', side_effect=wait), \
                    patch.object(Path, 'stat', busy('stat', lambda p: p.name == 'alive')), \
                    patch.object(Path, 'unlink', busy('unlink', lambda p: p == good)), \
                    patch.object(worker.os, 'replace', busy('replace', lambda p: True)), \
                    patch.object(worker.sys, 'stderr', log):
                worker.serve(root, queue, 'unused')
            self.assertEqual(held, dict.fromkeys(held, 0))
            self.assertEqual(sorted(made), ['Bad', 'Dropped', 'Good'])  # The held job was found again, and its clip was there.
            self.assertNotIn('nobody asks', log.getvalue())
            self.assertEqual(bad.with_suffix('.error').read_text(), 'ValueError: bad synthesis')
            self.assertIn('ValueError: bad synthesis', log.getvalue())
            self.assertEqual(len(list((root / 'clips').glob('*.pcm'))), 1)

    def test_last_words_of_a_worker_that_cannot_start(self):
        """As the game starts it. A missing package is named in the log beside the clips."""
        with TemporaryDirectory() as directory:
            root = Path(directory)
            queue = root / 'session'
            queue.mkdir()
            (queue / 'alive').touch()
            run = subprocess.run([worker.sys.executable, '-I', '-u', worker.__file__, str(root / 'nowhere'), str(queue), 'kokoro'],
                                 capture_output=True, timeout=60)
            self.assertEqual(run.returncode, 1)
            self.assertEqual(run.stderr, b'')
            said = (root / 'worker.log').read_text('utf-8').strip().splitlines()[-1]
            self.assertRegex(said, '^FileNotFoundError: kokoro.onnx is missing from .*nowhere')

    def test_navigation_and_ranks(self):
        self.assertEqual(normalize("Lt. Cmdr. Dahl, bearing 014. Shields 32%."),
                         "Lieutenant Commander Dahl, bearing zero one four. Shields 32 percent.")
        self.assertEqual(normalize("NCC-1701-A"), "N C C one seven zero one A")
        self.assertEqual(normalize("Deck 14, 3.2 seconds."), "Deck 14, 3.2 seconds.")

    def test_bridge_readings(self):
        self.assertEqual(normalize("NX-01. Bearing 014, mark 006."),
                         "N X zero one. Bearing zero one four, mark zero zero six.")
        self.assertEqual(normalize("Course 192 mark 07, warp factor 9.05."),
                         "Course one nine two mark zero seven, warp factor nine point zero five.")
        self.assertEqual(normalize("EPS, RCS. Warp 3.5."), "E P S, R C S. Warp three point five.")
        self.assertEqual(normalize("Mark 006. Deck 012. STEPS. Warp 10. Hold for my mark."),
                         "Mark 006. Deck 012. STEPS. Warp 10. Hold for my mark.")

    def test_contour(self):
        text = "kˈæptən, ʃˈiːldz."
        for tone in READINGS:
            speed, timing, pitch = controls(text, tone, 0, 'steady')
            self.assertEqual(timing.shape, (1, len(text) + 2))
            self.assertEqual(timing.shape, pitch.shape)
            self.assertTrue(np.all(timing > 0) and np.all(pitch < 1.45))
        self.assertGreater(controls(text, 'urgent', 0, 'brisk')[0],
                           controls(text, 'relieved', 0, 'warm')[0])

    def test_breath_only_in_a_real_gap(self):
        audio = np.full(72000, 9000, dtype='<i2')
        self.assertIs(breathe(audio, 13, 'Test', 'anxious', 0), audio)
        audio[32000:38500] = 0
        result = breathe(audio, 13, 'Test', 'anxious', 0)
        np.testing.assert_array_equal(result, breathe(audio, 13, 'Test', 'anxious', 0))
        self.assertGreater(np.std(result[32000:38500]), 30.)
        np.testing.assert_array_equal(result[audio != 0], audio[audio != 0])
        self.assertIs(breathe(audio, 13, 'Test', 'urgent', 0), audio)
        short = audio[:32000]
        self.assertIs(breathe(short, 13, 'Test', 'relieved', 0), short)

    def test_bank_uses_unreal_cache_identity(self):
        row = dict(seed=3856566712, bank='m', species='Vulcan', tone='urgent',
                   style='precise', text='Torpedoes! Port side!')
        self.assertEqual(key_for(row), 'D9EA3686953BFE0ADE37541F9683239C')
        for change in (dict(take=1), dict(seed=17), dict(style='brisk'), dict(text='Torpedoes!')):
            self.assertNotEqual(key_for(row), key_for({**row, **change}))

    def test_prune_oldest_first(self):
        with TemporaryDirectory() as directory, patch.object(worker, 'LIMIT', 10):
            folder = Path(directory)
            for i in range(4):
                clip = folder / f'{i}.pcm'
                clip.write_bytes(bytes(5))
                worker.os.utime(clip, (i, i))
            worker.prune(folder)
            self.assertEqual(sorted(p.name for p in folder.iterdir()), ['2.pcm', '3.pcm'])


if __name__ == '__main__':
    unittest.main()
