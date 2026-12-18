import pathlib
import subprocess
import unittest

from tests.host_compile_cache import compile_cached

ROOT = pathlib.Path(__file__).resolve().parents[1]


class WorkflowTests(unittest.TestCase):
    def test_launcher_controller_sequences(self):
        binary = compile_cached(
            ["g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-Ivendor", "-Iinclude", "-Isrc"],
            [
                "tests/launcher_controller_host.cpp",
                "src/launcher_controller.cpp",
                "src/launcher_ui.cpp",
                "src/ui_canvas.cpp",
                "src/autotest.cpp",
                "src/metadata.cpp",
            ],
            stem="launcher-controller-host",
        )
        subprocess.run([str(binary)], cwd=ROOT, check=True)


if __name__ == "__main__":
    unittest.main()
