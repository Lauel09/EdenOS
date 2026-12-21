<!-- SPDX-License-Identifier: MPL-2.0 -->
# QEMU MCP Integration (`EarzuChan/EarzuQemuMcp`) — Fleet GUI Testing Spec

**Date:** 2026-12-21
**Owner:** Fleet tooling / infra lane
**Upstream:** `https://github.com/EarzuChan/EarzuQemuMcp` (MIT license; fork of `0xmortuex/qemu-mcp`, v0.2.0)

## Why Integrate This
- Existing scripted QMP gates (`tools/tests/HB-phase4-desktop-gui-qmp.py`, `HB-P7-vf6*-visual-gate.sh`) check fixed rectangles/markers and missed real interactive desktop regressions (`P0-DESK-1..4`: triangle cursor, blurry `1280x800@2x` fallback, dead window titlebar drags, `SIGSEGV` crashes when clicking Dock/apps).
- `EarzuQemuMcp` adds OS-dev headless QEMU MCP tools built for interactive agent GUI testing:
  - Pixel-based pointer/desktop controls: `qemu_click(x, y, double_click=...)`, interpolated `qemu_drag(x, y, to_x, to_y, duration_ms=...)`, `qemu_scroll`, `qemu_mouse(..., units="pixels")`, `qemu_type`, `qemu_key`.
  - Automatic visual feedback & stability checks: `qemu_screenshot` (PNG/JPEG with crop + scale) and `screenshot={"wait_stable": True}` (waits for 3 stable frames after input).
  - Serial + QMP inspection: `qemu_wait_serial`, `qemu_serial` (retained even after guest crash/exit), `qemu_qmp`, `qemu_inspect`, `max_runtime_s` safety timeout, and optional `vnc_display` for live viewing.

## Integration Scope (Dual-Arch `arm64` + `amd64`)
1. **Install isolated MCP server binary on host:**
   - Install `EarzuChan/EarzuQemuMcp` in an isolated Python tool env (`uv tool install` or dedicated venv) so `earzu-qemu-mcp` is on PATH / at a stable absolute path (never pollute system Python or conflict with upstream `qemu-mcp`).
   - Verify `earzu-qemu-mcp` starts cleanly and passes MCP stdio handshake.
2. **Wire MCP server into fleet clients:**
   - Register `earzu-qemu-mcp` in Antigravity (`agy`) MCP config (absolute path from `command -v earzu-qemu-mcp`, per upstream README) so `fleet/lane-agy.sh` and interactive `agy` sessions can invoke `qemu_*` tools directly.
   - Register in any secondary fleet client configs (`codex` / `opencode` MCP config) if used by fallback lanes.
   - Respect `fleet/preamble.txt` host-heat / concurrency rules: only testing/GUI-verification lanes (or serialized via `coord/buildlock` / dedicated VM lock) should boot VMs simultaneously; always pass `max_runtime_s` (e.g. `300`) and call `qemu_stop(force=True)` on exit.
3. **Add EdenOS launch-args helper for `qemu_boot`:**
   - Extend `tools/qemu/eden-desktop.sh` with a flag (e.g. `--print-mcp-args` or `--emit-qmp-json`) that prints the exact `qemu_boot` parameters (`arch`, `machine`, `accel`, `cpu`, `smp`, `extra_args` with UEFI/ESP/HFS/`virtio-gpu-pci`/`virtio-tablet-pci`, and **`auto_tablet=false`** since EdenOS provides its own `virtio-tablet-pci`) for both `--arch arm64` (HVF) and `--arch amd64`.
   - Confirm `qemu_qmp(name=..., command="query-mice")` reports an active absolute pointer (`current: true, absolute: true`) on both `arm64` and `amd64`.
4. **Document fleet usage:**
   - Add a short section to `Docs/DESKTOP-QUICKSTART.md` (and `Docs/fleet/notes/INDEX.md`) showing the standard interactive GUI verification loop: boot → `qemu_wait_serial` for loginwindow → `qemu_screenshot` → `qemu_type` login → `qemu_click` Dock icons (`Atlas`, `System Settings`, `Alacritty`) → `qemu_drag` window titlebar → `qemu_screenshot` + `qemu_serial` crash check (`0` `ReportCrash` / `SIGSEGV`) → `qemu_stop`.

## Exit Gate
- `earzu-qemu-mcp` installed and reachable from `agy` MCP tools.
- End-to-end interactive smoke test executed via `earzu-qemu-mcp` against EdenOS (`arm64` HVF primary + `amd64` verified): boots desktop, captures crisp PNG screenshot, moves/clicks pointer, drags a window, reads serial log, and stops cleanly with no leaked QEMU processes.
- Unblocks vision-verified interactive testing for `P0-DESK-1..4` and all future Phase 7/8 GUI lanes.
