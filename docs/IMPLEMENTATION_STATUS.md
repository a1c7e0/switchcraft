# Implementation Status

## Current State

- **Java 25 external runtime pin**: Updated to `a1c7e0/java-switch` commit `33ccf335249a70348c70ee0d273464eaeadcf458` (`minecraft` profile: `java.base`, `java.logging`, `jdk.unsupported`, `java.management`, `java.desktop`, `java.datatransfer`, `java.xml`, `java.prefs`, `jdk.charsets`, `java.instrument`).
- **Horizon static native providers**: Cross-compiled and symbol-verified in `build/switchcraft-java25.elf` with zero undefined symbols (`scripts/verify-native-link.py`):
  - `SDL3` + `NVK` (`vkGetInstanceProcAddr` / `SDL_Vulkan_CreateSurface`)
  - `LWJGL 3.4.3` core + `STB` + `VMA`
  - `FreeType` + `OpenAL Soft 1.25.1` (SDL3-only backend, null backend removed)
  - `shaderc` + `SPIRV-Cross` (`shaderc`, `spirv-cross-c`)
  - Binary-search ($O(\log N)$) symbol lookup across the sorted export tables (`native_symbols_horizon.c`, `lwjgl_core_resolver.c`, `lwjgl_utilities_resolver.c`, `font_audio_resolver.c`, `shader_libraries_resolver.c`).
- **Horizon runtime & launcher robustness**:
  - `sc::replace_regular_file` (`src/metadata.cpp`) handles libnx `fsdev_rename` `EEXIST` when atomically updating regular files in `metadata.cpp`, `instances.cpp`, and `install.cpp`.
  - `download_parent_directory` (`src/download.cpp`) and `sc_mkdirs` (`src/platform.c`) preserve devoptab `<dev>:/` device roots.
  - Per-thread libcurl handles use shared-ownership slots (`CurlSlot`) and `cleanup_thread_download_transport()` on `LauncherSession::start_task` worker completion before thread exit.
  - `src/java25_integration.c` pre-checks VM log files with `fopen` before `freopen` so failed redirects keep stderr/console diagnostics intact.
- **Performance optimizations**:
  - `download_verified` and `verify_file_with_sha256` (`src/download.cpp`) fast-reject declared size mismatches before reading and compute SHA-1 + SHA-256 in a single streaming pass; `prepare_install` (`src/install.cpp`) reuses pre-verified clean cached files instead of re-reading them repeatedly.
  - `src/launcher.cpp` tracks dirty state (`pending_presents`), copies contiguous framebuffers in one `memcpy`, and sleeps via `svcSleepThread` when idle.
  - All build scripts (`scripts/build-all.sh`, `build-sdl3.py`, `build-lwjgl-core.py`, `build-font-audio.py`, `build-shader-libraries.py`) scale jobs with `nproc` / `os.cpu_count()`.
  - `scripts/build-java-runtime.sh` validates `dist/manifest.json` (`source_revision`, `source_tree_dirty == false`, profile flags, and required outputs) before skipping a `java-switch` rebuild, and `scripts/prepare-java25-runtime.py` cleanly replaces stale verified `build/java25-integrated` caches.

## Hardware Verification Status

- Historical R4 `zero-services-test` opened and passed the main-entry marker and `L` private-memory probe on Switch hardware (see `docs/evidence/`).
- Current Java 25 VM startup, JNI/FFM diagnostics, static provider calls on Horizon, and physical launcher/downloader execution remain **NOT TESTED** (`hardware_verification: "NOT TESTED"`).
- Running Minecraft `26.4-snapshot-6` on Horizon is **NOT ACHIEVED**.
