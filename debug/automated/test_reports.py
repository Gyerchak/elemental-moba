"""Offline regression tests for the debug clients. No game, model or browser needed."""
from pathlib import Path
import json
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.dont_write_bytecode = True
DEBUG = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(DEBUG / "manual"), str(DEBUG / "ai")]
import frames
import case
import review


class Reports(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.csv = Path(temp.name) / "sample.csv"
        self.report = self.csv.with_suffix(".json")
        self.header = ",".join(frames.COLUMNS) + "\n"
        self.csv.write_text(self.header + "0,8,90,1,1,85,3,1\n" +
                            "".join(f"{n / 100},9,10,1,1,{5 if n % 10 == 0 else 1},3,2\n" for n in range(120)))
        self.report.write_text(json.dumps(dict(schema=1, seed=3, checks=[
            dict(status="pass", name="check_runtime", seconds=0.1, reason="PRIVATE", logs=["/PRIVATE"])])))

    def test_times_and_recurrence(self):
        data, rows = frames.analyze(self.csv, 9, 0, 100)
        self.assertEqual(len(rows), 120)
        self.assertEqual(data["fps"], 100)
        self.assertEqual(data["p99_ms"], 10)
        self.assertEqual(data["recurring_draw_ms"], 100)
        self.assertEqual(data["draw_spikes"], 12)
        self.assertEqual(frames.analyze(self.csv, 9, 1, 100)[0]["excluded"], 100)
        self.assertEqual(frames.percentile([1, 3], 50), 2)
        with self.assertRaises(ValueError):
            frames.analyze(self.csv, 8, 0)
        with self.assertRaises(ValueError):
            frames.analyze(self.csv, 7, 0)

    def test_reject_bad_frames(self):
        for bad in ["nan", "0", "inf", "-1", "unknown"]:
            self.csv.write_text(self.header + f"1,9,{bad},1,1,1,1,0\n")
            with self.assertRaises(ValueError):
                frames.read_frames(self.csv)
        self.csv.write_text(self.header + "2,9,10,1,1,1,1,0\n1,9,10,1,1,1,1,0\n")
        with self.assertRaises(ValueError):
            frames.read_frames(self.csv)

    def test_case_fields(self):
        packet = case.make_case(self.report, self.csv, self.csv, 9, 0, 100)
        self.assertNotIn("PRIVATE", json.dumps(packet))
        self.assertEqual(packet["evidence"][0]["changes"]["p99_ms"], 0)
        bad = json.loads(self.report.read_text())
        bad["checks"][0]["name"] = "unlisted"
        self.report.write_text(json.dumps(bad))
        with self.assertRaises(ValueError):
            case.checks(self.report)

    def test_model_boundaries(self):
        packet = case.make_case(self.report, None, None, 9, 0, 60)
        reply = dict(observation="ok", hypothesis="ok", next_check="check_runtime",
                     falsifier="repeat the check", evidence=["check_runtime"])
        def call(route, payload=None):
            if route == "tags":
                return {"models": [{"name": "local:1"}, {"name": "remote:1", "remote_host": "remote"}]}
            if route == "show":
                return {"model_info": {"architecture": "example"}}
            self.assertEqual(route, "generate")
            self.assertNotIn("PRIVATE", json.dumps(payload))
            return {"done": True, "response": json.dumps(reply)}
        with patch.object(review, "api", side_effect=call):
            self.assertFalse(review.review(packet, "local:1")["verified"])
            for name in ("missing", "remote:1"):
                with self.assertRaises(ValueError):
                    review.review(packet, name)
            with self.assertRaises(ValueError):
                review.local_model("local:1", True)
            reply["evidence"] = ["unknown"]
            with self.assertRaises(ValueError):
                review.review(packet, "local:1")
            reply["evidence"] = ["check_runtime"]
            reply["next_check"] = "invented"
            with self.assertRaises(ValueError):
                review.review(packet, "local:1")


if __name__ == "__main__":
    unittest.main()
