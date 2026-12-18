# Mainline architecture — snapshot 6 / Vulkan (3-NRO Consolidated Stack)

Solid paths have implemented and compiled code. Dashed paths are unavailable or
unverified runtime integration. **Every Horizon path is hardware NOT TESTED.**
Host reference execution is separate and is not a Switch execution backend.

```mermaid
flowchart TD
  HB[Application-mode hbmenu] --> L[minecraft-launcher.nro: Bilingual Split UI + AutoTest + Wi-Fi LAN]
  HB --> D[switch-diagnostics.nro: Unified Native & Vulkan Diagnostics]
  HB --> VMTEST[switchcraft-java25.nro: Unified OpenJDK 25 Zero VM + Demo]
  L -->|envSetNextLoad AutoTest| D
  L -->|envSetNextLoad AutoTest| VMTEST
  L --> LAN[Wi-Fi HTTP Log Server :8080 -> /feedback.zip]
  L --> PRISM[Portable Prism metadata & isolated instance profiles]
  L --> M[Inheritance / rules / classpath planner + runtime gate]
  M --> INSTALL[Read-only shared .minecraft]
  M --> PLAN[Strict Vulkan plan / isolated logs & config]
  D --> V[NVK offscreen fill & triangle + Snapshot-6 Vulkan 1.2 profile]
  D --> W[SDL3 / VI swapchain + gamepad presentation]
  D --> F[libffi AAPCS64 / libnx W^X closures & VMEM]
  VMTEST --> JVM[Cross-linked Horizon OpenJDK 25 / 10-module image / JNI / FFM / JVMTI]
  JVM --> LOOKUP[Composite resolver + static LWJGL/SDL3/VMA/FreeType/OpenAL/STB/shaderc/SPVC]
  LOOKUP -.-> NVK[Native NVK + Horizon GPU services]
  JVM -.-> BRIDGE[VulkanOnlyAgent Class-File API renderer transformation]
  BRIDGE -.-> MC[Minecraft 26.4-snapshot-6 Demo / title target]
```

`java-switch` (`bb26a97e58342835294eaf5c32605f6542582f57`) owns the OpenJDK 25 Zero
VM build, class library image (`java.base`..`java.instrument`), ABI-1 SDK, and
libffi code (Java 8 / `miniJVM` has been removed). This repository consumes that
fixed commit and builds the consolidated 3-NRO application suite.

The launcher (`minecraft-launcher.nro`) remains VM-free in-process (`JS_UNAVAILABLE`
never loads a JVM inside the launcher process) and queues all 13 isolated on-device
checks or Demo launches via `envSetNextLoad`. Diagnostic NROs exit back to
`minecraft-launcher.nro` (or hbmenu when invoked standalone); there is no `fork`/`exec`
or second VM initialization within one process.

## Graphics path

```mermaid
flowchart LR
  INPUT[Joy-Con / Pro / USB / Touch] --> SDL[Patched SDL3 Switch driver]
  SDL --> WIN[libnx NWindow]
  SDL --> VI[VK_NN_vi_surface]
  VI --> SWAP[VK_KHR_swapchain]
  SWAP --> NVK[Static Mesa NVK / GM20B]
  NVK --> DISPLAY[Horizon presentation]
  PROFILE[Exact Snapshot-6 base-feature queries] --> NVK
  JAVA[LWJGL FFM / JNI calls] -.-> SDL
  JAVA -.-> NVK
```

SDL3 is configured with GL/OpenGL ES/EGL disabled (`patches/sdl3-vulkan-only.patch`).
`scripts/verify-native-link.py` asserts that `switch-diagnostics.elf` and
`switchcraft-java25.elf` export real SDL3/Vulkan symbols and contain zero
`gl*`/`egl*` definitions.

## Runtime and startup

```mermaid
flowchart TD
  SCAN[Scan version JSONs] --> RESOLVE[Resolve inheritance / rules / dependencies]
  RESOLVE --> REQUIRE[Java 25 + classfile 69 + Vulkan profile]
  REQUIRE --> CHAIN[Chain envSetNextLoad -> switchcraft-java25.nro]
  CHAIN --> CREATE[JNI_CreateJavaVM + major 25 verification]
  CREATE --> MODULES[Composed static FFM/JNI native lookup + 10 modules]
  MODULES --> PATCH[Verify renderer SHA-256; enforce VulkanOnlyBackend]
  PATCH -.-> MAIN[Invoke Minecraft Demo main with isolated instance]
  CREATE -. failure .-> ERROR[Record stage & tick stdout/stderr logs -> return to launcher]
```

## Filesystem and log boundaries

```text
sdmc:/switch/
  minecraft-launcher/minecraft-launcher.nro
  switchcraft-java25/switchcraft-java25.nro
  switch-diagnostics/switch-diagnostics.nro
  mc-runtime/
    config/{launcher.json,launcher.example.json,launcher-ui.json}
    logs/{<app>.log,autotest-state.json,launch-plan.json,snapshot-vulkan.json}
    profiles/26.4-snapshot-6.json
    launchers/{switchcraft-launcher-bridge,switchcraft-lwjgl-horizon}.jar
    libraries/*.jar
    runtimes/openjdk25/{lib/modules,conf,legal,...}
    tests/{java25-hello,java25-tests,java25-agent-smoke-agent,java25-agent-smoke-app,switchcraft-native-smoke}.jar
    tools/collect-feedback.py
    licenses/
sdmc:/minecraft/.minecraft/{versions,libraries,assets,mods,config,saves,resourcepacks,shaderpacks}/
```

The shared game installation is read-only for diagnostics, allowlisted logs are
exported safely either over Wi-Fi (`/feedback.zip` via `minecraft-launcher.nro`) or
on a PC (`tools/collect-feedback.py`), and symlinks or out-of-allowlist files are
strictly refused.
