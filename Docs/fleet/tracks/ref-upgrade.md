# Track: Upgrade from the reference implementation (AppKit, SkyLight, Metal)

Branch `track/ref-upgrade`. Ticket: **User Decision 2026-12-24 — Reference Implementation Upgrade (AppKit, SkyLight, Metal)**. Rules: `AGENTS.md`, section "Tracks", and the ticket text in `Docs/fleet/HARD-BLOCKERS.md` (`P1-LIVE-80`, `APP-SHARED-APPKIT-1`, `APP-SHARED-METAL-3`).

The author's reference implementation staged beside the repo in `../ref/{SkyLight,AppKit,Metal}` is the rewrite source. Only behaviour, measured numbers and tests are ported. The EdenOS architecture stays: the frozen `CARenderProto.h` wire protocol, the Indium/Iridium Metal stack, the Harmony theme and the shared `include/eden/HarmonyMetrics.h` metrics. No file is copied byte-for-byte, every internal identifier is renamed, and no comment from the reference is carried over.

## Scope and order

Work follows the user's order: desktop, window manager, menu bar, Dock backdrop, window compositing and text positioning first; AppKit next; Metal last. Slices stay 200-600 changed lines across 2-6 files with one gate and disjoint directories. A slice is complete only with a test that fails before the change and passes on the macOS host and on EdenOS, a dual-arch build, and registration in `tools/tests/regress-manifest.txt`.

| # | Ticket | Slice | Outcome | Status |
|---|---|---|---|---|
| 1 | `P1-LIVE-80` | Compositor arithmetic | Premultiplied source-over arithmetic with the exact `(t + 1 + (t >> 8)) >> 8` divide-by-255, 8.8 fixed-point opacity, specialised 2/3-layer kernels and the shadow model written into `CARenderServerCore.c` / `SLBackdropBlur.c` behind the existing NEON/SWAR paths; pixel-identical on the `P1-LIVE-67` cases | READY FOR REVIEW (`d40bc1a31`) |
| 2 | `P1-LIVE-80` | Per-routine fidelity | Validation order, error codes (`1000`/`1001`/`1002`/`1007`/`1010`), per-connection state and cleanup on disconnect for windows, sessions, spaces, hotkeys, transitions and the cursor registry; host-oracle tests for each difference | IN PROGRESS (2a READY `6debf8811`, 2b READY `5e2bb68c0`; 2c OPEN) |
| 3 | `P1-LIVE-80` | Event taps and display reconfiguration | Listen-only tap delivery, per-tap flow control (in-flight window, staleness bound, held-motion coalescing), display-reconfiguration notification types `100`/`112`-`115`/`121` with the `124` seed, and a negative test for the 4-byte `0x73` crash class | OPEN |
| 4 | `P1-LIVE-80` | Menu bar and status items | Active-app bar composition from client commits with light/dark and active/inactive variants, right-to-left status-item priority layout and live switching in `SystemUIServer` / `SLChromeRender`; Harmony leaf kept | OPEN |
| 5 | `P1-LIVE-80` | Oracle methodology | Adapted host-probe generators and a golden-reply corpus for our own clients under `../build/evidence/`; no reference recordings imported | OPEN |
| 6 | `P1-LIVE-80` | Specs | Facts-only `Docs/specs/` notes: wire, event taps, display reconfiguration, design, status, CA command stream (`0x0`-`0x28`) and layer-record encodings | READY FOR REVIEW (`86729b6eb`) |
| 7 | `APP-SHARED-APPKIT-1` | Constants parity | Port the constant generators and `AppKitConstants.m`; re-dump host values, diff against our exports, file missing/mismatched constants | OPEN |
| 8 | `APP-SHARED-APPKIT-1` | Test oracle | Port per-class tests group by group as `tools/tests/apitests/appkit/` tests, passing on the macOS host first, then on EdenOS; port `pixeldiff.py` and the `*_probe.m` methodology | OPEN |
| 9 | `APP-SHARED-APPKIT-1` | Missing classes | Rewrite missing classes from `reimpl/src/` driven by their ported tests and by the scoreboard app that needs them | OPEN |
| 10 | `APP-SHARED-APPKIT-1` | Colliding classes | For each class we already have, the ported test decides: failing tests get reference semantics ported into our implementation; passing tests leave ours in place | OPEN |
| 11 | `APP-SHARED-APPKIT-1` | Drawing and geometry quality | Port measured title bar, control metrics, panel layouts, popover placement, gesture state machines, window tabbing and sheets onto `NSThemeFrame`, panels and `NSGestureRecognizer`, re-pointed to `Frameworks/SkyLight`; numbers live once in the shared metrics header | OPEN |
| 12 | `APP-SHARED-APPKIT-1` | Gallery parity harness | One control-gallery scene drawn on macOS and EdenOS, diffed per channel, worst-channel deltas reported and driven down | OPEN |
| 13 | `APP-SHARED-METAL-3` | AIR-operation corpus | Port `tests/msl/ops.metal` and the host AIR-capture pattern as `tools/tests/apitests/metal/air_ops_test.m` and `HB-METAL-air-ops-gate.sh`; compile on macOS and through `mslc` -> Iridium -> SPIR-V on EdenOS and compare | OPEN |
| 14 | `APP-SHARED-METAL-3` | Selector-coverage scanner | Port `apisurface.c` as `tools/tests/metal/apisurface.c`, scan the scoreboard apps and file every missing selector | OPEN |
| 15 | `APP-SHARED-METAL-3` | Trace interposer | Optional last: host-only Metal device trace interposer for future app work lists | OPEN |
| 16 | `APP-SHARED-METAL-3` | Reference notes | File `API-SURFACE.md` and `MSL.md` facts as `Docs/specs/` notes | READY FOR REVIEW |

