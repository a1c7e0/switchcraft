#!/usr/bin/env python3
"""Package the verified SD runtime and diagnostic applications for R5."""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path, PurePosixPath
import stat
import subprocess
import time
import zipfile

ROOT = Path(__file__).resolve().parents[1]
APPS = ("switch-diagnostics", "minecraft-launcher", "switchcraft-java25")
RELEASE = json.loads((ROOT / "config/release.json").read_text())
TAG = os.environ.get("SWITCHCRAFT_RELEASE_TAG", RELEASE["release_tag"])
ARCHIVE_NAME = os.environ.get("SWITCHCRAFT_ARCHIVE_NAME", RELEASE["archive_name"])
SOURCE_NAME = os.environ.get("SWITCHCRAFT_SOURCE_ARCHIVE_NAME", RELEASE["source_archive_name"])


def digest(data):
    return hashlib.sha256(data).hexdigest()


def sha_file(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def safe_relative(name):
    path = PurePosixPath(name)
    if path.is_absolute() or ".." in path.parts or "\\" in name or str(path) != name:
        raise RuntimeError("Unsafe SD path in manifest: " + name)
    return path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sd-root", type=Path, default=ROOT / "dist/COPY_TO_SD",
                        help="fresh verified SD-root tree from scripts/package.py")
    parser.add_argument("--manifest", type=Path, default=ROOT / "dist/manifest.json")
    parser.add_argument("--output-dir", type=Path, default=ROOT / "dist/device-test-slim")
    args = parser.parse_args()

    manifest = json.loads(args.manifest.read_text())
    if manifest.get("release_tag") != TAG:
        raise RuntimeError(f"Fresh SD manifest release_tag does not match expected {TAG}")
    if subprocess.check_output(["git", "status", "--porcelain"], cwd=ROOT).strip():
        raise RuntimeError("Commit the package recipe and source before producing a release ZIP")
    source_revision = subprocess.check_output(
        ["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    if manifest.get("source_revision") != source_revision:
        raise RuntimeError("Fresh SD build manifest does not match the clean source commit")
    if manifest.get("source_dirty") is not False:
        raise RuntimeError("Refusing a dirty or unverified source build")
    runtime_revision = manifest.get("java_switch_revision", "")
    if len(runtime_revision) != 40 or any(ch not in "0123456789abcdef" for ch in runtime_revision):
        raise RuntimeError("Runtime manifest must identify an immutable full commit pin")
    source_lock = json.loads((ROOT / "dependencies.lock.json").read_text())
    if runtime_revision != source_lock["java_switch"]["revision"]:
        raise RuntimeError("Built Java Switch runtime differs from dependencies.lock.json")
    if manifest.get("dependency_lock", {}).get("java_switch", {}).get("revision") != runtime_revision:
        raise RuntimeError("Built manifest's Java Switch lock differs from its runtime image")
    runtime_image = manifest.get("runtime_image_files", [])
    expected_profile_modules = set(source_lock["java_switch"].get("runtime_image_modules", []))
    if (len(expected_profile_modules) != 10 or
            not {"java.base", "java.instrument"} <= expected_profile_modules):
        raise RuntimeError("dependencies.lock.json must pin the ten-module Java 25 Minecraft profile")
    if (not isinstance(runtime_image, list) or not runtime_image or
            manifest.get("runtime_minecraft_profile") is not True or
            not isinstance(manifest.get("runtime_image_modules"), list) or
            set(manifest["runtime_image_modules"]) != expected_profile_modules):
        raise RuntimeError("Fresh manifest has no verified full Minecraft Java module profile")
    runtime_paths = [item.get("path") for item in runtime_image]
    if (len(runtime_paths) != len(set(runtime_paths)) or
            "switch/mc-runtime/runtimes/openjdk25/lib/modules" not in runtime_paths or
            "switch/mc-runtime/runtimes/openjdk25/lib/security/cacerts" not in runtime_paths):
        raise RuntimeError("Fresh manifest has no Java module image inventory")
    jar_inventory = manifest.get("runtime_and_test_jars", [])
    if (not isinstance(jar_inventory, list) or len(jar_inventory) != 17 or
            len({entry.get("path") for entry in jar_inventory}) != len(jar_inventory)):
        raise RuntimeError("Fresh manifest must inventory exactly seventeen runtime/test JARs")
    source_path = ROOT / "dist" / SOURCE_NAME
    source_record = next((entry for entry in manifest.get("artifacts", [])
                          if entry["name"] == SOURCE_NAME), None)
    if (source_record is None or not source_path.is_file() or
            sha_file(source_path) != source_record["sha256"]):
        raise RuntimeError("Matching R5 source companion is missing or differs from the fresh build manifest")

    selected = {}
    expected_nros = {f"switch/{app}/{app}.nro" for app in APPS}
    artifact_records = {record["name"]: record for record in manifest["artifacts"]
                        if record["name"].endswith(".nro")}
    if {f"{app}.nro" for app in APPS} != set(artifact_records):
        raise RuntimeError("Manifest NRO inventory does not match the three required applications")
    records_by_path = {entry["path"]: entry for entry in manifest["sd_resources"]}
    records_by_path.update({entry["path"]: entry for entry in runtime_image})
    if len(records_by_path) != len(manifest["sd_resources"]) + len(runtime_image):
        raise RuntimeError("Duplicate runtime resource paths in manifest")
    for record in runtime_image:
        safe_relative(record["path"])
        if not isinstance(record.get("sha256"), str) or len(record["sha256"]) != 64:
            raise RuntimeError("Invalid runtime image hash record: " + str(record.get("path")))
    for record in manifest["sd_resources"]:
        safe_relative(record["path"])

    for relative in sorted(expected_nros):
        source = args.sd_root / relative
        app = PurePosixPath(relative).parent.name
        record = artifact_records[app + ".nro"]
        data = source.read_bytes()
        if digest(data) != record["sha256"] or len(data) != record["bytes"] or data[16:20] != b"NRO0":
            raise RuntimeError("NRO does not match verified manifest: " + relative)
        selected[relative] = data

    for relative, record in records_by_path.items():
        data = (args.sd_root / relative).read_bytes()
        if digest(data) != record["sha256"] or ("bytes" in record and len(data) != record["bytes"]):
            raise RuntimeError("Runtime file does not match verified manifest: " + relative)
        selected[relative] = data

    licenses = args.sd_root / "switch/mc-runtime/licenses"
    for path in sorted(licenses.rglob("*")):
        if path.is_symlink():
            raise RuntimeError("Refusing symlink in license directory: " + str(path))
        if path.is_file():
            relative = path.relative_to(args.sd_root).as_posix()
            selected[relative] = path.read_bytes()
    if not any(name.startswith("switch/mc-runtime/licenses/") for name in selected):
        raise RuntimeError("No embedded license texts found")

    jars = {name for name in selected if name.startswith("switch/mc-runtime/") and name.endswith(".jar")}
    expected_jars = {entry["path"] for entry in jar_inventory}
    if jars != expected_jars:
        raise RuntimeError("Runtime/test JAR files differ from the manifest inventory")
    for entry in jar_inventory:
        safe_relative(entry["path"])
        if not entry["path"].startswith("switch/mc-runtime/") or not entry["path"].endswith(".jar"):
            raise RuntimeError("Invalid runtime/test JAR path: " + entry["path"])
        if entry.get("sha256") != digest(selected[entry["path"]]):
            raise RuntimeError("Runtime/test JAR hash differs from inventory: " + entry["path"])
    core_jar = "switch/mc-runtime/libraries/lwjgl-3.4.3.jar"
    core_record = next((entry for entry in manifest["sd_resources"] if entry["path"] == core_jar), None)
    core_lock = json.loads((ROOT / "dependencies.lock.json").read_text())["lwjgl_core"]
    if core_record is None or core_record["sha256"] != core_lock["sha256"]:
        raise RuntimeError("The installed LWJGL 3.4.3 core JAR is missing or differs from the pinned artifact")
    if set(name for name in selected if name.endswith(".nro")) != expected_nros:
        raise RuntimeError("Final payload does not contain exactly the three required NROs")
    if any(not (name.startswith("switch/") or name in {"README.md", "START_HERE.md"})
           for name in selected):
        raise RuntimeError("SD package contains content outside switch/ and its short instructions")
    for name in jars:
        with zipfile.ZipFile(io.BytesIO(selected[name])) as archive:
            members = archive.namelist()
            if any(member.lower().endswith((".so", ".dll", ".dylib")) for member in members):
                raise RuntimeError("Host-native library is forbidden in the SD package: " + name)
            if any("natives-linux" in member.lower() or "natives-windows" in member.lower() or
                   "natives-macos" in member.lower() for member in members):
                raise RuntimeError("Host-native JAR is forbidden in the SD package: " + name)

    # A compact README and START_HERE are the only non-switch payload files.
    release_url = f"https://github.com/a1c7e0/switchcraft/releases/download/{TAG}"
    readme = ("# Switchcraft device test package\n\n"
              f"Download and extract [{ARCHIVE_NAME}]({release_url}/{ARCHIVE_NAME}) directly into the SD root, "
              "merging files and preserving existing saves and configuration. Use application-mode "
              "hbmenu. Start with START_HERE.md and report results as PASS, FAIL or NOT TESTED.\n\n"
              f"For licensing and reproducibility, the matching source companion is "
              f"[{SOURCE_NAME}]({release_url}/{SOURCE_NAME}). Hardware execution is not established by this package.\n")
    selected["README.md"] = readme.encode()
    selected["START_HERE.md"] = (
        "# Switchcraft Device Test Package (3-NRO Consolidated Stack)\n\n"
        f"Extract this ZIP directly into the SD root: [download the package]({release_url}/{ARCHIVE_NAME}). "
        "Merge folders and preserve existing saves/configuration. Use Switch 1, Atmosphere, "
        "and **application-mode hbmenu** (hold R over a game title). The three core NROs are under `switch/`:\n"
        "- `switch/minecraft-launcher/minecraft-launcher.nro`\n"
        "- `switch/switch-diagnostics/switch-diagnostics.nro`\n"
        "- `switch/switchcraft-java25/switchcraft-java25.nro`\n\n"
        "## Recommended: 1-Click AutoTest + Wi-Fi Log Export (No SD Card Removal)\n\n"
        "1. Open `minecraft-launcher.nro` in application-mode hbmenu.\n"
        "2. Open **Test Suite / 实机测试** and press **X** (`Run All (13)` / `一键全部测试`).\n"
        "3. `envSetNextLoad` automatically runs each of the 13 diagnostic steps in a clean isolated process and returns to `minecraft-launcher.nro` after completion (or press **Y** `Resume` after any crash).\n"
        "4. Open **Logs & Wi-Fi / 日志与Wi-Fi**, press **Y** (`Start Wi-Fi` / `启动服务`), then open `http://<switch-ip>:8080/` from your phone or PC on the same Wi-Fi to browse logs or download `switchcraft-feedback.zip` directly.\n\n"
        "## Manual Per-Process Matrix\n\n"
        "If running tests manually outside AutoTest, launch a fresh process for each Java 25 action:\n\n"
        "| Order | NRO and mode | Pass marker |\n"
        "| --- | --- | --- |\n"
        "| 1–5 | `switch-diagnostics` (Platform, FFI/W^X/VMEM, NVK offscreen, Snapshot-6 profile, SDL3/VI present) | `[PASS]` / `PRESENTATION_PASS frames=60` |\n"
        "| 6–8 | `switchcraft-java25` Standalone (`Hello`, `JNI/FFM`, `JVMTI Agent`) | `Hello from Horizon Java 25`, `JAVA25 JNI FFM SUITE PASS`, `JAVA25_AGENT_SMOKE_PASS` |\n"
        "| 9–13 | `switchcraft-java25` Combined (`Hello`, `SDL FFM`, `LWJGL+Vulkan`, `VMA+Present`, `FreeType+OpenAL`, `STB+Shaderc+SPVC`) | Step-specific `PASS` markers in `mc-runtime/logs/` |\n\n"
        "Offline PC log collection fallback: `python3 switch/mc-runtime/tools/collect-feedback.py --sd-root /path/to/SD --output ./switchcraft-feedback.zip`. "
        "Download the matching separate source companion "
        f"[{SOURCE_NAME}]({release_url}/{SOURCE_NAME}) for licensing and reproducibility. "
        "Cross-builds and host results are not device passes.\n"
    ).encode()
    selected["switch/mc-runtime/tools/collect-feedback.py"] = (ROOT / "tools/collect-feedback.py").read_bytes()

    runtime_revision = manifest["java_switch_revision"]
    records = [{"path": name, "bytes": len(data), "sha256": digest(data)}
               for name, data in sorted(selected.items())]
    package_manifest = {
        "project": "Switchcraft", "target": manifest["target"], "release_tag": TAG,
        "package_id": TAG, "package_kind": "Minimal SD-root device test package",
        "source_revision": source_revision, "java_switch_revision": runtime_revision,
        "sdk_abi": 1, "hardware_verification": "NOT TESTED",
        "horizon_vm_java_jni_ffm_instrumentation": "NOT TESTED",
        "minecraft_title_on_horizon": "NOT ACHIEVED / NOT TESTED",
        "zero_services_launch_observation": "R4 zero-services-test opened and reached the main-entry marker; R4 L private-memory probe passed, including native results, permissions, canaries, split release, SDK ownership and cleanup. R3 launch-failure cause remains unproven.",
        "combined_y_scope": "Cross-built LWJGL core JNI plus SDL/Vulkan FFM diagnostic; device execution NOT TESTED.",
        "runtime_image_files": runtime_image,
        "runtime_image_modules": manifest["runtime_image_modules"],
        "runtime_minecraft_profile": manifest["runtime_minecraft_profile"],
        "applications": [{"name": app, "path": f"switch/{app}/{app}.nro",
                           "sha256": digest(selected[f"switch/{app}/{app}.nro"]),
                           "build_id": artifact_records[app + ".nro"]["build_id"],
                           "source_repository": artifact_records[app + ".nro"]["source_repository"],
                           "source_revision": artifact_records[app + ".nro"]["source_revision"]}
                          for app in APPS],
        "runtime_and_test_jar_count": len(jar_inventory),
        "runtime_and_test_jars": jar_inventory,
        "source_archive": {"name": SOURCE_NAME, "bytes": source_record["bytes"],
                           "sha256": source_record["sha256"],
                           "lwjgl_upstream_sha256": source_lock["lwjgl_core"]["source_archive_sha256"],
                           "components": manifest.get("source_companions", []),
                           "licenses": manifest.get("source_licenses", [])},
        "source_archive_notice": "Required separate matching release asset for licensing and reproducibility; not included in the SD ZIP.",
        "input_manifest_sha256": sha_file(args.manifest),
        "sd_files": records,
    }
    selected["manifest.json"] = (json.dumps(package_manifest, indent=2) + "\n").encode()
    sums = "".join(digest(data) + "  " + name + "\n" for name, data in sorted(selected.items()))
    selected["switch/mc-runtime/SD_FILES_SHA256SUMS"] = sums.encode()

    args.output_dir.mkdir(parents=True, exist_ok=True)
    output = args.output_dir / ARCHIVE_NAME
    epoch = int(subprocess.check_output(["git", "show", "-s", "--format=%ct", "HEAD"], cwd=ROOT))
    with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as archive:
        for name, data in sorted(selected.items()):
            member = zipfile.ZipInfo(name, date_time=time.gmtime(epoch)[:6])
            member.compress_type = zipfile.ZIP_DEFLATED
            member.external_attr = (stat.S_IFREG | 0o644) << 16
            archive.writestr(member, data)

    with zipfile.ZipFile(output) as archive:
        if archive.testzip() is not None or set(archive.namelist()) != set(selected):
            raise RuntimeError("ZIP integrity or inventory validation failed")
        for name, data in selected.items():
            if digest(archive.read(name)) != digest(data):
                raise RuntimeError("ZIP content verification failed: " + name)
        names = set(archive.namelist())
        if any(name.startswith(("switchcraft-docs/", "minecraft/")) for name in names):
            raise RuntimeError("Unexpected documentation tree or game payload in ZIP")
        if any(name.endswith((".o", ".a", ".elf", ".debug")) for name in names):
            raise RuntimeError("Debug/build products are not allowed in the SD package")
    package_manifest["archive"] = {"name": output.name, "bytes": output.stat().st_size,
                                   "sha256": sha_file(output)}
    manifest_path = args.output_dir / "manifest.json"
    manifest_path.write_text(json.dumps(package_manifest, indent=2) + "\n")
    (args.output_dir / "SHA256SUMS").write_text(
        f"{sha_file(output)}  {output.name}\n{sha_file(manifest_path)}  {manifest_path.name}\n")
    print(json.dumps({"archive": package_manifest["archive"], "sd_files": len(selected),
                      "nros": len(expected_nros), "jars": len(jars),
                      "runtime_image_files": len(runtime_image),
                      "hardware_verification": "NOT TESTED"}, indent=2))


if __name__ == "__main__":
    main()
