# Switchcraft

Minecraft `26.4-snapshot-6` Java 25 and Vulkan bring-up, native static library providers, Prism launcher UI, and Nintendo Switch (Horizon OS / `libnx`) diagnostic packaging.

> [!NOTE]
> Hardware status: **NOT TESTED** for the current Java 25 + native provider integration and launcher builds. Do not represent cross-compilation or Linux host tests as physical Switch execution.

## Repository Layout

- `src/`: Horizon/host C and C++ runtime integration, Prism launcher UI (`launcher.cpp`, `launcher_ui.cpp`, `launcher_session.cpp`, `launcher_jobs.cpp`), atomic config/instance metadata (`metadata.cpp`, `instances.cpp`), verified downloader and installer (`download.cpp`, `install.cpp`), launch request planner (`minecraft_launch_request.cpp`), and static symbol resolvers (`native_symbols_horizon.c`, `lwjgl_core_resolver.c`, `lwjgl_utilities_resolver.c`, `font_audio_resolver.c`, `shader_libraries_resolver.c`, `composite_resolver.c`).
- `java/org/switchcraft/`: Vulkan-only ASM bytecode agent (`VulkanOnlyAgent.java`, `VulkanOnlyTransform.java`) and Horizon native smoke classes.
- `scripts/`: Dependency bootstrapping (`bootstrap-deps.py`), Java runtime preparation (`build-java-runtime.sh`, `prepare-java25-runtime.py`), static native builds (`build-sdl3.py`, `build-lwjgl-core.py`, `build-lwjgl-utilities.py`, `build-font-audio.py`, `build-shader-libraries.py`), verification (`verify-native-link.py`, `verify-artifacts.py`, `verify-artifacts.sh`), and packaging (`package.py`, `package-device-slim.py`).
- `config/`: Release metadata (`release.json`) and example launcher configuration (`launcher.example.json`).
- `dependencies.lock.json`: Exact source/artifact pins, including `java-switch` commit `33ccf335249a70348c70ee0d273464eaeadcf458` (`minecraft` profile, 10 Java modules).
- `tests/`: Host C/C++/Java unittest suite covering metadata, atomic replacement, downloads, Prism install/verify, LVL/LWJGL/FreeType/OpenAL/shader bindings, launch planning, and packaging.
- `docs/`: Architecture, status, known issues, next steps, and immutable historical evidence under `docs/evidence/`.

## Packaged Applications (9 NROs)

- From `a1c7e0/switchcraft`:
  - `switch-diagnostics.nro`: Native memory, SD, input, threads, and next-load menu.
  - `vulkan-test.nro`: NVK transfer/readback and offscreen triangle.
  - `vulkan-present.nro`: Snapshot-6 base feature profile, SDL3 gamepad/window, and VI swapchain presentation.
  - `minecraft-launcher.nro`: Instance management, Prism install/verify UI, strict Vulkan arguments, and explicit Java 25 runtime gate.
  - `switchcraft-java25.nro`: Genuine Java 25 Hello and JNI/FFM SDL3/LWJGL/Vulkan/audio/shader diagnostics with the composed native resolver.
- From pinned `a1c7e0/java-switch` (`33ccf335249a70348c70ee0d273464eaeadcf458`):
  - `java-test.nro`, `ffi-test.nro`, `zero-services-test.nro`, `java25-test.nro`.

## Build and Verify

```bash
python3 scripts/bootstrap-deps.py
make -j"$(nproc)" all
python3 scripts/verify-native-link.py
make host-test
```

To run the full clean-tree build and release packaging pipeline (`dist/device-test-slim/`, companion source tarball, debug symbols ZIP, native SDK tarball, and `SHA256SUMS`):

```bash
bash scripts/build-all.sh
```

By default, release filenames and tags come from `config/release.json` and can be overridden via `SWITCHCRAFT_RELEASE_TAG`, `SWITCHCRAFT_ARCHIVE_NAME`, and `SWITCHCRAFT_SOURCE_ARCHIVE_NAME`.
