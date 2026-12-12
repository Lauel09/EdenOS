# SkyLight bootstrap endpoints and client lifecycle (W1)

Clean-room spec: interoperability facts only. Sources: host macOS 26.3.1 (25D2128, arm64) launchd plist and SDK `SkyLight.tbd`/`CoreGraphics.tbd` (current 600, compat 64); `Docs/arm64/A14.md` §11.1 host observations; `Docs/specs/skylight-abi-audit.md`; host probe `tools/tests/skylight-probe/` (DYLD interposer trace `host-trace.txt`, run log `host-hello.log`). No Apple code copied.

## Server process and Mach services

- Job: `com.apple.WindowServer`, program `/System/Library/PrivateFrameworks/SkyLight.framework/Resources/WindowServer -daemon`, `POSIXSpawnType=Interactive`, `_Conclave=com.apple.backboardd.conclave` (host plist, re-verified 2026-12-12).
- Ten `MachServices` names (host plist): `com.apple.windowserver` (plain), `com.apple.windowserver.active` (HideUntilCheckIn), `com.apple.windowserver.watchdog` (HideUntilCheckIn), `com.apple.CARenderServer` (HideUntilCheckIn), `com.apple.CoreDisplay.master` (HideUntilCheckIn), `com.apple.CoreDisplay.Notification` (HideUntilCheckIn+ResetAtClose), `com.apple.iohideventsystem` (ResetAtClose), `com.apple.backboard.hid-services.xpc` (_ExperimentalNonLaunching), `com.apple.SpatialConnect.host` (HideUntilCheckIn), `com.apple.VirtualDisplay` (HideUntilCheckIn).
- Runtime `bootstrap_look_up` probe (`out/A14/a14-bootstrap-lookup.host.txt`): 7 of 10 LOOKUP-OK (`windowserver`, `.active`, `.watchdog`, `CARenderServer`, `CoreDisplay.Notification`, `iohideventsystem`, `VirtualDisplay`); `CoreDisplay.master`, `backboard.hid-services.xpc`, `SpatialConnect.host` return 1102 (HideUntilCheckIn/not checked in).

## Client endpoint actually used (probe-observed)

- In the probe trace the only display-stack service lookup is `bootstrap_look_up(com.apple.CARenderServer)` kr=0 (`host-trace.txt` line 4); no `com.apple.windowserver*` lookup appears during connection setup, window creation, menu setup, or click.
- Caveat: same-image calls inside the dyld shared cache may bypass the public interposer; a private lookup path is not excluded. `INFO_NEEDED: whether a private lookup for com.apple.windowserver* also occurs (sources tried: public bootstrap_look_up interpose over full hello-app run)`.
- All observed WindowServer MIG traffic goes to the CARenderServer service port (`remote=` port in every `MACHMSG` line for ids 40202/40208/40254/40273).

## Connection handshake

- `SLSMainConnectionID()` returns the process main connection id (probe hello log prints it; `Docs/specs/skylight-abi-audit.md` §2: `_SLSDefaultConnection()` returns the same value; `SLSDefaultConnection` symbol absent in SkyLight.tbd).
- AppKit/CoreGraphics call `SLSMainConnectionID()` repeatedly (190 calls in trace, same cid every time): implementations should cache after first connection.
- `CGSNewConnection(0, &cid)` / `SLSNewConnection(0, &cid)`: signature `CGError (int zero, CGSConnectionID *out)` (abi-audit §2, evidence H/P). Trace: `CALL CGSNewConnection x0=0 ...` then MIG id 40202 (send 108, recv 152) then `RET ... x0=0`; direct `SLSNewConnection` control call in hello log returns kr=0 with a fresh cid.
- Sequence on main-connection creation (trace lines 4-15): bootstrap lookup CARenderServer → MIG 40202 → MIG 40254 (send 24, recv 48) → MIG 40273 (send 24, recv 56) → later explicit `CGSNewConnection` repeats MIG 40202. Operation names for 40254/40273: `INFO_NEEDED: msgh_id 40254/40273 operation mapping (sources tried: register-preserving interpose trace correlation)`.
- `SLSReleaseConnection` exists (abi-audit §3 verified matching); not called in trace.

## Window lifecycle

