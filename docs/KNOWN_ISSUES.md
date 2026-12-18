# Known Issues

## Hardware & Runtime Unverified Scope
- **Java 25 Horizon execution (`NOT TESTED`)**: `switchcraft-java25.nro` cross-links cleanly with zero missing symbols (`JNI_CreateJavaVM`, `Agent_OnLoad_instrument`, and all static providers), and `java-switch` / Switchcraft host suites pass, but physical Switch startup and workload execution of the consolidated 3-NRO build are unverified.
- **AutoTest chaining & Wi-Fi HTTP server on hardware (`NOT TESTED`)**: Both are covered end-to-end by host integration tests (`tests/test_autotest.py`, `tests/test_lan_server.py`, `tests/test_launcher_session.py`), while live `envSetNextLoad` NRO chaining and libnx sockets await physical console verification.
- **Historical R3 native failure**: Earlier R3 launch failure remains unproven, though R4 native zero-services reached its main-entry marker and passed its `L` private-memory probe.
- **NVK Maxwell status**: Upstream NVK remains experimental on Maxwell (Nintendo Switch / Tegra X1); Vulkan device conformance under full snapshot-6 shaders on physical hardware is untested.
- **Launcher UI / HTTPS transfers on hardware (`NOT TESTED`)**: Live Switch HTTPS downloads, Swkbd text entry, touch hitboxes, and Chinese+Standard shared-font rendering on console await physical hardware feedback.
- **Unsupported features**: Fabric/mod loaders, Microsoft/MSA account authentication, and OpenGL rendering paths remain out of scope (`VulkanOnlyAgent` rejects OpenGL call sites).
