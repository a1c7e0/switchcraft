# Next Steps

1. **Physical Switch Smoke Validation (in sequence with fresh processes)**:
   - Run `java25-test.nro` (`A` Hello, `X` JNI/FFM, `Y` startup agent).
   - After standalone checks pass, run `switchcraft-java25.nro` (`A`, `X`, `Y`, `B`, `R`, `L`).
   - Optionally exercise `minecraft-launcher.nro` version refresh / asset verification against `sdmc:/` and collect logs via `tools/collect-feedback.py`.
2. **Capture and triage device logs**:
   - Export `switch/mc-runtime/logs/` (`java25-test.log`, unique tick-named VM stdout/stderr captures, `hs_err_pid*.log` if any) together with Atmosphere crash reports if any occur.
3. **Iterate after physical device results**:
   - Address any hardware/NVK/Horizon issues surfaced by device testing before attempting full Minecraft `26.4-snapshot-6` client launch on Switch.
