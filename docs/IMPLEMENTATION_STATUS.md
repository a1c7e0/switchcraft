# Implementation Status

## Current State

- **Java 25 external runtime pin**: Updated to `a1c7e0/java-switch` commit `bb26a97e58342835294eaf5c32605f6542582f57` (`minecraft` profile: `java.base`, `java.logging`, `jdk.unsupported`, `java.management`, `java.desktop`, `java.datatransfer`, `java.xml`, `java.prefs`, `jdk.charsets`, `java.instrument`). Legacy Java 8 / `miniJVM` code and JARs have been removed.
- **3-NRO Consolidated Stack (17 JARs)**:
  - `minecraft-launcher.nro`: Bilingual (`简体中文` / `English`) anti-aliased SDF 2D UI (`Instances` split workspace + `Versions` + `Test Suite` + `Logs & Wi-Fi` + `Settings`), Switch shared font loading (`ChineseSimplified` + `Standard`), 13-step `envSetNextLoad` AutoTest orchestrator, and SD-pull-free Wi-Fi LAN HTTP log server (`:8080`, `/feedback.zip`).
  - `switchcraft-java25.nro`: Unified OpenJDK 25 Zero VM host (`--autotest=<step>` / `--test=<step>` CLI + interactive menu covering Hello, JNI/FFM, JVMTI agent, SDL3 FFM, LWJGL core/Vulkan, VMA/present, FreeType/OpenAL loopback, STB/shaderc/SPIRV-Cross, and Minecraft `26.4-snapshot-6` Demo).
  - `switch-diagnostics.nro`: Unified native platform/libffi/VMEM/NVK offscreen/Snapshot-6 profile/SDL3-VI swapchain diagnostics (`--autotest=<step>` + interactive menu).
- **Horizon static native providers**: Cross-compiled and symbol-verified in `build/switch-diagnostics.elf` and `build/switchcraft-java25.elf` with zero undefined symbols and zero OpenGL/EGL symbols (`scripts/verify-native-link.py`).
- **Horizon runtime & launcher robustness**:
  - `sc::replace_regular_file` handles libnx `fsdev_rename` `EEXIST`; `sc_mkdirs` and `download_parent_directory` preserve devoptab roots (`sdmc:/`); `sc_chain_args` passes `--autotest=<step>` cleanly across `envSetNextLoad` chaining.
  - AutoTest reconciles interrupted `"running"` steps to `"crashed"` on launcher startup and supports one-click resume from the next pending step.
  - `LanServer` enforces read-only log allowlisting, strict symlink refusal, streaming SHA-256 `collection.json`, and zlib PKZIP generation.
- **Build & Test Optimization**:
  - Host native builders use `fcntl.flock` + SHA-256 up-to-date stamps; host C/C++ tests use `tests/host_compile_cache.py`; `scripts/run-host-tests.py` runs `--fast` (27 modules) and `--full` (36 modules) in parallel; `.github/workflows/ci.yml` validates pure host CI on every push/PR.

## Hardware Verification Status

- Historical R4 `zero-services-test` opened and passed the main-entry marker and `L` private-memory probe on Switch hardware (see `docs/evidence/`).
- Current 3-NRO consolidated builds, rewritten GUI, 13-step AutoTest queue, Wi-Fi LAN HTTP server, and Java 25 startup/workloads on Horizon remain **NOT TESTED** (`hardware_verification: "NOT TESTED"`).
- Running Minecraft `26.4-snapshot-6` on Horizon is **NOT ACHIEVED**.
