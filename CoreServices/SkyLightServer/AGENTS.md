# SkyLightServer (Harmony Compositor)

These rules add to the root `AGENTS.md` for `CoreServices/SkyLightServer/`.

## Resolution, HiDPI & Geometry Contract
- **Logical points everywhere:** All window frames, menu bar heights, dock insets, hit-test coordinates, cursor hotspots, and surface bounds are expressed in **logical points** and converted to backing pixels exclusively via `include/eden/HarmonyMetrics.h` (`hm_pt_to_px`, `hm_px_to_pt`, `hm_pixel_align`, `hm_work_area_pt`).
- **Zero hardcoded display sizes:** Never assume `1280x800`, `1440x900`, `1920x1080`, or a fixed `scale == 2.0`. Derive `width_px`, `height_px`, and `backing_scale` dynamically from the active display mode and handle runtime mode/scale changes cleanly.
- **No fractional blurriness or cursor/hit-test drift:** Cursor position, window titlebar buttons, resize edges, and client event coordinates must share a single point-to-pixel transform (`hm_pt_to_px` / `hm_px_to_pt`).

## Rendering, Dual-Arch & Opt-In Performance
- **Dual-arch parity (`arm64` + `amd64`):** Every compositor/shader/IPC change must build and pass on both `arm64` (HVF) and `amd64` (TCG `-cpu Penryn`, **zero AVX/AVX2/FMA**). Keep common compositor logic free of `#ifdef __aarch64__`/`__x86_64__` forks.
- **Backdrop blur is ON by default in Harmony Modern, so it must be cheap; Harmony Classic never blurs.** Cache the blurred result, redraw only what changed, and never blur again when nothing behind the window changed. Settings can turn it off; the solid look and Classic must then cost nothing extra. Other expensive effects stay **opt-in**. Measure with `tools/tests/HB-P1-LIVE-67-cpu-perf-gate.sh` before and after any change here.
- **Protocol & memory safety:** Validate every `CARenderProto.h` IPC payload length, surface ID, stride, and `width * height * 4` overflow before touching shared memory. Log structured diagnostics via `include/eden/EdenDiag.h` (`EDEN_LOG_WARN`/`EDEN_LOG_ERROR`) and assert internal state invariants with `EDEN_ASSERT`.

## Verification
- Run `sh tools/fleet/verify-code.sh` and `sh tools/fleet/check-format.sh` on modified files, plus `sh tools/fleet/verify-bin.sh <arm64|amd64>` on the staged binary.
- Verify with `sh tools/tests/HB-GUI-interact-gate.sh --arch arm64`: build + one terminal-driven boot that checks login, no panic/crash, desktop programs running, SkyLightServer restarts after `kill -9`, test apps stay alive 20 s, and idle CPU within limit. The maintainer checks look and feel by hand.
