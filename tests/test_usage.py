from datetime import datetime, timedelta
import json
from pathlib import Path
import tempfile
import unittest

from scripts.usage import Day
from scripts.limits import claude_windows, Limits
import time


def codex(stamp, total, latest):
    return dict(type="event_msg", timestamp=stamp, payload=dict(type="token_count", info={
        "total_token_usage": {"total_tokens": total},
        "last_token_usage": {"total_tokens": latest, "cached_input_tokens": 75}}))


def claude(stamp, output):
    return dict(type="assistant", timestamp=stamp, requestId="r1", message={
        "id": "m1", "model": "claude-fable-5-2", "usage": {"input_tokens": 3, "cache_creation_input_tokens": 11,
                               "cache_read_input_tokens": 26, "output_tokens": output}})


class UsageTests(unittest.TestCase):
    def test_daily_incremental_totals(self):
        with tempfile.TemporaryDirectory() as tmp:
            now = datetime.now().astimezone()
            stamp = now.isoformat()
            yesterday = (now - timedelta(days=1)).isoformat()
            day = Day(now.date())
            roots = {key: [Path(tmp) / key] for key in ["claude", "codex"]}
            for paths in roots.values():
                paths[0].mkdir()
            c = roots["claude"][0] / "a.jsonl"
            x = roots["codex"][0] / "b.jsonl"
            c.write_text("bad json\n" + "".join(json.dumps(claude(stamp, n)) + "\n" for n in [2, 5, 5]))
            x.write_text("".join(json.dumps(row) + "\n" for row in [
                codex(yesterday, 4000, 4000), codex(stamp, 4200, 200), codex(stamp, 4200, 200)]))
            totals = day.totals(roots)
            self.assertEqual(totals["claude"], 45)
            self.assertEqual(totals["fable"], 45)
            self.assertEqual(totals["h5"], {"claude": 45, "fable": 45, "codex": 200})
            self.assertEqual(totals["d7"], {"claude": 45, "fable": 45, "codex": 4200})
            with x.open("a") as stream:
                stream.write(json.dumps(codex(stamp, 4300, 100)))
            self.assertEqual(day.totals(roots)["codex"], 200)
            with x.open("a") as stream:
                stream.write("\n")
            self.assertEqual(day.totals(roots)["codex"], 300)
            self.assertEqual(day.totals(roots)["codex"], 300)
            self.assertEqual(day.totals(roots, now.timestamp()+18001)["h5"]["codex"], 0)
            self.assertEqual(day.totals(roots, now.timestamp()+604801)["d7"]["claude"], 0)
            self.assertEqual(Day(now.date()+timedelta(days=1)).totals(roots)["codex"], 0)

    def test_missing_and_stale_limits(self):
        now = time.time()
        reset = datetime.fromtimestamp(now+400).astimezone().isoformat()
        cache = {"utilization": {"five_hour": None, "seven_day": {"utilization": 14, "resets_at": reset},
                 "limits": [{"group": "weekly", "percent": 45, "resets_at": reset,
                             "scope": {"model": {"display_name": "Fable"}}}]}}
        state = Limits()
        state.sources["claude"] = (now, claude_windows(cache))
        state.sources["codex"] = (now, {"codex": {"h5": (31, now+100), "week": (10, now-1)}})
        result = state.payload()
        self.assertEqual(result["claude"]["week"], 14)
        self.assertNotIn("h5", result["claude"])
        self.assertEqual(result["fable"]["week"], 45)
        self.assertEqual(result["codex"], {"h5": 31})
        state.sources["claude"] = (now-2000, claude_windows(cache))
        self.assertNotIn("claude", state.payload())


if __name__ == "__main__":
    unittest.main()
