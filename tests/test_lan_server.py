from __future__ import annotations

import hashlib
import io
import json
import pathlib
import subprocess
import tempfile
import unittest
import urllib.error
import urllib.request
import zipfile

from tests.host_compile_cache import compile_cached

ROOT = pathlib.Path(__file__).resolve().parents[1]


class LanServerTests(unittest.TestCase):
    def test_http_dashboard_api_allowlist_and_feedback_zip(self):
        binary = compile_cached(
            ["g++", "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-Iinclude", "-Ivendor", "-Isrc"],
            ["tests/lan_server_host.cpp", "src/lan_server.cpp", "src/autotest.cpp", "src/metadata.cpp"],
            link_args=["-lz", "-pthread"],
            stem="lan-server-host",
        )
        with tempfile.TemporaryDirectory(prefix="switchcraft-lan-") as tmp:
            root = pathlib.Path(tmp)
            sd = root / "sd"
            runtime = sd / "switch/mc-runtime"
            logs = runtime / "logs"
            java_dir = sd / "switch/switchcraft-java25"
            secret_dir = sd / "minecraft/saves"
            logs.mkdir(parents=True)
            java_dir.mkdir(parents=True)
            secret_dir.mkdir(parents=True)

            launcher_log = "SESSION start\nAutoTest initialized\n"
            crash_log = "# A fatal error has been detected\n"
            autotest_json = json.dumps({
                "run_id": "20261218-test",
                "steps": [
                    {"id": "native-platform", "target_nro": "switch-diagnostics",
                     "title_zh": "平台", "title_en": "Platform", "status": "pass", "elapsed_ms": 19}
                ],
            })
            (logs / "minecraft-launcher.log").write_text(launcher_log)
            (logs / "autotest-state.json").write_text(autotest_json)
            (java_dir / "hs_err_pid42.log").write_text(crash_log)
            (logs / "unlisted-secret.txt").write_text("DO_NOT_EXPORT")
            (secret_dir / "level.dat").write_bytes(b"SECRET_SAVE_BYTES")
            symlink_path = logs / "switch-diagnostics.log"
            symlink_path.symlink_to(secret_dir / "level.dat")

            proc = subprocess.Popen(
                [str(binary), str(sd), str(runtime)],
                cwd=ROOT,
                stdin=subprocess.PIPE,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
            )
            try:
                port_line = proc.stdout.readline().strip()
                self.assertTrue(port_line.startswith("PORT="), f"Unexpected startup line: {port_line!r}")
                port = int(port_line.split("=", 1)[1])
                base = f"http://127.0.0.1:{port}"

                # 0. Strict security: any planted symlink in allowlist refuses /feedback.zip and /logs/...
                for blocked_url in (
                    f"{base}/feedback.zip",
                    f"{base}/logs/switch-diagnostics.log",
                    f"{base}/logs/unlisted-secret.txt",
                    f"{base}/logs/../config/launcher.json",
                ):
                    with self.assertRaises(urllib.error.HTTPError) as ctx:
                        urllib.request.urlopen(blocked_url, timeout=5)
                    self.assertIn(ctx.exception.code, (403, 404))

                with urllib.request.urlopen(f"{base}/api/status", timeout=5) as resp:
                    self.assertEqual(resp.status, 200)
                    self.assertFalse(json.loads(resp.read().decode())["allowlist_ok"])

                # Remove planted symlink and verify clean dashboard, status, logs, and feedback ZIP.
                symlink_path.unlink()

                # 1. HTML dashboard
                with urllib.request.urlopen(f"{base}/", timeout=5) as resp:
                    self.assertEqual(resp.status, 200)
                    html = resp.read().decode()
                    self.assertIn("Switchcraft LAN Log Server", html)
                    self.assertIn("/feedback.zip", html)
                    self.assertNotIn("SECRET_SAVE_BYTES", html)

                # 2. JSON API status (only allowlisted regular files appear)
                with urllib.request.urlopen(f"{base}/api/status", timeout=5) as resp:
                    self.assertEqual(resp.status, 200)
                    status = json.loads(resp.read().decode())
                    self.assertTrue(status["running"])
                    self.assertTrue(status["allowlist_ok"])
                    paths = {item["path"] for item in status["files"]}
                    self.assertEqual(paths, {
                        "switch/mc-runtime/logs/minecraft-launcher.log",
                        "switch/mc-runtime/logs/autotest-state.json",
                        "switch/switchcraft-java25/hs_err_pid42.log",
                    })
                    self.assertEqual(status["autotest"]["passed"], 1)

                # 3. Direct log read + traversal/non-allowlist rejection
                with urllib.request.urlopen(f"{base}/logs/minecraft-launcher.log", timeout=5) as resp:
                    self.assertEqual(resp.status, 200)
                    self.assertEqual(resp.read().decode(), launcher_log)

                for bad_url in (
                    f"{base}/logs/unlisted-secret.txt",
                    f"{base}/logs/../config/launcher.json",
                ):
                    with self.assertRaises(urllib.error.HTTPError) as ctx:
                        urllib.request.urlopen(bad_url, timeout=5)
                    self.assertIn(ctx.exception.code, (403, 404))

                # 4. Streamed feedback.zip integrity + SHA-256 verification
                with urllib.request.urlopen(f"{base}/feedback.zip", timeout=5) as resp:
                    self.assertEqual(resp.status, 200)
                    zip_bytes = resp.read()
                with zipfile.ZipFile(io.BytesIO(zip_bytes)) as zf:
                    self.assertIsNone(zf.testzip())
                    names = set(zf.namelist())
                    self.assertEqual(names, {
                        "switch/mc-runtime/logs/minecraft-launcher.log",
                        "switch/mc-runtime/logs/autotest-state.json",
                        "switch/switchcraft-java25/hs_err_pid42.log",
                        "collection.json",
                    })
                    coll = json.loads(zf.read("collection.json").decode())
                    self.assertEqual(coll["hardware_status"], "NOT VERIFIED by collection")
                    by_path = {entry["path"]: entry for entry in coll["files"]}
                    for rel, rec in by_path.items():
                        raw = zf.read(rel)
                        self.assertEqual(len(raw), rec["bytes"])
                        self.assertEqual(hashlib.sha256(raw).hexdigest(), rec["sha256"])
            finally:
                if proc.stdin:
                    proc.stdin.write("quit\n")
                    proc.stdin.flush()
                    proc.stdin.close()
                rc = proc.wait(timeout=5)
                stderr_out = proc.stderr.read() if proc.stderr else ""
                self.assertEqual(rc, 0, stderr_out)


if __name__ == "__main__":
    unittest.main()
