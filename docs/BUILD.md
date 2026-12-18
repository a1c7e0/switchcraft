# Build and reproducibility

Mainline target: `26.4-snapshot-6` / OpenJDK 25 Zero / Vulkan (`NVK` + `SDL3`). Legacy OpenGL builds live on branch `legacy/1.12.2`; the OpenJDK 25 Zero runtime and ABI-1 SDK are owned by `a1c7e0/java-switch` (Java 8 / `miniJVM` has been removed).

```sh
bash scripts/build-all.sh
```

Requires Linux x86_64, Python 3.12+, GCC/G++, GNU Make, patch, Git, and HTTPS access (`libcurl`, `openssl`, `zlib`). `DEVKITPRO` selects an existing devkitA64/libnx toolchain; `JAVA_SWITCH_SOURCE` selects a clean checkout of `a1c7e0/java-switch` at the locked commit in `dependencies.lock.json`. Otherwise dependencies are bootstrapped under `.deps/`.

Exact pins and SHA-256 checksums live in `dependencies.lock.json`: devkitA64 GCC 15.2.0, libnx 4.12.0, Mesa-25.0.7 NVK, `etonedemid/SDL` (`SDL3`) plus `patches/sdl3-vulkan-only.patch`, `LWJGL` 3.4.3, `OpenAL Soft` 1.25.1, `Shaderc` 2026.3, `SPIRV-Cross` 0.68.0, `curl` 7.69.1, and `java-switch` `bb26a97e58342835294eaf5c32605f6542582f57` (`minecraft` 10-module profile with `java.base` + `java.instrument`).

## Fast Incremental & Parallel Host Workflows

```sh
make -j"$(nproc)" all build/launcher-preview build/switchcraft-inspect
python3 scripts/verify-native-link.py
make host-test-fast   # parallel fast C++/Python unittest suite (cached binaries)
make host-test        # full parallel suite including host CMake & Java 25 VM tests
python3 scripts/verify-artifacts.py
scripts/package.sh
scripts/verify-artifacts.sh
```

- Host native providers (`build-lwjgl-core.py`, `build-lwjgl-utilities.py`, `build-font-audio.py`, `build-shader-libraries.py`, `build-lwjgl-horizon.py`) synchronize with `fcntl.flock` and SHA-256 up-to-date stamps (pass `--force` to bypass stamps).
- Host C/C++ unit tests use `tests/host_compile_cache.py` under `build/host-test-cache/`.
- `scripts/run-host-tests.py` runs tests in parallel (`--fast`, `--full`, or `--ci-host-only`).
- `.github/workflows/ci.yml` automatically runs fast pure-host verification and UI preview rendering on `push`/`pull_request`; `.github/workflows/build.yml` runs full devkitA64 cross-builds.

All three consolidated NROs (`switch-diagnostics.nro`, `minecraft-launcher.nro`, `switchcraft-java25.nro`) use `Author = "Switchcraft"`, `Version = "0.1.0"`, and pass NRO0/ASET/NACP/icon/ELF build-ID checks (`scripts/verify-artifacts.py`). Debug ELFs/maps are archived in `dist/switchcraft-debug-symbols.zip`, host/native contract headers & static archives in `dist/switchcraft-native-sdk.tar.gz`, the minimal SD ZIP in `dist/device-test-slim/`, and the complete source archive in `dist/switchcraft-source-*.tar.gz`. Every NRO remains **NOT TESTED** on physical Switch hardware.