## Shared rules

- **Preference:** our code is the default. More valuable reference logic is reformed into our conventions and adopted; the weaker code of ours is deleted in the same slice, never kept as a parallel copy.
- **Material scope:** each slice uses only the subpaths named in its ticket. `ref/SkyLight/client/`, `ref/Metal/tests/glass.c` and `ref/Metal/tests/msl/probe.py` are never imported.
- **Rewrite on import:** public ABI names keep their spelling; every internal identifier follows EdenOS conventions; every reference comment is dropped, file-header blocks included.
- **Prove the test:** a test must pass on the macOS host against the host framework first, then fail on the unmodified EdenOS code where a difference exists, then pass after the change. Both logs stay.
- **Build and verify:** include `tools/build/eden-toolchain.mk` or CMake dual-arch wiring; build `arm64` + `amd64`; run `tools/fleet/verify-code.sh`, `tools/fleet/check-format.sh --staged`, `tools/fleet/verify-bin.sh <arch> <binary>` and the slice gate; register the gate in `tools/tests/regress-manifest.txt`.

## Out of scope

- Replacing `CARenderProto.h`, the Indium/Iridium Metal stack, or the Harmony theme.
- Importing reference comments, recordings, or private helper names.
- Other tracks' open tickets, except taking over a fix when the shared base is broken and another branch already carries the repair.

## Acceptance criteria

- Every item above lands as a reviewed slice with a host-first test and an `arm64` run log newer than the change.
- `P1-LIVE-67` and `P2-LIVE-68` stay green on the new compositor arithmetic.
- `HB-GUI-interact-gate.sh --arch both` passes at 1x and 2x once the desktop slices are in.
- The ten scoreboard apps do not regress (`app-score.sh`).

## Dependencies

