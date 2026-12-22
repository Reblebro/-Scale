"""The MSVC compiler rejects an individual oversized C++ shader literal.

The shader is assembled by std::string concatenation at runtime; keeping
each literal comfortably below the compiler's C2026 threshold protects
the Windows build without changing GLSL source bytes.
"""
from pathlib import Path
import re
import unittest

class ShaderLiteralBudget(unittest.TestCase):
    def test_raw_glsl_literal_budget(self):
        source=(Path(__file__).resolve().parents[1]/"src"/"render.cpp").read_text()
        chunks=re.findall(r'R"GLSL\((.*?)\)GLSL"',source,re.S)
        self.assertGreaterEqual(len(chunks),8)
        for index,chunk in enumerate(chunks):
            self.assertLessEqual(len(chunk.encode("utf-8")),15_000,f"Raw GLSL chunk {index} exceeds MSVC-safe budget")

if __name__=="__main__":
    unittest.main()
