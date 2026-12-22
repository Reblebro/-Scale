from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent

class KeelSurveyTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which("c++"), "C++ compiler unavailable")
    def test_optional_receipt_and_swim_trim(self):
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "keel-survey"
            subprocess.run(["c++", "-std=c++20", "-Wall", "-Wextra", "-Werror",
                            str(ROOT / "keel-survey-test.cpp"), "-o", str(exe)],
                           check=True, timeout=60)
            subprocess.run([str(exe)], check=True, timeout=10)
