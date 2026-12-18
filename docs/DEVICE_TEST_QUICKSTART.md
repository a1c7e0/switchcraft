# Switchcraft device test checklist

Historical R4 evidence established that native zero-services initialization opened and passed its `L` private-memory probe (see `docs/evidence/`). Current consolidated 3-NRO builds (`minecraft-launcher.nro`, `switchcraft-java25.nro`, `switch-diagnostics.nro`), rewritten bilingual UI, 13-step AutoTest queue, and Wi-Fi log server remain **NOT TESTED** on physical Switch hardware.

## Install the package

Extract the verified minimal device-test ZIP from `dist/device-test-slim/` directly onto the SD root, merging folders and preserving existing saves and configuration.

- `SD:/switch/minecraft-launcher/minecraft-launcher.nro`
- `SD:/switch/switch-diagnostics/switch-diagnostics.nro`
- `SD:/switch/switchcraft-java25/switchcraft-java25.nro`
- `SD:/switch/mc-runtime/...` (full 10-module OpenJDK 25 image + 17 runtime/test JARs + tools/licenses)

Always use **Switch 1, Atmosphere, and Application Mode hbmenu** (hold `R` while launching a game title). Album/applet mode has a reduced memory budget and will show `Applet · Limited RAM` in the launcher top bar.

## Recommended: 1-Click AutoTest Queue + Wi-Fi Export

1. Launch `minecraft-launcher.nro` in Application Mode hbmenu.
2. Open **Test Suite / 实机测试** (`L`/`R` or sidebar) and press **X** (`Run All (13)` / `一键全部测试`).
3. `minecraft-launcher.nro` writes `switch/mc-runtime/logs/autotest-state.json` and uses `envSetNextLoad` to execute all **13 isolated steps** sequentially in fresh processes, automatically returning to `minecraft-launcher.nro` after completion:
   - Steps 1–5 (`switch-diagnostics.nro`): `native-platform`, `native-ffi-vmem`, `vulkan-offscreen`, `vulkan-profile`, `vulkan-present`
   - Steps 6–13 (`switchcraft-java25.nro`): `jvm-hello`, `jvm-jni-ffm`, `jvm-agent`, `sdl-ffm`, `lwjgl-core`, `font-audio`, `stb-shaders`, `vulkan-vma`
4. If any step aborts or crashes, reopen `minecraft-launcher.nro` (it reconciles any stalled `"running"` step to `"crashed"`) and press **Y** (`Resume` / `断点继续`) to skip past the crashed step and resume the remaining queue.
5. Open **Logs & Wi-Fi / 日志与Wi-Fi** and press **Y** (`Start Wi-Fi` / `启动服务`). Open `http://<switch-ip>:8080/` from your phone or computer on the same Wi-Fi network to view live step results and download `switchcraft-feedback.zip` without removing the SD card.

## Manual Single-Step Reference

You can also select any individual step in **Test Suite** and press **A** (`--autotest=<step>`), or launch `switch-diagnostics.nro` / `switchcraft-java25.nro` directly from hbmenu (one VM invocation per process for `switchcraft-java25.nro`).

| Step ID | NRO | Required Pass Marker |
| --- | --- | --- |
| `native-platform` | `switch-diagnostics` | Exit 0 (`mem=PASS fs=PASS thread=PASS`) |
| `native-ffi-vmem` | `switch-diagnostics` | Exit 0 (AAPCS64 downcall/upcall + VMEM) |
| `vulkan-offscreen` | `switch-diagnostics` | Exit 0 (NVK fill & triangle) |
| `vulkan-profile` | `switch-diagnostics` | Exit 0 (`26.4-snapshot-6` Vulkan 1.2 query) |
| `vulkan-present` | `switch-diagnostics` | Exit 0 (SDL3 window + VI swapchain frames) |
| `jvm-hello` | `switchcraft-java25` | `Hello from Horizon Java 25` |
| `jvm-jni-ffm` | `switchcraft-java25` | `JAVA25 JNI FFM SUITE PASS` |
| `jvm-agent` | `switchcraft-java25` | `JAVA25_AGENT_SMOKE_PASS` |
| `sdl-ffm` | `switchcraft-java25` | `SWITCHCRAFT_SDL_FFM_PASS` |
| `lwjgl-core` | `switchcraft-java25` | `SWITCHCRAFT_LWJGL_CORE_PASS` + `SWITCHCRAFT_LWJGL_VULKAN_FFM_PASS` |
| `font-audio` | `switchcraft-java25` | `SWITCHCRAFT_FONT_AUDIO_JAVA_PASS` |
| `stb-shaders` | `switchcraft-java25` | `SWITCHCRAFT_UTILITIES_JAVA_PASS` |
| `vulkan-vma` | `switchcraft-java25` | `PRESENTATION_PASS frames=60` |

Offline PC feedback export fallback:

```bash
python3 switch/mc-runtime/tools/collect-feedback.py --sd-root /path/to/SD --output ./switchcraft-feedback.zip
```
