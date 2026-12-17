#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
java_switch_source="${JAVA_SWITCH_SOURCE:-$PWD/.deps/java-switch}"
export DEVKITPRO="${DEVKITPRO:-$PWD/.toolchain/opt/devkitpro}"
runtime_profile=$(python3 -c 'import json; print(json.load(open("dependencies.lock.json"))["java_switch"].get("build_profile", "instrument"))')
if ! python3 - "$java_switch_source" "$runtime_profile" <<'PY'
import json
import pathlib
import subprocess
import sys

java_root = pathlib.Path(sys.argv[1])
profile = sys.argv[2]
dist = java_root / "dist"
manifest_path = dist / "manifest.json"
if not manifest_path.is_file():
    sys.exit(1)
try:
    manifest = json.loads(manifest_path.read_text())
    lock = json.loads(pathlib.Path("dependencies.lock.json").read_text())
except Exception:
    sys.exit(1)

expected_rev = lock["java_switch"]["revision"]
head_rev = subprocess.check_output(["git", "-C", str(java_root), "rev-parse", "HEAD"], text=True).strip()
if manifest.get("source_revision") != head_rev or head_rev != expected_rev:
    sys.exit(1)
if manifest.get("source_tree_dirty") is not False:
    sys.exit(1)
if manifest.get("java25_instrumentation_available") is not True:
    sys.exit(1)
if profile == "minecraft" and manifest.get("java25_minecraft_profile") is not True:
    sys.exit(1)

required_dist = (
    "openjdk25-horizon-runtime.tar.gz",
    "javaswitch-sdk.tar.gz",
    "java-switch-test-package.zip",
    "java-test.nro",
    "ffi-test.nro",
    "zero-services-test.nro",
    "java25-test.nro",
)
if any(not (dist / name).is_file() for name in required_dist):
    sys.exit(1)

runtime_link_dir = "runtime-link-minecraft" if profile == "minecraft" else "runtime-link"
required_elfs = (
    java_root / "build/java-test.elf",
    java_root / "build/ffi-test.elf",
    java_root / "build/openjdk25-horizon/components/zero-services-test.elf",
    java_root / "build/openjdk25-horizon" / runtime_link_dir / "java25-test.elf",
)
if any(not elf.is_file() for elf in required_elfs):
    sys.exit(1)
PY
then
    python3 "$java_switch_source/scripts/bootstrap-deps.py"
    case "$runtime_profile" in
      instrument) runtime_build_options=(--with-instrument) ;;
      minecraft) runtime_build_options=(--with-instrument --with-minecraft) ;;
      *) printf 'Unknown Java runtime build profile: %s\n' "$runtime_profile" >&2; exit 1 ;;
    esac
    (cd "$java_switch_source" && bash scripts/build-openjdk25-runtime.sh "${runtime_build_options[@]}")
fi
python3 scripts/prepare-java25-runtime.py
runtime_link_directory=$(python3 -c 'import json; print("runtime-link-minecraft" if json.load(open("build/java25-integrated/runtime/openjdk25-horizon-runtime/runtime-package.json")).get("minecraft_profile") else "runtime-link")')
for app in java-test ffi-test zero-services-test java25-test; do
    case "$app" in
      zero-services-test) elf="$java_switch_source/build/openjdk25-horizon/components/$app.elf" ;;
      java25-test) elf="$java_switch_source/build/openjdk25-horizon/$runtime_link_directory/$app.elf" ;;
      *) elf="$java_switch_source/build/$app.elf" ;;
    esac
    cp "$elf" "build/$app.elf"
    if [[ -f "$elf.map" ]]; then
        cp "$elf.map" "build/$app.elf.map"
    else
        rm -f "build/$app.elf.map"
    fi
    cp "$java_switch_source/dist/$app.nro" "dist/$app.nro"
done
git -C "$java_switch_source" rev-parse HEAD > build/java-runtime.stamp
