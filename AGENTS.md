# Repository Guidelines (`switchcraft`)

This repository targets Minecraft `26.4-snapshot-6` on Nintendo Switch (Horizon OS / `libnx`) using Vulkan (`NVK` + `SDL3`), statically composed native providers (`LWJGL` 3.4.3 core/STB/VMA, `OpenAL Soft` 1.25.1 + `FreeType`, `shaderc`, `SPIRV-Cross`), a bilingual C++ Prism-compatible launcher/AutoTest/LAN server (`minecraft-launcher.nro`), and an external OpenJDK 25 Zero VM runtime pinned from `a1c7e0/java-switch` (`bb26a97e58342835294eaf5c32605f6542582f57`, `minecraft` 10-module profile).

## Non-Negotiable Rules

1. **Honest hardware verification**: Cross-builds, host ELF link proofs, UI previews, and Linux host unittests never establish Horizon hardware execution. Keep `hardware_verification: "NOT TESTED"` on unvalidated packages and never edit historical capture files under `docs/evidence/`.
2. **Branch & history integrity**: Never delete or rewrite `legacy/1.12.2` or existing `artifacts/*` remote branches.
3. **Clean-tree packaging**: `scripts/package.py` and `scripts/package-device-slim.py` require a clean Git working tree (`git status --porcelain` empty) and matching `java_switch.revision` in `dependencies.lock.json`. Always commit changes before running `bash scripts/build-all.sh`.
4. **No OpenGL on Horizon**: Mainline targets Vulkan only. `scripts/verify-native-link.py` fails the build if `gl[A-Z]*` or `egl[A-Z]*` definitions appear in `switch-diagnostics.elf` or `switchcraft-java25.elf`.
5. **Horizon filesystem semantics**:
   - libnx `fsdev_rename` returns `EEXIST` if the destination file already exists. Use `sc::replace_regular_file` (`src/metadata.hpp`) when replacing regular files atomically outside `download.cpp`.
   - libnx devoptab paths start with `<device>:/` (such as `sdmc:/` and `romfs:/`). Keep parent-directory helpers (`download_parent_directory` and `sc_mkdirs`) preserving `<dev>:/` roots rather than stripping the trailing slash to `sdmc:`.
6. **Standalone host-test link boundaries**:
   - `tests/test_config.py`, `tests/test_install.py`, and `tests/test_instances.py` compile `src/metadata.cpp`.
   - `tests/test_download.py` compiles `src/download.cpp` without `src/metadata.cpp`.
   - `tests/test_launcher_jobs.py` compiles `src/launcher_jobs.cpp` without `src/download.cpp`.
   Keep those module boundaries decoupled.
7. **Release metadata**: Configure default release tag and archive names in `config/release.json` (overridable via `SWITCHCRAFT_RELEASE_TAG`, `SWITCHCRAFT_ARCHIVE_NAME`, and `SWITCHCRAFT_SOURCE_ARCHIVE_NAME`), not hardcoded across multiple scripts.
