import pathlib
import subprocess
import unittest

from tests.host_compile_cache import compile_cached

ROOT = pathlib.Path(__file__).resolve().parents[1]


class CanvasTests(unittest.TestCase):
    def test_clipping_cjk_fonts_and_unified_hitboxes(self):
        binary = compile_cached(
            ["g++", "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-Ivendor", "-Iinclude", "-Isrc"],
            ["tests/ui_canvas_host.cpp", "src/ui_canvas.cpp", "src/launcher_ui.cpp", "src/autotest.cpp", "src/metadata.cpp"],
            stem="ui-canvas-host",
        )
        subprocess.run([str(binary)], cwd=ROOT, check=True, timeout=15)


if __name__ == "__main__":
    unittest.main()
