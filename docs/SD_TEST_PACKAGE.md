# Switchcraft SD device test package

The minimal SD deployment package under `dist/device-test-slim/` contains `switch/`, short setup instructions (`README.md`, `START_HERE.md`), and cryptographic manifests (`manifest.json`, `switch/mc-runtime/SD_FILES_SHA256SUMS`). Matching source companion archives, debug ELF symbols, and the static native SDK are generated as separate release assets in `dist/`.

## Copy to the SD root

1. Extract the verified minimal ZIP directly onto the SD card root, merging directories while preserving existing saves and configuration. The result must contain:
   - `SD:/switch/minecraft-launcher/minecraft-launcher.nro`
   - `SD:/switch/switch-diagnostics/switch-diagnostics.nro`
   - `SD:/switch/switchcraft-java25/switchcraft-java25.nro`
   - `SD:/switch/mc-runtime/` (10-module OpenJDK 25 image, 17 runtime/test/LWJGL/launcher JARs, `profiles/26.4-snapshot-6.json`, `tools/collect-feedback.py`, and `licenses/`)
2. Do **not** include game JARs, saves, or accounts in release ZIPs; user worlds remain isolated under `mc-runtime/instances/`.
3. Launch using Switch 1, Atmosphere, and **application-mode hbmenu** (hold `R` over a title).

## Consolidated Contents (3 NROs, 17 JARs)

- **`minecraft-launcher.nro`**: Bilingual (`简体中文` / `English`) split-workspace GUI, Prism instance/download manager, 13-step `envSetNextLoad` AutoTest orchestrator, and read-only Wi-Fi HTTP log server (`:8080`, `/feedback.zip`).
- **`switch-diagnostics.nro`**: Unified native platform/RAM/SD/threads, AAPCS64 libffi/W^X/VMEM, NVK offscreen, Snapshot-6 Vulkan 1.2 feature profile, and SDL3/VI swapchain presentation tests (`--autotest=<step>` or interactive menu).
- **`switchcraft-java25.nro`**: Unified OpenJDK 25 Zero VM host (`--autotest=<step>` / `--test=<step>` CLI or interactive menu) plus `26.4-snapshot-6` Demo launch.
- **17 JARs**:
  - 5 test JARs under `mc-runtime/tests/`: `java25-hello.jar`, `java25-tests.jar`, `java25-agent-smoke-agent.jar`, `java25-agent-smoke-app.jar`, `switchcraft-native-smoke.jar`
  - 2 launcher JARs under `mc-runtime/launchers/`: `switchcraft-launcher-bridge.jar`, `switchcraft-lwjgl-horizon.jar`
  - 10 library JARs under `mc-runtime/libraries/`: `jspecify` + 9 pinned LWJGL 3.4.3 JARs (`core`, `sdl`, `vulkan`, `freetype`, `openal`, `stb`, `vma`, `shaderc`, `spvc`).

## Run & Export Feedback Logs

Follow [DEVICE_TEST_QUICKSTART.md](DEVICE_TEST_QUICKSTART.md): run the **13-step AutoTest Queue** from `minecraft-launcher.nro` -> **Test Suite** (`X`), then open **Logs & Wi-Fi** -> `Y` to download `switchcraft-feedback.zip` directly over LAN (`http://<switch-ip>:8080/feedback.zip`) or use `tools/collect-feedback.py` offline on a PC. Hardware execution of this consolidated stack remains **NOT TESTED**.
