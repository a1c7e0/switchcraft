"""Content-addressed compile cache with file locking for Switchcraft C/C++ host test binaries."""
from __future__ import annotations

import fcntl
import hashlib
import os
import pathlib
import subprocess

ROOT = pathlib.Path(__file__).resolve().parents[1]
CACHE_DIR = ROOT / "build/host-test-cache"


def _header_files() -> list[pathlib.Path]:
    headers: list[pathlib.Path] = []
    for base in (ROOT / "include", ROOT / "src", ROOT / "vendor"):
        if not base.is_dir():
            continue
        for ext in ("*.h", "*.hpp", "*.inc"):
            headers.extend(sorted(base.rglob(ext)))
    return sorted(set(headers))


def compile_cached(
    cmd_prefix: list[str],
    sources: list[pathlib.Path | str],
    extra_watch: list[pathlib.Path | str] = (),
    link_args: list[str] = (),
    stem: str | None = None,
) -> pathlib.Path:
    CACHE_DIR.mkdir(parents=True, exist_ok=True)
    src_paths = [ROOT / p if not pathlib.Path(p).is_absolute() else pathlib.Path(p) for p in sources]
    watch_paths = [
        ROOT / p if not pathlib.Path(p).is_absolute() else pathlib.Path(p)
        for p in extra_watch
    ]

    h = hashlib.sha256()
    for part in [*cmd_prefix, "--", *link_args]:
        h.update(part.encode())
        h.update(b"\0")
    for path in [*src_paths, *watch_paths, *_header_files()]:
        if path.is_file():
            try:
                rel = path.resolve().relative_to(ROOT.resolve()).as_posix()
            except ValueError:
                rel = path.name
            h.update(rel.encode())
            h.update(b"\0")
            h.update(path.read_bytes())
            h.update(b"\0")

    key = h.hexdigest()[:16]
    name = stem or pathlib.Path(src_paths[0]).stem
    target = CACHE_DIR / f"{name}-{key}"
    if target.is_file():
        return target

    lock_path = CACHE_DIR / f"{name}-{key}.lock"
    with open(lock_path, "w") as lf:
        fcntl.flock(lf, fcntl.LOCK_EX)
        if not target.is_file():
            tmp = CACHE_DIR / f"{name}-{key}.tmp.{os.getpid()}"
            try:
                subprocess.run(
                    [*cmd_prefix, *(str(p) for p in src_paths), *link_args, "-o", str(tmp)],
                    cwd=ROOT,
                    check=True,
                )
                os.replace(tmp, target)
            finally:
                if tmp.exists():
                    tmp.unlink(missing_ok=True)
    return target
