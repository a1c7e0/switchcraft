#!/usr/bin/env python3
"""Parallel Switchcraft host test runner supporting --fast and --full modes."""
from __future__ import annotations

import argparse
import concurrent.futures
import os
import pathlib
import subprocess
import sys
import time

ROOT = pathlib.Path(__file__).resolve().parents[1]

# Tests that invoke heavy upstream C/CMake/JDK builds or full Java VMs.
SLOW_HOST_MODULES = {
    "test_font_audio",
    "test_java_font_audio",
    "test_java_graphics_smoke",
    "test_java_utilities",
    "test_lwjgl_core",
    "test_lwjgl_core_callbacks",
    "test_lwjgl_native_smoke",
    "test_lwjgl_utilities",
    "test_shader_libraries",
}

# Tests that inspect cross-compiled ELF/NRO/SDK/JAR outputs or .deps rather than pure host C++/Python.
CROSS_DEPENDENT_MODULES = {
    "test_artifacts",
    "test_composite_resolver",
    "test_gl_deferred",
    "test_java25_package",
    "test_lwjgl_horizon",
    "test_native_symbols_jni",
    "test_sdl_exports",
    "test_vulkan_transform",
}


def discover_modules(pattern: str) -> list[str]:
    paths = sorted((ROOT / "tests").glob(pattern))
    return [p.stem for p in paths if p.is_file() and p.name.endswith(".py") and p.stem != "__init__"]


def run_module(module: str) -> tuple[str, int, float, str, str]:
    start = time.monotonic()
    proc = subprocess.run(
        [sys.executable, "-m", "unittest", f"tests.{module}"],
        cwd=ROOT,
        capture_output=True,
        text=True,
    )
    elapsed = time.monotonic() - start
    return module, proc.returncode, elapsed, proc.stdout, proc.stderr


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--fast", action="store_true", help="skip heavy CMake/JDK upstream integration tests")
    mode.add_argument("--full", action="store_true", help="run the complete host test suite (default)")
    parser.add_argument("--ci-host-only", action="store_true",
                        help="skip modules requiring cross-built NRO/SDK outputs")
    parser.add_argument("-j", "--jobs", type=int, default=min(os.cpu_count() or 4, 8),
                        help="number of parallel unittest workers")
    parser.add_argument("--pattern", default="test_*.py", help="glob pattern under tests/")
    args = parser.parse_args()

    modules = discover_modules(args.pattern)
    skipped: list[str] = []
    if args.fast:
        kept = []
        for m in modules:
            if m in SLOW_HOST_MODULES:
                skipped.append(m)
            else:
                kept.append(m)
        modules = kept
    if args.ci_host_only:
        kept = []
        for m in modules:
            if m in CROSS_DEPENDENT_MODULES:
                skipped.append(m)
            else:
                kept.append(m)
        modules = kept

    if not modules:
        print("No test modules matched.", file=sys.stderr)
        return 2

    t0 = time.monotonic()
    failures: list[tuple[str, int, float, str, str]] = []
    results: dict[str, tuple[int, float, str, str]] = {}

    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, args.jobs)) as pool:
        future_map = {pool.submit(run_module, mod): mod for mod in modules}
        for future in concurrent.futures.as_completed(future_map):
            mod, rc, dt, out, err = future.result()
            results[mod] = (rc, dt, out, err)
            tag = "PASS" if rc == 0 else "FAIL"
            print(f"[{tag}] {mod} ({dt:.2f}s)", flush=True)
            if rc != 0:
                failures.append((mod, rc, dt, out, err))

    total = time.monotonic() - t0
    passed = len(modules) - len(failures)
    mode_name = "fast" if args.fast else "full"
    print(f"\nSwitchcraft host-test ({mode_name}): {passed}/{len(modules)} modules passed in {total:.2f}s"
          + (f" ({len(skipped)} heavy/cross skipped)" if skipped else ""))

    if failures:
        print("\n=== FAILURES ===", file=sys.stderr)
        for mod, rc, dt, out, err in sorted(failures):
            print(f"\n--- tests.{mod} (exit {rc}, {dt:.2f}s) ---", file=sys.stderr)
            if out.strip():
                print(out.strip(), file=sys.stderr)
            if err.strip():
                print(err.strip(), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
