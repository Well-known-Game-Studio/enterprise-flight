"""Run with the local voice environment. No model weights or sound device required."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

import numpy as np

import worker
from audition import officer


class TestBridgeRenderer(unittest.TestCase):
    def test_blend_is_stable(self):
        class TestModel:
            def get_voice_style(self, name):
                return np.array([float(sum(map(ord, name)))])

            def create(self, text, voice, speed, lang):
                blends.append((voice.item(), lang))
                return .15 * np.sin(np.arange(int(worker.RATE / speed)) * .052), worker.RATE

        blends = []
        voice = officer('Rhys Dahl|Human|Kyoto, Earth', 'm')
        self.assertEqual(voice[0], 4183764033)
        model = TestModel()

        def synth(tone='calm', take=0, species='Human'):
            x = worker.render(model, *voice, species, tone, take, 'Captain, the shields are back online.')
            self.assertTrue(0 < np.max(np.abs(x)) < 32767)
            return x.tobytes()

        self.assertEqual(synth(), synth())
        self.assertEqual(len({synth(take=i) for i in range(3)}), 3)
        self.assertEqual(len({synth(tone=t) for t in worker.READINGS}), 5)
        self.assertEqual(len({synth(species=s) for s in worker.SPECIES}), 8)
        self.assertEqual(synth(), synth(species='Unlisted'))
        self.assertEqual(len(set(blends)), 1)

    def test_emergency_first_and_no_duplicate_inference(self):
        with TemporaryDirectory() as directory:
            root = Path(directory)
            queue = root / 'session'
            queue.mkdir()
            alive = queue / 'alive'
            alive.touch()
            jobs = [('1', 'a', 'Routine'), ('2', 'b', 'Warm'), ('0', 'b', 'Alert')]
            for priority, key, line in jobs:
                path = queue / (priority + '-' + key * 32 + '.job')
                path.write_text('12\nm\nVulcan\nurgent\n0\n' + line, encoding='utf-8')
            with patch.object(worker, 'Kokoro'), patch.object(worker, 'render', return_value=np.ones(100, '<i2')) as play, \
                    patch.object(worker.time, 'sleep', side_effect=lambda _: worker.os.utime(alive, (1, 1))):
                worker.serve(root, queue)
            self.assertEqual([call.args[-1] for call in play.call_args_list], ['Alert', 'Routine'])
            self.assertEqual(list(queue.glob('*.job')), [])
            self.assertEqual(len(list((root / 'clips').glob('*.pcm'))), 2)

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
