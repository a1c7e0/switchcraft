# Switchcraft

Minecraft `26.4-snapshot-6` Java 25 Zero & Vulkan bring-up, native static library providers, bilingual Switch-native Prism launcher UI, 13-step automated hardware test suite, and Wi-Fi LAN log server for Nintendo Switch (Horizon OS / `libnx`).

> [!NOTE]
> Hardware status: **NOT TESTED** for the current 3-NRO consolidated Java 25 + native provider builds, rewritten GUI, AutoTest queue, and Wi-Fi server. Do not represent cross-compilation or Linux host tests as physical Switch execution.

## Repository Layout

- `src/`: Horizon/host C and C++ runtime integration:
  - Bilingual (`简体中文` / `English`) anti-aliased split-workspace launcher (`launcher.cpp`, `launcher_ui.cpp`, `ui_canvas.cpp`, `ui_i18n.hpp`, `launcher_controller.cpp`, `launcher_session.cpp`, `launcher_jobs.cpp`)
  - 13-step `envSetNextLoad` AutoTest coordinator (`autotest.cpp`) & SD-pull-free Wi-Fi HTTP log server (`lan_server.cpp`)
  - Atomic config & Prism instance metadata (`metadata.cpp`, `instances.cpp`, `prism_metadata.cpp`), verified downloader/installer (`download.cpp`, `install.cpp`), launch request planner (`minecraft_launch_request.cpp`)
  - Consolidated diagnostics & Java 25 integration (`diagnostics.c`, `diag_ffi_vmem.c`, `vulkan.c`, `vulkan_present.c`, `java25_integration.c`)
  - Binary-searched static symbol resolvers (`native_symbols_horizon.c`, `lwjgl_core_resolver.c`, `lwjgl_utilities_resolver.c`, `font_audio_resolver.c`, `shader_libraries_resolver.c`, `composite_resolver.c`)
- `java/org/switchcraft/`: Vulkan-only ASM bytecode agent (`VulkanOnlyAgent.java`, `VulkanOnlyTransform.java`) and Horizon native smoke classes.
- `scripts/`: Dependency bootstrapping (`bootstrap-deps.py`), Java runtime preparation (`build-java-runtime.sh`, `prepare-java25-runtime.py`), cached static native builds (`build-sdl3.py`, `build-lwjgl-core.py`, `build-lwjgl-utilities.py`, `build-font-audio.py`, `build-shader-libraries.py`), parallel test runner (`run-host-tests.py`), verification (`verify-native-link.py`, `verify-artifacts.py`, `verify-artifacts.sh`), and packaging (`package.py`, `package-device-slim.py`).
- `config/`: Release metadata (`release.json`) and example launcher configuration (`launcher.example.json`).
- `dependencies.lock.json`: Exact source/artifact pins, including `java-switch` commit `bb26a97e58342835294eaf5c32605f6542582f57` (`minecraft` profile, 10 Java 25 modules; Java 8 `miniJVM` removed).
- `tests/`: Host C/C++/Java unittest suite (with `host_compile_cache.py`) covering metadata, atomic replacement, downloads, Prism install/verify, LVL/LWJGL/FreeType/OpenAL/shader bindings, launch planning, AutoTest queue state machine, LAN HTTP server/ZIP export, bilingual GUI canvas/hitboxes, and packaging.
- `docs/`: Architecture, status, known issues, next steps, and immutable historical evidence under `docs/evidence/`.

## Packaged Applications (3 Core NROs, 17 JARs)

- `minecraft-launcher.nro`: Bilingual Switch-native console launcher with split workspace GUI (`Instances`, `Versions`, `Test Suite`, `Logs & Wi-Fi`, `Settings`), Prism instance/download planning, 13-step `envSetNextLoad` AutoTest orchestrator, and SD-pull-free Wi-Fi LAN HTTP log server (`:8080`, `/feedback.zip`).
- `switchcraft-java25.nro`: Unified OpenJDK 25 Zero VM host combining standalone Java 25 / JNI-FFM / JVMTI agent modes with integrated SDL3/LWJGL/Vulkan/VMA/FreeType/OpenAL/STB/shaderc/SPIRV-Cross bring-up, Minecraft `26.4-snapshot-6` Demo launch, and `--autotest=<step>` / `--test=<step>` CLI mode.
- `switch-diagnostics.nro`: Unified native Horizon diagnostic suite covering RAM/SD/threads (`native-platform`), AAPCS64 libffi W^X closures & VMEM (`native-ffi-vmem`), NVK offscreen rendering (`vulkan-offscreen`), Snapshot-6 Vulkan 1.2 feature profile (`vulkan-profile`), and SDL3/VI swapchain presentation (`vulkan-present`).

## Build and Verify

```bash
python3 scripts/bootstrap-deps.py
make -j"$(nproc)" all build/launcher-preview build/switchcraft-inspect
python3 scripts/verify-native-link.py
make host-test-fast   # fast parallel C++/Python host tests
make host-test        # complete parallel host test suite (including upstream CMake & Java 25 VM tests)
```

To run the full clean-tree build and release packaging pipeline (`dist/device-test-slim/`, companion source tarball, debug symbols ZIP, native SDK tarball, and `SHA256SUMS`):

```bash
bash scripts/build-all.sh
```

By default, release filenames and tags come from `config/release.json` and can be overridden via `SWITCHCRAFT_RELEASE_TAG`, `SWITCHCRAFT_ARCHIVE_NAME`, and `SWITCHCRAFT_SOURCE_ARCHIVE_NAME`.
