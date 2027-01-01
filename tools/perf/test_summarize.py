import json
import tempfile
import unittest
from pathlib import Path

from summarize import csv_figure, figure, load_csv, load_caps, load_runs, phase_names


class CsvCaptureTest(unittest.TestCase):
    def parse(self, tail):
        with tempfile.TemporaryDirectory() as folder:
            p = Path(folder) / "flight.csv"
            p.write_text("EVENTS,FrameTime\nRegion: Flight - Begin,1\n,12\n"
                         "Region: Flight - End,15,9\n" + tail, encoding="utf-8")
            return load_csv(p)["Flight"]

    def test_packaged_and_grouped_flights(self):
        with tempfile.TemporaryDirectory() as folder:
            run = Path(folder) / "run1"
            run.mkdir()
            names = ["Ice", "IceFull", "IceNoCloud"]
            (run / "report.json").write_text(json.dumps({"phases": [{"name": n} for n in names]}), encoding="utf-8")
            (run / "Profile1.csv").write_text("EVENTS,GPU/Basepass\nRegion: Ice - Begin,1\nRegion: Ice - End,32\n",
                                               encoding="utf-8")
            for source in (folder, run):
                self.assertEqual(phase_names(load_runs(source)), names)
                self.assertEqual(csv_figure(load_caps(source), "Ice", "GPU/Basepass", "median"), 32)

    def test_late_cloud_stat(self):
        result = self.parse("EVENTS,FrameTime,GPU/VolumetricCloud\n[HasHeaderRowAtEnd],1\n")
        self.assertEqual(result, {"FrameTime": [12, 15], "GPU/VolumetricCloud": [9]})

    def test_hitches_and_pipeline_misses(self):
        caps = [{"Flight": {"FrameTime": [33.1, 100, 250, 1000, 1200], "PSO/PSOMisses": [1, 2, 0]}}]
        for stat, expected in (("over33", 4), ("over100", 3), ("over250", 2), ("over1000", 1)):
            self.assertEqual(csv_figure(caps, "Flight", "FrameTime", stat), expected)
        self.assertEqual(csv_figure(caps, "Flight", "PSO/PSOMisses", "sum"), 3)
        self.assertIsNone(csv_figure(caps, "Flight", "PSO/PSOComputeMisses", "sum"))

    def test_trim_reporting_for_old_and_new_runs(self):
        runs = [{"Descent": {"keys": {}}}]
        self.assertIsNone(figure(runs, "Descent", "Terrain.Trimmed", "sum"))
        self.assertEqual(figure(runs, "Descent", "Terrain.Flips", "sum"), 0)
        runs.append({"Descent": {"keys": {"Terrain.Trimmed": {"sum": 5}}}})
        self.assertEqual(figure(runs, "Descent", "Terrain.Trimmed", "sum"), 5)

    def test_capture_without_final_header(self):
        self.assertEqual(self.parse(""), {"FrameTime": [12, 15]})


if __name__ == "__main__":
    unittest.main()
