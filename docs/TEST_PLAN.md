# Physical test plan — snapshot 6 mainline (Consolidated 3-NRO Stack)

Every physical case begins as **NOT TESTED**. The Linux Demo title is separate
reference evidence; the Horizon game title remains **BLOCKED / NOT ACHIEVED**.
Extract the verified ZIP from `dist/device-test-slim/` directly onto the SD root
after checking `SHA256SUMS`. It contains the three consolidated NROs
(`minecraft-launcher.nro`, `switch-diagnostics.nro`, `switchcraft-java25.nro`),
the 10-module OpenJDK 25 runtime image, 17 JARs, and `collect-feedback.py`.
See [SD_TEST_PACKAGE.md](SD_TEST_PACKAGE.md) and [DEVICE_TEST_QUICKSTART.md](DEVICE_TEST_QUICKSTART.md).

Use **Switch 1, Atmosphere, Application Mode hbmenu** (hold `R` over a game title),
normal clocks, and supported `libnx` APIs. Keep SD backups and preserve user saves.

## Recommended Automated Queue (`minecraft-launcher.nro`)

Open `minecraft-launcher.nro`, open **Test Suite / 实机测试**, and press **X**
to run all 13 isolated steps via `envSetNextLoad`. Each step launches its target
NRO in a fresh process, evaluates stdout/stderr pass markers (`sc_autotest_evaluate_output`),
writes `sdmc:/switch/mc-runtime/logs/autotest-state.json`, and chains forward
before returning automatically to `minecraft-launcher.nro`.

If any step stalls or aborts, reopen `minecraft-launcher.nro` (stalled `"running"`
steps reconcile to `"crashed"`) and press **Y** (`Resume` / `断点继续`) to resume
with the remaining queue. Export logs anytime from **Logs & Wi-Fi / 日志与Wi-Fi**
-> **Y** -> `http://<switch-ip>:8080/feedback.zip`.

## Native Diagnostic Suite (`switch-diagnostics.nro`)

Can run via `--autotest=<step>` or interactively:
1. **`native-platform`** — Switch RAM/heap metrics, SD write/readback/remove roundtrip, `libnx` worker thread creation/join (`sum=500500`).
2. **`native-ffi-vmem`** — AAPCS64 integer/double downcalls, `libnx` RW/RX W^X closure upcalls, virtual memory probe.
3. **`vulkan-offscreen`** — Mesa NVK GPU enumeration, buffer transfer/readback, shader-rendered offscreen triangle.
4. **`vulkan-profile`** — Exact `26.4-snapshot-6` Vulkan 1.2 feature/property conformance query (`snapshot-vulkan.json`).
5. **`vulkan-present`** — SDL3 gamepad + `NWindow`/`VK_NN_vi_surface` swapchain presentation frames.

## Java 25 Zero + Static Provider Suite (`switchcraft-java25.nro`)

Each test requires a fresh application process (`--autotest=<step>` or interactive menu; at most one VM per process):
6. **`jvm-hello`** — OpenJDK 25 Zero minimal startup (`Hello from Horizon Java 25`).
7. **`jvm-jni-ffm`** — Standard JNI + Java 25 FFM downcall/upcall suite (`JAVA25 JNI FFM SUITE PASS`).
8. **`jvm-agent`** — JVMTI startup bytecode agent (`-javaagent`, `JAVA25_AGENT_SMOKE_PASS`).
9. **`sdl-ffm`** — Composed static symbol resolver + `SDL_GetVersion` via Java FFM (`SWITCHCRAFT_SDL_FFM_PASS`).
10. **`lwjgl-core`** — LWJGL 3.4.3 core JNI + Vulkan/SDL FFM bridge (`SWITCHCRAFT_LWJGL_CORE_PASS`, `SWITCHCRAFT_LWJGL_VULKAN_FFM_PASS`).
11. **`font-audio`** — FreeType glyph loading + OpenAL Soft SDL3 loopback (`SWITCHCRAFT_FONT_AUDIO_JAVA_PASS`).
12. **`stb-shaders`** — STB PNG decode + `shaderc` GLSL->SPIR-V + `SPIRV-Cross` reflection (`SWITCHCRAFT_UTILITIES_JAVA_PASS`).
13. **`vulkan-vma`** — Java SDL3/Vulkan 60-frame swapchain presentation + VMA allocator (`PRESENTATION_PASS frames=60`).

## Launcher Checks

Follow [LAUNCHER_TESTS.md](LAUNCHER_TESTS.md) for controller/touch 2D focus navigation
(`Sidebar` <-> `Instances` grid <-> `Inspector`), bilingual (`简体中文` / `English`)
switching, Dark/Light theme switching, online catalog refresh, SHA-1 asset repair,
archive/restore, Prism folder import, AutoTest orchestration, and LAN HTTP server export.
