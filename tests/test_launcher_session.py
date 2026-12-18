import pathlib
import subprocess
import tempfile
import unittest

from tests.host_compile_cache import compile_cached

ROOT = pathlib.Path(__file__).resolve().parents[1]


class WorkflowTests(unittest.TestCase):
    def test_launcher_session_workflows(self):
        binary = compile_cached(
            ["g++", "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-Iinclude", "-Ivendor", "-Isrc"],
            [
                "tests/launcher_session_host.cpp",
                "src/launcher_session.cpp",
                "src/launcher_controller.cpp",
                "src/launcher_ui.cpp",
                "src/ui_canvas.cpp",
                "src/launcher_jobs.cpp",
                "src/instances.cpp",
                "src/install.cpp",
                "src/download.cpp",
                "src/prism_metadata.cpp",
                "src/metadata.cpp",
                "src/autotest.cpp",
                "src/lan_server.cpp",
            ],
            link_args=["-lcurl", "-lcrypto", "-lz", "-pthread"],
            stem="launcher-session-host",
        )
        with tempfile.TemporaryDirectory() as td:
            fixture = pathlib.Path(td) / "fixture"
            subprocess.run([str(binary), str(fixture)], cwd=ROOT, check=True, timeout=30)


if __name__ == "__main__":
    unittest.main()
