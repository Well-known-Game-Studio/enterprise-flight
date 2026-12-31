"""The contract is shared by the bank builder, live worker and future adapters."""
from configparser import ConfigParser
from pathlib import Path
from types import SimpleNamespace
import unittest
from unittest.mock import patch

from live_qwen import direction, linked_reply
from prosody import controls
from speech import Performance, load_adapter, plan, unpack


class TestDelivery(unittest.TestCase):
    def line(self, text='The shields are holding', **overrides):
        row = dict(seed=1001, bank='m', species='Human', tone='calm',
                   style='steady', take=0, text=text)
        return plan({**row, **overrides})

    def test_act_changes_delivery_without_changing_voice_or_caption(self):
        report = self.line(act='report')
        question = self.line(act='question')
        self.assertEqual(report.voice, question.voice)
        self.assertEqual(report.text, question.text)
        self.assertNotEqual(report.key, question.key)
        self.assertEqual(report.spoken, 'The shields are holding.')
        self.assertEqual(question.spoken, 'The shields are holding?')
        self.assertNotEqual(direction(report), direction(question))
        self.assertEqual(self.line('Holding?', act='report').spoken, 'Holding.')
        self.assertEqual(self.line('Course 010.').spoken, 'Course zero one zero.')
        def tail(line):
            return controls('ʃˈiːldz hˈoʊldɪŋ', 'calm', 0, 'steady', line.delivery)[2][0,-2]
        self.assertGreater(tail(question), tail(report))
        self.assertEqual(self.line('Where are they?').delivery.ending, 'fall')

    def test_warning_is_distinct_from_an_urgent_report(self):
        warning = self.line('Port shields down! Brace for impact!', tone='urgent')
        update = self.line('Reserve feed connected! Try it now!', tone='urgent')
        self.assertEqual(warning.delivery.act, 'warning')
        self.assertEqual(update.delivery.act, 'report')
        self.assertGreater(warning.delivery.intensity, update.delivery.intensity)
        self.assertIn('Shout', direction(warning))
        self.assertNotIn('Shout', direction(update))

    def test_acknowledgement_has_its_own_timing_and_identity(self):
        words = 'Shield power confirmed.'
        reply = self.line(words, act='acknowledgement')
        report = self.line(words)
        self.assertEqual(reply.spoken, report.spoken)
        self.assertEqual(reply.voice, report.voice)
        self.assertEqual(reply.delivery.ending, 'fall')
        self.assertLess(reply.delivery.pause, report.delivery.pause)
        self.assertNotEqual(reply.key, report.key)
        self.assertNotEqual(direction(reply), direction(report))
        self.assertEqual(reply, plan(unpack('1001\nm\nHuman\ncalm\nsteady\n0\n' + words + '\nacknowledgement')))
        stressed = self.line(words, act='acknowledgement', tone='anxious')
        self.assertNotEqual(direction(reply), direction(stressed))
        self.assertLess(stressed.delivery.intensity, self.line(tone='urgent', act='warning').delivery.intensity)

    def test_calm_reply_groups_only_the_spoken_pickup(self):
        def reply(words, **kw):
            return self.line(words, seed=0, bank='f', act='acknowledgement', **kw)
        cue = reply("Yes. It's coming from the freighter.")
        self.assertEqual(linked_reply(cue), "Yes, it's coming from the freighter.")
        self.assertEqual(cue.spoken, cue.text)
        self.assertIn('falling finish', direction(cue))
        status = reply("Confirmed. Sensor power is up.")
        self.assertEqual(linked_reply(status), "Confirmed, sensor power is up.")
        self.assertIn('new information', direction(status))
        self.assertEqual(linked_reply(reply("Aye. I have control.")), "Aye, I have control.")
        self.assertEqual(linked_reply(reply("Confirmed. Vulcan is hailing.")), "Confirmed, Vulcan is hailing.")

    def test_keep_urgent_and_multi_clause_boundaries(self):
        words = "Yes. It's coming from the freighter."
        for act in ('warning', 'order', 'readout', 'question', 'report', 'recovery'):
            self.assertIsNone(linked_reply(self.line(words, act=act)))
        for tone in ('anxious', 'urgent', 'tense', 'frustrated', 'relieved'):
            self.assertIsNone(linked_reply(self.line(words, act='acknowledgement', tone=tone)))
        for text in ('Yes. Hold on!', 'Yes. One. Two.', 'Negative. Still no contact.',
                     'Confirmed. We have an object on our port side just beyond the inner marker.'):
            self.assertIsNone(linked_reply(self.line(text, act='acknowledgement')))

    def test_orders_and_alerts_with_similar_words(self):
        for words, act in (
            ('Helm, reverse engines!', 'order'), ('Cut the power!', 'order'),
            ('Fire torpedoes!', 'order'), ('Tactical, fire phasers.', 'order'),
            ('Fire on deck four.', 'report'), ('Torpedo! Starboard!', 'warning'),
            ('Incoming, bearing 123!', 'warning'), ('Helm, course 092.', 'readout'),
            ('Holding course.', 'report'), ('Switch to manual?', 'question')):
            with self.subTest(words=words):
                cue = self.line(words, tone='urgent')
                self.assertEqual(cue.delivery.act, act)
                self.assertEqual(cue.text, words)

    def test_hazard_location_and_impact_have_different_accents(self):
        alert = self.line('Incoming torpedoes! Starboard quarter!', tone='urgent')
        impact = self.line('Port shields down! Brace for impact!', tone='urgent')
        self.assertIn('direction', direction(alert))
        self.assertIn('Shout', direction(impact))
        self.assertEqual(alert.voice, impact.voice)
        self.assertEqual(self.line('Incoming!', tone='urgent', act='report').delivery.act, 'report')

    def test_direction_distinguishes_assignment_and_stress(self):
        def direct(words, tone):
            return direction(self.line(words, tone=tone))
        self.assertNotEqual(direct('Helm, hold your course.', 'tense'), direct('Hold your course.', 'tense'))
        self.assertNotEqual(direct('Cut the power!', 'frustrated'), direct('Cut the power!', 'tense'))
        def reply(words):
            return direction(self.line(words, act='acknowledgement', tone='anxious'))
        self.assertNotEqual(reply("I've lost the controls!"), reply('Give me a second!'))

    def test_readout_is_precise_even_under_pressure(self):
        line = self.line('Bearing 014. Shields 53%.', tone='anxious')
        self.assertEqual(line.spoken, 'Bearing zero one four. Shields 53 percent.')
        self.assertEqual(line.delivery.ending, 'level')
        self.assertLess(line.delivery.tempo, self.line(tone='anxious').delivery.tempo)
        self.assertEqual(self.line('Deck 014.').spoken, 'Deck 014.')

    def test_untrusted_input_cannot_choose_executable_code(self):
        with self.assertRaises(ValueError):
            load_adapter('../os', Path('.'))
        for invalid in [dict(act='shout'), dict(take=4), dict(seed=-1), dict(text='a\nb')]:
            with self.assertRaises(ValueError):
                self.line(**invalid)

    def test_wire_format_and_third_adapter(self):
        config = ConfigParser()
        config.read_dict({'example': {'Adapter': 'fake_adapter'}})
        seen = []
        def load(root):
            def speak(line):
                seen.append(line)
                yield b'\x10\x01' * 5000
            return speak
        with patch('speech.registry', return_value=config), patch('speech.import_module',
                return_value=SimpleNamespace(load=load)) as importer:
            synth = load_adapter('example', Path('.'))
            line = plan(unpack('1001\nm\nHuman\ncalm\nsteady\n0\nThe shields are holding\nquestion'))
            self.assertIsInstance(line, Performance)
            self.assertEqual(line, self.line(act='question'))
            self.assertEqual(len(b''.join(synth(line))), 10000)
            self.assertEqual(seen, [line])
            importer.assert_called_once_with('fake_adapter')
