# Next Steps

1. **Recommended Physical Switch Automated Smoke (`minecraft-launcher.nro`)**:
   - Extract the verified `dist/device-test-slim/switchcraft-test-suite-*.zip` onto the SD card root and launch `sdmc:/switch/minecraft-launcher/minecraft-launcher.nro` via Application Mode hbmenu (hold `R` over a game).
   - Open **Test Suite / 实机测试** and press `X` (`Run All (13)` / `一键全部测试`) to run the 13-step `envSetNextLoad` isolated AutoTest queue (`5` native/Vulkan steps in `switch-diagnostics.nro` + `8` OpenJDK 25 / JNI / FFM / LWJGL / Audio / Shader / VMA steps in `switchcraft-java25.nro`), returning automatically to the launcher after completion.
   - If any step aborts or crashes, reopen `minecraft-launcher.nro` (which reconciles the interrupted step to `crashed`) and press `Y` (`Resume` / `断点继续`) to continue from the next pending step.
2. **SD-Pull-Free Wi-Fi Log Export**:
   - Open **Logs & Wi-Fi / 日志与Wi-Fi**, press `Y` (`Start Wi-Fi` / `启动服务`), open `http://<switch-ip>:8080/` from phone or PC on the same LAN, and download `switchcraft-feedback.zip` (or run offline `python3 switch/mc-runtime/tools/collect-feedback.py --sd-root /path/to/SD --output ./switchcraft-feedback.zip`).
3. **Iterate after physical device results**:
   - Triage any Horizon NVK/JVM/FFM/UI issues revealed by the 13-step feedback bundle before attempting full Minecraft `26.4-snapshot-6` Demo gameplay on Switch.
