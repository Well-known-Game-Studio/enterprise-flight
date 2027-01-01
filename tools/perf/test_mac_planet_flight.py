import argparse
from pathlib import Path
import tempfile
import unittest

from mac_planet_flight import HERE, flight_timeout, land_file


class FlightRunnerTest(unittest.TestCase):
    def test_checked_in_routes_allow_all_waits_and_startup(self):
        for name, minimum in (("planet_canyon_descent", 630), ("planet_rock_channels", 1140)):
            with self.subTest(route=name):
                route = (HERE / (name + ".txt")).read_text(encoding="utf-8")
                self.assertGreater(flight_timeout(route), minimum)

    def test_short_or_default_waits(self):
        self.assertEqual(flight_timeout("wait 2\nquit"), 600)
        route = "WaitTerrain 500\nwaitterrain\nwait 2.5\nterrain glide dir:1,0,0 200 along 16\nwaitglide"
        self.assertEqual(flight_timeout(route), 819)

    def test_return_visit_needs_unambiguous_land(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            (folder / "pending.land.tmp").touch()
            with self.assertRaises(argparse.ArgumentTypeError):
                land_file(folder)
            target = folder / "new-fingerprint.land"
            target.touch()
            self.assertEqual(land_file(folder), target)
            (folder / "old-fingerprint.land").touch()
            with self.assertRaises(argparse.ArgumentTypeError):
                land_file(folder)
            self.assertEqual(land_file(target), target)