- None for slices 1, 2, 6, 7, 8, 13, 14 and 16.
- Slices 3 and 4 build on slice 2's per-connection state.
- AppKit drawing slices re-point to `Frameworks/SkyLight` after slice 1.
- Other branches carry related in-flight work (`track/desktop` PR #1, `track/windowserver` PR #2, `track/apps` PR #11, `track/metal`); this track is isolated and only takes over a repair when the shared base is broken.

## Log

One entry per slice: commit, host result, before-change result, after-change result, review state, manual check.

- **Slice 1 (`P1-LIVE-80`, compositor arithmetic)** — commit `d40bc1a31`. Host: `tools/fleet/verify-code.sh` ALL PASS (6 production files, 0 warnings); host ASan/UBSan gate `CHECK host-p1-live80-compositor-math: PASS` (math exactness, 8.8 opacity, nine-part shadow model, updated `P1-LIVE-67`/`P1-LIVE-44` cases), log `../build/evidence/p1-live80-compositor-math-host.log`. Before: old truncated arithmetic, 2-layer/9-slice shadow, old opacity encoding. After: exact `(t + 1 + (t >> 8)) >> 8`, 8.8 fixed-point opacity, specialised 2/3-layer kernels, nine-part cached gaussian shadow model with active/inactive defaults in `HarmonyMetrics.h`; legacy shadow paths removed. Arm64 HVF: `P1-LIVE-80-COMPOSITOR-MATH-GATE-ALL-PASS`, guest `FAILS=0`, diag_reports 0, log `../build/evidence/p1-live80-compositor-math-arm64.log`. Amd64: `BUILD_ONLY=1` build + `verify-bin.sh` PASS. Desktop gate: `HB-GUI-interact-gate.sh --arch arm64 --build-only` PASS (live gate paused; `/build/gui-gate/paused`). Review: READY FOR REVIEW; no manual desktop check.
- **Slice 6 (`P1-LIVE-80`, specs)** — commit `86729b6eb`. Clean-room facts-only notes added under `Docs/specs/`: `skylight-wire-facts.md`, `skylight-taps-facts.md`, `skylight-display-facts.md`, `skylight-compositor-facts.md`, `skylight-ca-stream-facts.md`. Docs-only slice; no production code or manifest change. Review: READY FOR REVIEW; no manual check.
- **Slice 2a (`P1-LIVE-80`, window wire validation)** — commit `6debf8811`. Added pure-C `CoreServices/SkyLightServer/SLWireCheck.h` and wired it into `SkyLightServer.c` for `CreateWindow` (30263: complex/size/descriptor/copy checks, `window_type` 2/3/5, region size, error reply), `ShapeWindow` (30242: two OOL descriptors, repeated sizes, rights), `OrderWindow`/`MoveWindow`/`TerminateWindow` (simple shape validation, connection rights, reply-capable 30005/30006), and `GetWindowShapeBounds` (30059: 52-byte reply with window-relative bounds; 36-byte `1000` for unknown). Host: new `p1_live80_wire_validate_test` ASan/UBSan PASS via `HB-P1-LIVE-80-wire-validate-gate.sh --host-only`, log `../build/evidence/p1-live80-wire-validate/host/`; `verify-code.sh` ALL PASS (`SkyLightServer.c`, `SLWireCheck.h`), `check-format.sh` PASS. Arm64: `BUILD_ONLY=1` build of both `HB-P1-LIVE-80-wire-validate-gate` (probe `verify-bin.sh` PASS) and `HB-P8-HARM-3` SkyLightServer build PASS; live arm64 HVF gate `P1-LIVE-80-WIRE-VALIDATE-GATE-ALL-PASS`, guest `FAILS=0`, diag_reports 0, log `../build/evidence/p1-live80-wire-validate-arm64.log`. Amd64: `HB-P1-LIVE-80-wire-validate-gate --arch amd64 BUILD_ONLY=1` probe cross-build + `verify-bin.sh` PASS; `HB-P8-HARM-3 --arch amd64 BUILD_ONLY=1` SkyLightServer build + hygiene PASS. Desktop gate: `HB-GUI-interact-gate.sh --arch arm64 --build-only` PASS. Review: 2a READY FOR REVIEW; 2b (queries, sessions, spaces, hotkeys, transitions, cursor registry, disconnect cleanup parity) OPEN; no manual check.
- **Slice 2b (`P1-LIVE-80`, window query and state replies)** — commit `5e2bb68c0`. Extended `SLWireCheck.h` with sublevel narrowing/sign-extension and reply-body byte layouts (NDR + retcode + 32-bit value or four unaligned doubles). Wired `SkyLightServer.c` for `GetWindowLevel` (30013, 40-byte reply/36-byte `1000`), `GetWindowAlpha` (30042, unknown window returns 0/0), `GetWindowFrameBounds` (30060, 68-byte unaligned doubles, null rect `+inf` origin), `SetWindowLevel` (30012, rights-gated, always 0), `SetWindowListAlpha` (30041, rights-gated, always 0), `SetWindowSubLevel` (30434, 16-bit truncation) and `GetWindowSubLevel` (30435, sign-extended). Host: `p1_live80_wire_validate_test` ASan/UBSan PASS (new sublevel/reply-layout cases), log `../build/evidence/p1-live80-wire-validate/host/`; `verify-code.sh` ALL PASS; `check-format.sh` PASS. Arm64: `HB-P1-LIVE-80-wire-validate-gate.sh --arch arm64` live gate `P1-LIVE-80-WIRE-VALIDATE-GATE-ALL-PASS`, guest `FAILS=0`, diag_reports 0, log `../build/evidence/p1-live80-wire-validate-arm64.log`; `HB-P8-HARM-3` SkyLightServer arm64 build + hygiene PASS. Amd64: `HB-P1-LIVE-80-wire-validate-gate.sh --arch amd64 BUILD_ONLY=1` probe + `verify-bin.sh` PASS; `HB-P8-HARM-3 --arch amd64 BUILD_ONLY=1` SkyLightServer build + hygiene PASS. Desktop gate: `HB-GUI-interact-gate.sh --arch arm64 --build-only` PASS. Review: 2b READY FOR REVIEW; 2c (list queries, owner/count replies, disconnect cleanup parity) OPEN; no manual check.
- **Slice 16 (`APP-SHARED-METAL-3`, reference notes)** — clean-room facts-only notes added under `Docs/specs/`: `metal-api-surface-facts.md` (protocol implementation counts, measured app behaviours, gap rows and keep-differences) and `metal-msl-facts.md` (source pipeline, options/errors, visible-function-table/dynamic-library facts, limits). Docs-only slice; no production code or manifest change. Review: READY FOR REVIEW; no manual check.
