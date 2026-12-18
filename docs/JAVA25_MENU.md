# Java 25 diagnostic menu and CLI runner

`switchcraft-java25.nro` writes structured startup diagnostics to `sdmc:/switch/mc-runtime/logs/switchcraft-java25.log` and redirects per-run VM output to unique tick-named `switchcraft-java25-vm-<ticks>-stdout.log` and `-stderr.log` captures.

## Execution Modes

1. **Automated CLI Mode (`--autotest=<step>` / `--test=<step>`)**:
   - Invoked directly from `minecraft-launcher.nro` via `envSetNextLoad`.
   - Supports the 8 Java 25 steps: `jvm-hello`, `jvm-jni-ffm`, `jvm-agent`, `sdl-ffm`, `lwjgl-core`, `font-audio`, `stb-shaders`, `vulkan-vma` (and validated pending Minecraft Demo launches via `launch-request.json`).
   - Evaluates stdout against required pass markers (`sc_autotest_evaluate_output`), updates `autotest-state.json` atomically, and chains back to the next step or `minecraft-launcher.nro` via `sc_chain_args`.
2. **Interactive Menu Mode**:
   - Displays the source revision, `NOT TESTED` hardware status banner, and action choices (`Hello`, `JNI/FFM`, `JVMTI Agent`, `SDL FFM`, `LWJGL+Vulkan`, `VMA+Present`, `FreeType+OpenAL`, `STB+Shaderc+SPVC`).
   - Enforces at most one JVM invocation per application process (`+` exits cleanly).

Menu choice definitions and bounds are validated on host by `tests/java25_menu_host.c` (`tests/test_java25_menu.py`); AutoTest orchestration and pass-marker evaluation are validated by `tests/autotest_host.cpp` (`tests/test_autotest.py`). Hardware status remains **NOT TESTED**.