- Entry points in tbds: `SLSNewWindow`, `CGSNewWindow`, `SLSOrderWindow`, `CGSOrderWindow`, `SLSSetWindowShape`, `CGSSetWindowShape`, `SLSReleaseWindow`, `CGSReleaseWindow`, `SLSFlushWindow`, `SLSFlushWindowContentRegion`, `SLSMoveWindow`, `SLSSetWindowTags` (SkyLight.tbd / CoreGraphics.tbd export lists).
- Window creation entry (probe, round 2): AppKit imports `_CGSNewWindow` and `_CGSNewWindowWithOpaqueShape` from CoreGraphics (`dyld_info -imports` of host AppKit, cached `out/W1/appkit-imports.txt`); the traced call is `CGSNewWindowWithOpaqueShape` with x0 = main cid (0xcbc5b, equal to hello's `SLSMainConnectionID` value), x1 = 5 (window type, semantics unproven), x2 == x3 (same pointer, bounds/shape candidate), x4 = 0x10000 (attributes candidate), x5 = out-pointer candidate; RET 0. Field semantics: `INFO_NEEDED: CGSNewWindowWithOpaqueShape argument field meanings (sources tried: register trace of one creation call)`.
- `CGSOrderWindow`/`CGSSetWindowShape` wrappers did not fire in the hello run (the imported `CGSSetWindowShapeWithWeighting` likewise silent); ordering/shape likely ride the NewWindow attributes or same-image calls. `INFO_NEEDED: order/shape call entry points in the create-to-front sequence (sources tried: 55-function interpose)`.
- Captured: `CGSNewRegionWithRect` x6 RET 0 during window setup/draw; `CGSReleaseWindow(cid, wid)` at exit with wid `0x9cb` equal to the NSWindow `windowNumber` printed in `host-hello.log` (2507 decimal = 0x9cb), RET 0.
- Verified signatures (abi-audit §1-3): `SLSOrderWindow` matching; `SLSGetWindowEventMask` writes 4 bytes; `SLSGetWindowBounds` writes a CGRect (zero until server realizes the window); `SLSMoveWindow(cid, wid, const CGPoint*)`; `SLSGetWindowList`/`SLSGetOnScreenWindowList` take a target-cid filter (0=all, -1=none).
- `SLSCopyDisplayUUID(did, CFUUIDRef *out)` called 5x RET 0 in trace (shape per abi-audit §2: 2 args, out-pointer).
- Non-display traffic in trace (`XPC_MACH_SERVICE com.apple.fonts`, `com.apple.lsd.mapdb`, `com.apple.tccd.system`, `com.apple.uiintelligencesupport.agent`; MIG 96519 to `com.apple.dock.server`) is AppKit/Foundation infrastructure, not SkyLight protocol.
- Backing store: client-created, shared with server (A14 §11.4); ravyn POSIX-shm mechanism is not Apple-shaped (§11.5).

## Menu bars

- `SLSSetMenuBars` and `CGSSetMenuBars` are exported (tbds); related exports include `_SLSGetMenuBar`, `_SLSGetDisplayMenubarHeight`, `_CGSGetProcessMenuBarWindowList`.
- Not called in the probe trace despite the hello app installing a main menu with two submenus. Host AppKit imports menu-bar functions from HIToolbox (`_HIMenuBarGetAppearance`, `_HIMenuBarRequestVisibility`, `_SetMenuWindowLevel` et al., `out/W1/appkit-imports.txt`), i.e. AppKit reaches the menu bar through HIToolbox, not `CGSSetMenuBars` directly. `INFO_NEEDED: SLSSetMenuBars/CGSSetMenuBars signature and which HIToolbox call emits it (sources tried: interpose trace + AppKit import list)`.

## Event port delivery

- `CGSGetEventPort(cid, &port)`: trace shows the call returning 0 right after connection setup (line 32-33); `SLSGetEventPort` shape per `Docs/specs/skylight-missing-8.md` (2 args incl. out-pointer, 8-byte return).
- Event records are 248 bytes (`0xf8`) per abi-audit §3 (`SLSClearEvent`); delivery is to the per-connection event port obtained above. Exact record layout: see existing specs; full field map `INFO_NEEDED` beyond size.
- Input producer on Apple: `com.apple.iohideventsystem` → WindowServer → app event port (A14 §11.4); ravyn libinput path is not binary-compatible.

## CANON gate advanced

- Phase 4 item C (SkyLight bootstrap endpoints from clean-room specs in `Docs/specs/skylight-*.md`). Companion: `Docs/specs/skylight-mig.md` for wire shapes.
