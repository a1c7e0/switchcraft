"""Check diagnostic choices and bounded menu formatting without libnx."""
from pathlib import Path
import subprocess
import unittest
from tests.host_compile_cache import compile_cached

ROOT=Path(__file__).resolve().parents[1]

class Java25MenuTests(unittest.TestCase):
    def test_menu_choices_revision_and_bounds(self):
        exe=compile_cached(["cc","-std=c11","-Wall","-Wextra","-Werror","-Iinclude"],
            ["tests/java25_menu_host.c"],stem="java25-menu-host")
        subprocess.run([str(exe)],cwd=ROOT,check=True)
