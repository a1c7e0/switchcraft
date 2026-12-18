# Launcher management, UI, and installation tests

The rewritten GUI launcher (`minecraft-launcher.nro`) implements bilingual
(`简体中文` / `English`) anti-aliased 2D rendering, Switch shared CJK+Standard
font fallback, a Prism-style split workspace (`Sidebar` + scrollable 2-column
`Instances` grid + right `Inspector`), online Prism metadata refresh, verified
vanilla download/repair, Prism folder import, settings-only duplication, archive/restore,
an integrated 13-step AutoTest orchestrator, and a read-only Wi-Fi HTTP log server.

All UI, controller, session, AutoTest, LAN HTTP server, metadata, downloader, and
installer paths are cross-built and host-tested. **Every Horizon UI/networking
and hardware execution case remains NOT TESTED.**

## Key User & Device Test Flows

1. **Bilingual & Theme Controls (`Settings / 系统设置`)**:
   - Toggle `简体中文` <-> `English` (`Left`/`Right`), cycle `ThemeMode` (`Auto`/`Dark`/`Light`), adjust default heap (`128..1024 MiB`), and confirm **Save Preferences** -> persists `lang`, `theme_mode`, and `heap_mib` while preserving unknown JSON keys in `launcher.json` and `launcher-ui.json`.
2. **2D Split Workspace Navigation (`Instances / 游戏实例`)**:
   - Scrollable 2-column grid supports >4 instances smoothly (`Up`/`Down` rows, `Left`/`Right` across columns, `Right` or `A` enters right-hand `Inspector`, `Left` from column 0 enters `Sidebar`, `L`/`R` switches tabs).
   - Touch taps query `compute_hitboxes` / `launcher_hit_box` dynamically on the live UI state so hitboxes and drawn cards never diverge.
3. **Prism Catalog & SHA-1 Verification (`Versions / 版本库`)**:
   - `Y` refreshes the catalog; `26.4-snapshot-6` install/repair streams SHA-1 verified artifacts into `sdmc:/minecraft/.minecraft` with safe `B`/`+` cancellation and `.part.owner` reuse.
4. **On-Device AutoTest Queue (`Test Suite / 实机测试`)**:
   - `X` queues all 13 isolated steps via `envSetNextLoad`; `Y` resumes after crash reconciliation; `A` runs a selected single step.
5. **SD-Pull-Free Wi-Fi Export (`Logs & Wi-Fi / 日志与Wi-Fi`)**:
   - `Y` starts `LanServer` on port `8080`, serving HTML dashboard `/`, JSON `/api/status`, read-only `/logs/<name>`, and `/feedback.zip` with allowlisted logs and SHA-256 `collection.json` (strictly refusing symlinks and game saves).

## Host Reproduction

```bash
make -j"$(nproc)" build/switchcraft-inspect build/launcher-preview build/switchcraft-install
make host-test-fast   # parallel fast host tests (cached via tests/host_compile_cache.py)
make host-test        # complete parallel host test suite
```

Render visual host previews (`1280x720`) with:

```bash
./build/launcher-preview /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf /tmp/preview.ppm instances dark zh /usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc
```
