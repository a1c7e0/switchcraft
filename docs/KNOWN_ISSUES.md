# Known Issues

## Hardware & Runtime Unverified Scope
- **Java 25 Horizon execution (`NOT TESTED`)**: `java25-test.nro` and `switchcraft-java25.nro` cross-link cleanly with zero missing symbols (`JNI_CreateJavaVM`, `Agent_OnLoad_instrument`, and all static providers), and `java-switch` host classlib/native suites pass, but physical Switch startup and workload execution of the updated build are unverified.
- **Historical R3 `zero-services-test` failure**: Earlier R3 launch failure remains unproven, though R4 `zero-services-test` reached its main-entry marker and passed its `L` private-memory probe.
- **NVK Maxwell status**: Upstream NVK remains experimental on Maxwell (Nintendo Switch / Tegra X1); Vulkan device conformance under full snapshot-6 shaders on physical hardware is untested.
- **Launcher UI / network on hardware (`NOT TESTED`)**: While Horizon `fsdev_rename` (`EEXIST`), `sdmc:/` parent handling, `sc_mkdirs`, and worker `libcurl` handle cleanup have been fixed and host-tested, live Switch HTTPS transfers and UI input loops have not yet been re-run on hardware.
- **Unsupported features**: Fabric/mod loaders, Microsoft/MSA account authentication, and OpenGL rendering paths remain out of scope (`VulkanOnlyAgent` rejects OpenGL call sites).
