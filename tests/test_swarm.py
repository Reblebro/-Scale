import json
import sys
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "swarm"))
import swarm


def sample_plan():
    return {"assignments": [
        {"role": role, "task": f"Inspect the {role} system and improve isolated tests.",
         "write": role in {"world", "quality"},
         "paths": (["src/settlement.cpp"] if role == "world" else
                   ["tests/test_goblin_fortress_art.py"] if role == "quality" else [])}
        for role in swarm.ROLES]}


class SwarmTest(unittest.TestCase):
    def test_approved_free_models_only(self):
        self.assertEqual(swarm.model_checked("opencode/deepseek-v4.1-flash-free"),
                         "opencode/deepseek-v4.1-flash-free")
        with self.assertRaises(ValueError):
            swarm.model_checked("openai/gpt-6")

    def test_coded_response_and_scopes(self):
        p = sample_plan()
        self.assertEqual(swarm.validate_plan(swarm.decode_json("Here:\n```json\n" + json.dumps(p) + "\n```")), p)
        self.assertTrue(swarm.permitted("src/settlement.cpp", p["assignments"][0]["paths"]))
        self.assertFalse(swarm.permitted("src/game.hpp", p["assignments"][0]["paths"]))
        self.assertFalse(swarm.permitted(".github/workflows/hack.yml", [".github/**"]))
        self.assertFalse(swarm.permitted("tools/swarm/swarm.py", ["tools/**"]))

    def test_reject_unsafe_plans(self):
        for path in ("*", ".github/**", "../outside", "/tmp/owned"):
            p = sample_plan()
            p["assignments"][0]["paths"] = [path]
            with self.subTest(path=path), self.assertRaises(ValueError):
                swarm.validate_plan(p)
        p = sample_plan()
        p["assignments"][1]["role"] = "quality"
        with self.assertRaises(ValueError):
            swarm.validate_plan(p)

    def test_issue_owner_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            f = Path(tmp)/"event.json"
            f.write_text(json.dumps({"issue": {"number": 123, "title": "Fortress", "body": "Build towers", "user": {"login": "Reblebro"}}}))
            self.assertEqual(swarm.issue_details(str(f))["number"], 123)
            f.write_text(json.dumps({"issue": {"number": 124, "user": {"login": "attacker"}}}))
            with self.assertRaises(ValueError):
                swarm.issue_details(str(f))

    def test_read_only_worker_must_not_change_files(self):
        with patch.object(swarm, "run_opencode", return_value="Read-only analysis"), patch.object(swarm, "changed_files", return_value=["src/game.cpp"]):
            issue = {"number": 13, "title": "Fortress", "body": "Make improvements"}
            with self.assertRaisesRegex(ValueError, "outside its scope"):
                swarm.worker(issue, sample_plan(), "creatures", "opencode/beam-free")


if __name__ == "__main__":
    unittest.main()