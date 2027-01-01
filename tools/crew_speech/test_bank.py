"""Offline bank and rehearsal tests. No accelerator or model required."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from bank import bank_directory, build, requests
from speech import plan, registry, unpack


class TestRehearsal(unittest.TestCase):
    def setUp(self):
        work = TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.output = bank_directory(self.root, 'qwen', 'Watch_A-1')
        self.payload = '12\nf\nHuman\nworried\nsteady\n2\nI’m losing the signal.\nreport'
        self.line = plan(unpack(self.payload))
        self.file = self.root / (self.line.key + '.request')
        self.dest = self.output / (self.line.key + '.pcm')
        self.clip = b'\x02\x04' * 6000

    def test_named_layout(self):
        self.assertEqual(self.output, self.root / 'Banks' / 'Watch_A-1' / 'qwen' / registry()['qwen']['Revision'])
        self.assertEqual(bank_directory(self.root, 'kokoro', 'Local'), self.root / 'Banks' / 'Local')
        for name in ('', 'a'*49, '.', '../name', 'one/two', 'bad name'):
            with self.assertRaises(ValueError):
                bank_directory(self.root, 'qwen', name)

    def test_exact_payload_and_key(self):
        with self.assertRaises(ValueError):
            requests(self.root)
        self.file.write_text(self.payload, encoding='utf-8')
        self.assertEqual(requests(self.root), [self.line])
        self.file.write_text(self.payload.replace('worried', 'anxious'), encoding='utf-8')
        with self.assertRaises(ValueError):
            requests(self.root)

    @patch('bank.load_adapter')
    def test_incremental_build_and_partial_repair(self, loader):
        loader.return_value.return_value = [self.clip]
        other = plan(unpack(self.payload.replace('worried', 'tense')))
        lines = [self.line, other]
        def prepare():
            return build('qwen', self.root, lines, self.output, resume=True)
        self.assertEqual(prepare(), (2, 0))
        loader.reset_mock()
        self.assertEqual(prepare(), (0, 2))
        loader.assert_not_called()
        self.dest.write_bytes(b'\0' * 12000)
        self.assertEqual(prepare(), (1, 1))
        loader.return_value.assert_called_once_with(self.line)
        self.assertEqual(self.dest.read_bytes(), self.clip)

    @patch('bank.load_adapter')
    def test_legacy_manifest_and_failed_replacement(self, loader):
        lines = requests(Path(__file__).with_name('drill.json'))
        loader.return_value.return_value = [self.clip]
        build('qwen', self.root, lines, self.output, only=[2])
        loader.return_value.assert_called_once_with(lines[2])
        for bad in (b'', self.clip + b'x', b'\0'*12000):
            loader.return_value.return_value = [bad]
            with self.assertRaises(ValueError):
                build('qwen', self.root, lines, self.output, only=[2])
        self.assertEqual((self.output / (lines[2].key + '.pcm')).read_bytes(), self.clip)
        self.assertFalse(list(self.output.glob('*.part')))
