from __future__ import annotations

import pathlib
import subprocess
import tempfile
import unittest

from tests.host_compile_cache import compile_cached

ROOT = pathlib.Path(__file__).resolve().parents[1]


class AutoTestQueueTests(unittest.TestCase):
    def test_13_step_catalog_markers_advance_and_crash_resume(self):
        binary = compile_cached(
            ["g++", "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-Iinclude", "-Ivendor", "-Isrc"],
            ["tests/autotest_host.cpp", "src/autotest.cpp", "src/metadata.cpp"],
            stem="autotest-host",
        )
        with tempfile.TemporaryDirectory(prefix="switchcraft-autotest-") as tmp:
            proc = subprocess.run([str(binary), tmp], cwd=ROOT, capture_output=True, text=True, check=True)
            self.assertIn("AUTOTEST_HOST_PASS", proc.stdout)


if __name__ == "__main__":
    unittest.main()
