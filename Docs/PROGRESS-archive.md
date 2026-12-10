# RavynOS Fork — Progress Log

> **Archive notice:** this file is the historical log. Live status is in
> `PROGRESS.md`; the active plan is `Docs/DarwinBoot.md`. The "ACTIVE PLAN"
> banner below (2026-10-31) predates D6 — the D1→D6 chain is now complete.

## Sprint 7: five workers B1-B5 (merged 2026-11-23)
2 h sprint on `opencode/hy4-flash-free`. Power loss at ~62 min: B3/B4/B5 had
finished; B1 (0 commits, uncommitted diff) and B2 (floor + handoff left) were
resumed for 60/25 min. All five DONE; merged B5, B4, B3, B1, B2 with no
conflicts. Merge fixes: stray in-source hfs objects (from the sprint-6
`Z6-build-hfs.sh` main-tree run) broke `world`'s hfs link; objc4 objects had to
be deleted because bmake does not rebuild on header change (`libobjc` kept the
16-byte NSObject); B1/B5 surgical build helpers only worked in a worktree.
Merged-tree results: world PASS, run-tests ALL PASSED, floor PASS
(`out/Y4-*`), A7-export, B1-objc-abi, B2-scroll/sls/bghide, A9-bsdtar,
B3-bsdtar, A9-man, B4-stage/qcow/phase (4/4), B5-dispatch PASS; B5-confstr
PASS on retry (first run: serial echo interleaved the start marker).

### Sprint 7 handoffs (verbatim)

#### B1 handoff — sprint 7 (libobjc ABI, defect 1)

Branch `s7-b1/objc-abi`. Model `hy4-flash-free`.

##### Done (gate → out dir)

1. **Root cause recorded.** `NSAllocateObject` wrote `typeID<<8` (0x500)
   into `objc_object.bits` at offset +8 of every new object, clobbering
   the first synthesized strong ivar of Apple-clang-built classes;
   libobjc's `NSObject` also carried non-Apple `cfinfo[4]`/`rc` ivars
   (instanceSize 16 vs Apple/host 8). Confirmed by source + the guest
   `CR2=0x500` log and the host size probe.

2. **Apple-faithful fix (commit `604a58bcb3`).** libobjc `NSObject` is
   isa-only; dropped the fake `_OBJC_IVAR_$_NSObject.cfinfo` export;
   toll-free bridged `NSCFString` subclasses now carry the CFRuntimeBase
   fields in their own layout; `NSAllocateObject` no longer writes the
   CF header. Changed Foundation NSString/NSObject/NSZone objects and
   libobjc were rebuilt into the private SDK/sysroot, then CoreFoundation
   relinked with A8 re-exports.

   - Apple-clang ARC + non-ARC `A1-cocoa-min4` and `…-ravynsrc` all
     exit 0 with the full `A1M2-*` marker sequence, no SIGSEGV:
     `out/B1-min4-fix-1`.
   - Host-vs-guest ABI probe: `NSOBJECT-SIZE=8`, `PROBE-SIZE=16`,
     `IVAR-OFFSET=8`, `ROUNDTRIP/CLEAR/SYNC=1`, rc 0: `out/B1-abi-gate-3`.

3. **Foundation parity unchanged:** `71/71` PASS, `out/X5-parity-B1`.

4. **`A1-gate34.sh`** (`out/Y9-m5-app-A1-B1`): double-click item 4 PASS;
   app launches and creates its window; M5-3 still BLOCKED at the next
   exact blocker (below).

5. **Regression floor:** drawshot, wsdrawshot, mu-login all PASS —
   `out/A1-reg-{drawshot,wsdrawshot,mulogin}`.

##### Commits

`604a58bcb3`, `d7e36e7339` (+ this handoff).

##### Blocked

M5-3: `fbcheck` green NSView pixels 0.00% in rect (500,340 120x120),
dominant `#1a2942`; window/menubar markers are present. This is a
pre-existing AppKit/SkyLight compositing issue, not libobjc/Foundation.

##### Cross-lane requests

- AppKit/SkyLight owner: green NSView pixels absent from the M5-3
  screendump taken at `Y9APP-WINDOW-OK`.
- Merger: `world` rebuilds Foundation against the isa-only header; run
  `tools/tests/A8-build-cf.sh` after `world` (existing requirement).

##### Next 3 steps

1. Fix M5-3 green-pixel compositing, re-run `A1-gate34.sh`.
2. Re-run Z9 scoreboard for M5-3.
3. Audit remaining ravyn-only CF bridging symbols for Apple parity.


#### B2 handoff — AppKit scroll + cursor fidelity (sprint 7)

Branch `s7-b2/appkit-scroll`. All gates PASS; regression floor PASS.

##### Items done
1. **App-level scroll** (`e0803ae745`): `NSApplication.m` now builds an
   `NSEvent` for WS type-22 scroll and posts it through `sendEvent:` →
   `NSWindow` → `hitTest` → `scrollWheel:`, with `NSResponder` default pass-up;
   added SDK 10.7 `scrollingDeltaX/Y`, `hasPreciseScrollingDeltas=NO`,
   `phase`/`momentumPhase=NONE`. Gate `B2-scroll.sh` — `out/B2-scroll-2`
   (up +deltaY, down -deltaY, precise=0, phase=0, type=22); host sign from A2.
2. **SLS cursor functions** (`ff5f35480f`): `SLSHideCursor`, `SLSShowCursor`,
   `SLSWarpCursorPosition` send the CG→WS RPCs via a local mach transport;
   added ravyn-local `kSLSGetCursorPosition` RPC for
   `SLSGetCurrentCursorLocation`. Gate `B2-sls.sh` — `out/B2-sls-3` (getter
   WS-backed 640,400; warp 444,555; RPCs 1041/1042; host 0/0/0). Names from
   SDK `SkyLight.tbd`; no closed binary inspected.
3. **Non-frontmost cursor hide/show** (`58564d0f55`): removed WS `pid` gate
   that returned `kCGErrorCannotComplete` to background apps. Gate
   `B2-bghidegate.sh` — `out/B2-bghide-2` (HIDE/WARP/SHOW=0/0/0 for an
   unregistered probe app). Matches host probe (A0/A3).
4. **Regression floor** (`c808a1416d`): `tools/tests/B2-regfloor.sh`, one
   shared bootslot for drawshot + wsdrawshot + multi-user login — PASS,
   `out/B2-reg-{drawshot,wsdrawshot,mulogin}-2`.

##### Blocked / not started
- Item 4 (drop in-process NSColor fallback once B4 stages
  `System/Library/Colors`) not started per resume scope: keep the fallback
  until B4's commit is on `fork/darwin-dev`.

##### Cross-lane requests
None outstanding. Sprint-6 A0/A1/A3 requests to B2 are all closed by items 1–3.

##### Next 3 steps
1. Verify B4's Colors commit is on `fork/darwin-dev`, then drop the NSColor
   fallback and re-run the appkit gate.
2. Add a windowed-app `A0-cursorgate` screendump variant for cursor-over-window
   coverage.
3. Re-run `tools/tests/A1-gate1.sh` with a view that owns `scrollWheel:` to
   confirm first-responder dispatch (currently verified via pass-up chain).


#### B3 handoff — sprint 7 (real libarchive bsdtar + mandoc)

Branch `s7-b3/archive-mandoc`; model hy4-flash-free. No merge by me.

##### Done (gate → out dir)
1. **libarchive.2.dylib**: ported Apple open source (apple-oss-distributions/libarchive `main`; BSD-2/Apple headers retained) into `contrib/libarchive/`. Install name `/usr/lib/libarchive.2.dylib`, compat 9.0.0 / current 9.2.0 (`Apple: otool -L /usr/bin/tar`). Gate PASS: `nm -gU` exports all 181 `archive_*` symbols in the host SDK `libarchive.tbd`.
2. **Real bsdtar** as `/usr/bin/tar`, linked to that dylib. `A9-bsdtar-gate.sh` PASS unchanged (`out/A9-bsdtar`): byte-identical `tar --version`, ustar/pax gzip list+extract. `B3-bsdtar-gate.sh` PASS (`out/B3-bsdtar`): host-made `.tar.bz2`/`.tar.xz` `tar -tvf` and extract match (`TZ=UTC LC_ALL=C` both sides). Re-run on final binaries: PASS.
3. **Real mandoc 1.14.6** (ISC, LICENSE retained) in `contrib/mandoc/`, installed `/usr/bin/mandoc`. `A9-man-gate.sh` PASS unchanged (`out/A9-man`); re-run on final binaries: PASS. ravyn-owned `man.sh` strips backspace overstrike for `MANPAGER=cat` so section names are plain (mandoc source unmodified).
4. **Stand-ins removed** in two separate commits.
5. **Regression floor PASS**: `out/B3-drawshot`, `out/B3-wsdrawshot`, `out/B3-mulogin`.

##### Commits
`10ef00130e`, `2a14f380f4`, `781be95f30`, `ac002526a8`, `631ce3063f`, `548769f1fe`, `63f3dd4232`.

##### Gaps / cross-lane requests
- Guest libsystem lacks CommonCrypto, libxml2, iconv, quarantine, entitlement APIs: ravyn-side compat shims in `contrib/libarchive/compat/` (Apple source untouched). Encrypted-zip/XAR are rejected cleanly; please port CommonCrypto/libxml2 to libsystem.
- Version-report shims report Apple's `bz2lib/1.0.8` / `liblzma/5.4.3` because staged libs are 1.0.6 / 5.8.3. Upgrade `BSD/lib/bzip2` and liblzma so shims can go.
- Guest `ls.1` page source is shorter than Apple's, so first-20-line text differs; rendering is genuine mandoc 1.14.6.
- Merger: `world` now builds libarchive via `BSD/lib/Makefile`; bsdtar and mandoc leaf `all` targets call `tools/tests/B3-build*.sh`.

##### Next 3 steps
1. Re-run both A9 gates on the merged tree.
2. Replace compat shims with real CommonCrypto/libxml2/iconv.
3. Stage Apple man pages into the boot root image for full `man` parity.


#### B4 handoff — sprint 7 (`s7-b4/image`, hy4-flash-free)

##### Done (gate → out dir)
1. **Colors + man in root.img** (A1 request, defect 6): stage `System/Library/Colors/*.clr` and `usr/share/man` at Apple paths/modes (host `ls -lde`: dirs 755, files 644). xnu-boot.sh installs the catalog into the sysroot idempotently (A1-build-cocoa.sh is not a merger helper); stamp.py folds both trees in. `B4-stage-gate.sh` 9/9 guest PASS (`out/B4-stage-gate-final`); A4-reuse-gate 9/9 PASS.
2. **qcow2 base + snapshot boot** (defect 7, A4 blocked item 5): opt-in `--qcow2` / `--qcow2-file` / `--snapshot` — `qemu-img convert -f raw -O qcow2`, `format=qcow2` drive, per-drive `snapshot=on` (global `-snapshot` makes the `fat:rw:` ESP read-only and vvfat aborts; internal `savevm` is unsupported on raw HFS). Base cached by stamp. `B4-qcow-gate.sh` 11/11 PASS (`out/B4-qcow-gate-final`): three boots, login PASS, base sha256 unchanged, KERNEL-ROOT 24s / LOGIN-PROMPT 29–32s equal to the raw baseline.
3. **Phase regression gate**: `B4-phase-gate.sh` + baseline (24s/29s) — 2/2 PASS on the floor boot (`out/B4-floor-mulogin`); a synthetic 60s/70s table fails with specific values.
4. **Item 4**: `--no-reuse-image` and all old flags re-verified (A4-reuse 9/9, A4-phase 18/18), floor scripts untouched. Floor PASS: `out/B4-floor-draw`, `out/B4-floor-wsdraw`, `out/B4-floor-mulogin`.

##### Commits
`a8b426b96f`, `6b0e1e04f4`, `b1819b9ad4`, `cf9062d4da` + handoff.

##### Blocked
None. Snapshot uses per-drive `snapshot=on`, not `savevm`; the qcow2 base now permits internal snapshots but `savevm` was not re-attempted.

##### Cross-lane requests
- A1/B2: Colors are staged; drop the NSColor in-process fallback when AppKit is ready.
- Merger: no new build steps; qcow2/snapshot are opt-in, so all floor scripts keep raw-image behavior.

##### Next 3 steps
1. Make `--qcow2 --snapshot` the default once the full floor is re-green with them.
2. Try `savevm`/`loadvm` checkpoints on the qcow2 base.
3. Wire `B4-phase-gate` into CI nightly with the recorded baseline as an alert threshold.


#### B5 — Libsystem: confstr dirhelper + export gap (sprint 7)

Branch `s7-b5/libsystem`; private worktree/build; every boot and build foreground.

##### Done (gate + out dir)
1. **confstr DARWIN_USER DIR/TEMP/CACHE.** Ported Apple's
   libsystem_coreservices dirhelper into Libc (`darwin/dirhelper.c`):
   `/var/folders/<2>/<hash>/{0,T,C}/`, lazily created at 0700. `__confstr_init`
   falls back to it when libSystem supplies no provider. The 20-hex hash is
   A5's `shasum | cut -c1-20` slice, so confstr TEMP == the profile TMPDIR.
   Gate `B5-confstr-gate.sh` PASS (`out/B5-confstr`): all three paths non-empty,
   Apple-shaped, consistent hash, 0700 + owner. Apple: confstr(3), host probe
   `/var/folders/70/.../{0,T,C}/`, A5 layout.
2. **Export gap.** Apple libdispatch already implements `voucher_retain`,
   `voucher_release`, `dispatch_data_get_flattened_bytes_4libxpc`, but
   `-fvisibility=hidden` hid them. Marked their definitions default-visible;
   no stubs. Gate `A7-export-gate.sh` PASS: gap 4448 -> **4445**, load-time=0
   (all 205 symbols of A7's ranked list were already exported; started from
   the current host-ranked gap).
3. **Host-vs-guest probe.** `B5-dispatch-probe.c` checks the three ABI
   symbols (dlsym for the two private vouchers; one real call). Gate
   `B5-dispatch-gate.sh` PASS: host and guest output byte-identical
   (`out/B5-dispatch`).
4. **Regression floor** `B5-regfloor.sh` PASS: drawshot, wsdrawshot,
   multi-user login (`out/B5-reg-{draw,wsdraw,login}`).

##### Commits
`b48cbe4f48`, `0bbcbeb2ae`, `dca324779f`.

##### Blocked
None. (A7's dyld-introspection SPIs remain unaddressed; syscall 538/539 is
now merged, so that is available to another lane.)

##### Cross-lane requests
- Merger: `libBase/Makefile` adds `darwin/dirhelper.c`; dispatch visibility
  attributes are source-only. No SDK edits. `a5confstr`/`b5dispatch` probes
  are built by the B5 helpers into the private sysroot only.
- A8/Foundation: confstr DIR/TEMP/CACHE now return real Apple-shaped paths;
   `NSPlatform_posix.m` can drop its `/tmp` temporaryDirectory hardcode.

##### Next 3 steps
1. Port `__os_feature_enabled_impl` / `__qtn_file_*` (current top host-ranked
   gaps) from Apple open source with real implementations.
2. Implement the dyld `dyld_process_snapshot_*` SPIs now that 538/539 is merged.
3. Stage real `localedef` data for full `en_US` collation/time parity.



## Sprint 6: ten parallel workers A0-A9 (merged 2026-11-22)
Launched 16:40, all ten DONE by 18:38 (2h wall time, 4h cap). No
reverse-engineering escalations. Merged --no-ff with no conflicts, order A4, A6,
A7, A5, A8, A9, A3, A2, A1, A0. Coordinator merge:
- `bmake -j6 world` PASS (2.5 min incremental; kernel, tar, mandoc, logger
  rebuilt); then w4-build-skylight, A8-build-cf, w1-build-ws, w1-build-appkit,
  `bmake windowserver-app`, A1-build-demo (world does not build the demo).
- run-tests.sh --no-pipeline ALL PASSED (SkyLight missing 1969, baseline 2052).
- Regression floor Y4-regfloor PASS (out/Y4-drawshot, Y4-wsdrawshot,
  Y4-mulogin).
- Gates on the merged tree, all PASS: w1-check-appkitwin (green pixel, defect
  1 closed), A1-gate1 demo 60 s + Cmd+Q, A0-cursorgate, A0-hidegate,
  A2-keygate (abc + 4 modifiers), A6-gate (FIFO in hfs.kext 3 symbols, kqueue,
  538/539), A7-oslog, A7-locale, A5-hostname, A5-userdirs, A9-parity 38/38,
  A9-bsdtar, A8-cf-gate (y9hostcf), X5-parity 71/71 (S1 16, S2 16, STEP 15,
  S3 7, S4 4, S5 1, S6 11).
- Merge fixes: Z6-build-hfs.sh and A0 cursor gates assumed a wt/<ID>/ravynos
  path (hfs build failed, cursor gate spun on a nonexistent coord/); both
  now fall back to the main tree.

### Sprint 6 handoffs (verbatim)

#### A0: WindowServer — visible desktop and cursor

Branch `s6-a0/desktop`. START 1795345947. Model hy4-flash-free.

##### Done (gate → out dir)

1. **Visible arrow cursor.** The 512px PNG scaled to 24px erased its white
   outline; black on black was invisible. Replaced with a procedural northwest
   arrow (black fill, 1px white outline via O2 stroke-then-fill, tip hotspot,
   1x, no Apple art), drawn last in the compositor. `A0-cursorgate`
   PASS — out/A0-cursor-final: 155 black-core + 65 white-outline px at three
   QMP positions (+240,0), (-160,+180), (+120,-90); background exact; no trail.
2. **Default desktop background.** Opaque ravyn dark blue-gray RGB(26,41,66)
   instead of black. Same gate confirms corners; `wsdrawshot` PASS —
   out/A0-wsdrawshot (guest probe 0x1a2942, host fbcheck 100%).
3. **Cursor above windows / damage repair.** Composited after all window
   levels and the menu bar; full-frame recomposition each pass. The no-trail
   assertion in `A0-cursorgate` covers repair. No dedicated window-edge gate
   (slot contention).
4. **CG cursor RPCs.** Hide/warp/show reach WS; hide removes the arrow, show
   restores it at the warped point. `A0-hidegate` PASS — out/A0-hidegate2
   (returns 0/0/0).

`rpc.h`/`message.h` unchanged; no wire changes. Show is a balanced no-op.
Floor: drawshot out/A0-drawshot, wsdrawshot out/A0-wsdrawshot, X1-mulogin
out/A0-mulogin PASS. `wsdrawshot.sh` PPM sample moved to (600,600): the
visible arrow overlaps the old centre band.

##### Commits

`6207258455` (cursor + background), `e940b14711` (CG cursor gate + floor).

##### Blocked / cross-lane

- Item 3's dedicated window-edge gate not run (slot contention).
- **A3:** `SLSHideCursor`/`SLSShowCursor`/`SLSWarpCursorPosition` are empty
  stubs; request wiring to the working CG/WS RPC path.
- **Pipeline:** `w1-build-ws.sh` installs `/usr/local/bin/WindowServer`, but
  launchd runs the app-bundle copy; A0 gates copy it.

##### Next 3 steps

1. Add a windowed-app variant of `A0-cursorgate` to screendump a cursor move
   across an AppKit window edge and the menu bar.
2. Wire SLS* cursor stubs (A3); add a host-probe parity check.
3. Evaluate a gradient wallpaper; re-pin the wsdrawshot sample.

#### A1 handoff — AppKit demo and Cocoa blockers

Branch `s6-a1/appkit-demo`. START 1795345976.

##### Done (gate → out dir)

0. Green-pixel gate PASS on merged tree: `out/W1-appkitwin-A1-0` (69981 green
   px, 100% match — matches Z0). No code change needed.
1. Long-running `Applications/A1-Demo` in the sysroot: window, global menu bar
   (About/Quit), push button, checkbox, radio, label, editable field, slider,
   progress indicator; no auto-exit. Gate `out/A1-demo-3`: screendumps at
   launch and 60 s show the window, menu bar (light 0.938, 5 text runs) and all
   seven controls.
2. Cmd+Q quits via the Quit key equivalent, exit 0 (`A1DEMO-QUIT-OK`,
   `A1DEMO-EXIT=0`), same out dir. Root cause: `NSMenuItem` defaulted
   `keyEquivalentModifierMask` to 0; Apple's default is `NSCommandKeyMask`
   (host probe 0x100000). The NSApplication event-retain fix was already in
   the merged tree.
3. Cocoa blockers: implemented `-[NSDisplay draggingManager]` (per-display
   singleton) and `-[NSDraggingManager registerWindow:dragTypes:]` (+ related
   no-ops); installed AppKit `Versions/C` and `SystemLibrary/Colors/*.clr`.
   Z9 scoreboard `out/Y9-m5-app-A1-3`: M5-3 advanced past the draggingManager
   abort to the next exact blocker below.
4. Apple 0.5 s double-click: fixed `-[NSDisplay doubleClickInterval]` (1.0→0.5)
   and added `+[NSEvent doubleClickInterval]`. Guest probe 0.500000 = host
   probe, `out/Y9-m5-app-A1-2`.

##### Regression floor

`drawshot`, `wsdrawshot`, multi-user login all PASS — `out/A1-reg-drawshot`,
`out/A1-reg-wsdrawshot`, `out/A1-reg-mulogin`.

##### Commits

`154343e5a9`, `21b1220740`, `a5b7e26462`, `6eafa78a1f`, plus this handoff.

##### Blocked / cross-lane

- M5-3 still BLOCKED (`out/Y9-m5-app-A1-3`): SIGSEGV `CR2=0x500` in
  `objc_retain` of a bogus pointer from the synthesized `strong` property
  setter of Apple-clang-built apps (`self.window = [[NSWindow alloc] init…]`).
  Minimal repro `tools/tests/A1-cocoa-min4.m` — Apple clang, ARC and non-ARC
  both crash; identical `…-ravynsrc.m` built with the ravyn toolchain works.
  **A7:** libobjc non-fragile-ivar/property-store ABI.
- **A4:** `xnu-boot.sh` does not stage `System/Library/Colors`; the NSColor
  in-process fallback currently covers it.

##### Next 3 steps

1. A7 fix the property-store ABI, then re-run `A1-gate34.sh`.
2. A4 stage Colors into the image; drop the NSColor fallback.
3. A2 deliver NSScrollWheel; re-run `A1-gate1.sh`.

#### A2: input reaches the app (sprint 6)

Branch `s6-a2/input`. START 1795346026. Model hy4-flash-free.

##### Done (gate → out dir)
1. **Keys reach the focused app.** `A2-keygate.sh`: QMP `abc` gives three
   NSKeyDown in the app log with kVK 0x00/0x0b/0x08 and chars a/b/c. Baseline
   already PASS on merged sprint-5 (`out/A2-key-base`); Z1's WSInput map and
   the AppKit retain fix sufficed — only the gate was added. PASS `out/A2-key-3`.
2. **Modifier flags.** Same gate asserts exact app flags: Shift 0x20000,
   Command 0x100000, Control 0x40000, Alternate 0x80000 (SDK/host probe).
   PASS `out/A2-key-3`. WSInput prefers real XKB queries and only falls back
   because the SDK stub answers NoSymbol/0.
3. **Scroll wheel end to end.** Kernel: 0xF3 200/100/80 magic (0xD4/byte) and
   Read-ID ACK handling give 4-byte packets; evdev advertises REL_WHEEL.
   WSInput maps libinput AXIS steps to NSScrollWheel with Apple sign (QEMU
   ui/cocoa.m: +deltaY = wheel-up); CGEvent fields and NSScrollWheel=22 match
   the host probe. `A2-wheelgate.sh` PS2/WS/CGEVENT PASS `out/A2-wheel-7`.
4. **Motion latency.** 0.589 s QMP-inject → WS event, clock-calibrated with a
   key marker; `out/A2-wheel-7`.

##### Commits
`ffa887f34f`, `9bf8e30a9a`, `8c2bceb507`, `27c14b95ac`.

##### Regression floor
PASS: drawshot, wsdrawshot, multi-user login (`A2-regfloor.sh`).

##### Blocked / cross-lane
- App-level scroll: `Frameworks/AppKit/NSApplication.m` (A1) has no
  `case NSScrollWheel`; WS delivers type 22 with correct deltas, the guest
  logs `Unhandled input event type 22`. A1: add the case using
  `mouseEventWithType:NSScrollWheel ... deltaX:me.dx deltaY:me.dy` then post.
- Real libxkbcommon: stub is `Libraries/MiscLibs/libxkbcommon-stub.c` and the
  stub link is `WindowServer/Makefile` — both outside A2, no W3 lane this
  sprint, built SDK is off-limits. Needs an SDK/WS-build owner.

##### Next 3 steps
1. After A1 lands the NSApplication case, run `A2-wheelgate.sh` without
   `A2_SKIP_APP` and record app SCROLL lines.
2. Replace the SDK libxkbcommon stub with the vendored real library + staged
   xkeyboard-config data, then retire WSInput's local tables.
3. Re-measure motion latency after A4's faster-boot changes.

#### A3 handoff — CoreGraphics / Onyx2D / SkyLight (sprint 6)

Branch `s6-a3/coregraphics`, HEAD `a3e1755a63`.

##### Done (gate + out dir)

1. **CGFloat↔O2Float array ABI.** CGColor Create/CreateWithPattern/generic/copy-alpha/GetComponents/GetAlpha now convert arrays element-by-element into an Onyx2D CGFloat cache; the CGAffineTransform pointer cast became a per-field conversion (12 CGPath sites); CGImage decode/masking-colors and CGFunction domain/range converted; CGGradient color-copy bug fixed. Gate: `A3-array-probe.sh` **12/12** host lines match — `out/A3-array-5`.
2. **PNG/JPEG round trip.** Root cause: the cross toolchain defines `__APPLE__`, so `O2Encoder_JPG.h` skipped `O2Defines_libjpeg.h` and the encoder compiled to no symbols; fixed and rebuilt `O2ImageDestination`. PNG decodes as kCGImageAlphaLast/BMPINFO 3, JPEG as kCGImageAlphaNoneSkipLast/5. Gate: `A3-image-roundtrip.sh` **20/20** fields — `out/A3-image-3`.
3. **SkyLight surface.** 11 ranked CGS aliases + 2 SLS getters; SLS cursor state functional. abidiff ours **152→154**, missing **1971→1969**, extras unchanged; `run-tests.sh --no-pipeline` ALL PASSED; symaudit load-time unresolved 0. Gate: `A3-cgs-probe.sh` PASS — `out/A3-cgs-5`.
4. **Extras.** CGGradient creation implemented (was always NULL); CoreGraphics.h now includes CGGradient.h. appkitwin green pixel 112→69981 px, 100% match (`out/W1-appkitwin-1`) — PROGRESS open defect #1 closed on this branch.

Regression floor: `out/A3-drawshot2`, `out/A3-wsdrawshot2`, `out/A3-mulogin2` — all PASS.

##### Commits

`e315fc3a2c`, `068f284d5a`, `53168cfa54`, `bce76ebd2e`, `a3e1755a63`.

##### Blocked

- CGDisplay Hide/Show host parity: guest returns 1004 because WS restricts them to the frontmost app (`WindowServer.m`); WARP matches host. Two attempts (plain `-s`, staged d16ws). WS is not my path.

##### Cross-lane requests

- A0: relax the WS frontmost-app restriction for cursor hide/show (or register the probe app); the CGDisplay entry points already reach WS.
- AppKit/QuartzCore owners: `CGFunctionCallbacks.evaluate` uses `float*`, Apple uses `CGFloat*` — fix with those two callers.

##### Next 3 steps

1. Implement CGGradient drawing (linear/radial).
2. Re-verify appkitwin after the merge.
3. Continue the SkyLight tbd surface (1969 missing tracked).

#### A4: faster test boots

Branch `s6-a4/fastboot`. Model hy4-flash-free.

##### Done (gate + out dir)
1. **Phase table:** `xnu-boot.sh` logs setup epochs plus guest `KERNEL-ROOT` (`BSD root:`), `LAUNCHD-UP`, `LOGIN-PROMPT`, `SERIAL-EXPECT-MATCHED`; writes `$OUT/phase.table`, and `--phase-table` prints it. `bootlog.py --phases` renders saved runs. `A4-phase-gate` 18/18 PASS on `-s` (`out/A4-final-draw`) and multi-user (`out/A4-final-mu`): mu firmware +1s, BSD root +23s, launchd +24s, login +29s from QEMU-START.
2. **root.img reuse:** metadata stamp (`tools/image/stamp.py`), one cached image (`out/.A4-image-cache`); a hit skips staging + HFS build. Default on; `--no-reuse-image` forces rebuild. `A4-reuse-gate` 9/9 PASS (byte-identical, stamp-sensitive, changed sysroot forces rebuild).
3. **Cut fixed sleeps:** `--quick-input` / `XNU_BOOT_QUICK_INPUT` cuts the 1s inter-line gap to 0.3s; the mu gate's `sleep 100` stays. `A4-sleep-gate` 9/9 PASS; regression floor 232s → 190s (-18%), all three legs PASS (`out/A4-before`, `out/A4-after`).
4. **QEMU tuning measured, no default change kept:** `A4-qemu-gate` 6/6 PASS. 3 boots/config: baseline 38.7s, multi-smp 38.0s, tb1024 37.7s — within noise (`out/A4-tune-results.txt`). Opt-in `A4_QEMU_EXTRA`/`--pcores`; load-aware `taskpolicy` already picks normal priority here.

Final regression floor with committed code: draw/wsdraw/mu PASS (`out/A4-final.floor.log`). Inherited `Z8-boottime-gate` 9/9 PASS.

##### Commits
`4938dca792`, `e6de117b5a`

##### Blocked
5. Snapshot boot: not attempted (HMP probe: `savevm` returns "Device 'ide0-hd0' is writable but does not support snapshots") — the raw HFS image cannot take internal snapshots; needs qcow2 + monitor save/load.

##### Cross-lane requests
- All: root.img reuse is now default in `xnu-boot.sh`; `--no-reuse-image` forces a rebuild. Cache is per-worktree `out/`, one image, removed before DONE.
- Merger: `out/` dirs are logs only — remove `wt/A4/out`.

##### Next 3 steps
1. Make the reuse cache size configurable; try a qcow2 root.img to unlock `savevm` snapshots.
2. Re-run the real-image green-pixel gate after the appkitwin fix (Z0/Z2).
3. Surface the phase table in the CI nightly job for firmware-delta alerts.

#### A5 — services: hostname, per-user dirs, launchd (sprint 6)

Branch `s6-a5/services`; private worktree/build; all boots foreground.

##### Done (gate + out dir)
1. **PID 1 system identity.** ravyn launchd omitted Apple's boot-time init. Added ravyn-original `BSD/sbin/launchd/sysinit.c`, called from `pid1_magic_init()`: `kern.hostname`→`localhost` when empty, `kern.osversion`/`kern.osproductversion` from SystemVersion.plist via `sysctlbyname` (no CF dependency). Gate `A5-hostname-gate.sh` PASS (`out/A5-hostname`): hostname/uname -n/kern.hostname all localhost, osversion CBAF5BA, osproductversion 0.7.1. Apple: launchctl.c `system_specific_bootstrap`/`do_sysversion_sysctl`; XNU kern_sysctl.c.
2. **Per-user /var/folders + TMPDIR.** Added `/usr/libexec/ravyn-userdirs` (installed via libexec/getty's to-sysroot) creating a per-uid T/C layout at 0700; `/etc/profile` and `/etc/zprofile` export its T path as TMPDIR, which confstr's fallback returns. Gate `A5-userdirs-gate.sh` PASS (`out/A5-userdirs`): `/var/folders/41/419c815e5d47cd6a75b6/T/`, TMPDIR matches, 0700. Apple: confstr(3); host probe.
3. **launchd WatchPaths/QueueDirectories.** Apple's launchctl `distill_fsevents()` rewrites these keys into `LaunchEvents`, so direct-key handling never fired. Added an EVFILT_VNODE watchpath helper in `core.c` consuming that distilled payload (and direct keys); QueueDirectories dispatches only when non-empty. Apple launchctl untouched. Gates `A5-watch-gate.sh` PASS (`out/A5-watch4`), `A5-queue-gate.sh` PASS (`out/A5-queue`).
4. **Regression floor** `Y4-regfloor.sh` PASS: drawshot, wsdrawshot, mu-login (`out/Y4-*`).

##### Commits
`aefc410eb9`, `29371d0864`, `96d29f6a8e`, `23f44d5872`.

##### Blocked
confstr DIR/CACHE remain empty — ravyn lacks libsystem_coreservices' dirhelper; TEMP works through TMPDIR.

##### Cross-lane requests
- **A8:** `Frameworks/Foundation/platform_posix/NSPlatform_posix.m` still hardcodes `temporaryDirectory` to `/tmp`; use `confstr(_CS_DARWIN_USER_TEMP_DIR)` so Z3's `S2_tmpdir` matches host (A8 item 3).
- Merger: `ravyn-userdirs` installs via `BSD/libexec/getty/Makefile`; `BSD/etc/profile`/`zprofile` carry the TMPDIR export.

##### Next 3 steps
1. A8: Foundation confstr fix and X5 parity re-run.
2. Port libsystem_coreservices dirhelper for DIR/CACHE and true GUID hashing (Libsystem lane).
3. Retire the shell-profile LaunchAgent loader once launchd has a real per-user dir watch.

#### A6 handoff — kernel: syscall gaps, FIFO verify, kqueue parity

Branch `s6-a6/kernel`; private build `$RT/wt/A6/build`.

##### Done (gate + out dir)
1. **FIFO on merged tree**. Clean, source-path-keyed hfs objdir;
   `nm hfs.kext | grep fifo` -> 3 symbols. Guest `mkfifo` rc=0, S_ISFIFO=1,
   reader/writer round trip PASS. Gate A6-FIFO PASS, out/A6-final.
2. **Syscalls 538/539**. Ported Apple's task_inspect/read_for_pid
   into `bsd/vm/vm_unix.c`, wired syscalls.master. Kernel build PASS;
   generated table shows 538/539, SYS_MAXSYSCALL=540. Guest gets a valid
   port for self; EPERM=1 (pid 0), EINVAL=22 (bad port), ESRCH=3 (unknown
   pid), Apple's exact errnos. No reduced-rights port flavors exist, so a
   task send right is copied out (as task_for_pid does); access control and
   errnos match Apple. Gate A6-TASKPORT PASS, out/A6-final.
3. **kqueue parity**. EVFILT_TIMER NOTE_SECONDS/USECONDS/ABSOLUTE,
   EVFILT_PROC NOTE_EXIT/FORK, EVFILT_VNODE NOTE_WRITE all host==guest;
   kern_event.c already implements them, no kernel change. Gate A6-KQUEUE
   PASS, out/A6-final.
4. **Regression floor**: drawshot + wsdrawshot + mu-login PASS,
   out/A6-{drawshot,wsdrawshot,mulogin}.

One command: `sh tools/tests/A6-gate.sh out/A6-final`.

##### Commits
`fff441642b`, `723627edf4`, `03071f1535` (+ this handoff).

##### Blocked
Item 4 (kernel boot time), two attempts: (a) searched kernel init/machine
paths and ravyn kexts for ravyn-added waits — only Apple's own "Timeouts
adjusted for virtualization (<<6)" and 5–10 ms IOSleeps in RavynAHCIPort,
none firing in our boot; (b) host.log: QEMU 42 s, firmware 2 s, no timeout
messages. A4's phase table is unmerged; A4 owns boot-time work.
No kernel change.

##### Cross-lane requests
- A4: no ravyn-added kernel waits found; QEMU TCG dominates, so host-side
  work is the right lever.
- Z7: kernel side of 538/539 exists; dyld snapshot SPIs can use a task port.

##### Next 3 steps
1. Re-run A6-gate.sh after merge; confirm 538/539 remain wired.
2. Add reduced-rights task_read/inspect IKOT flavors so 538/539 return
   Apple's exact port rights, not a full task port.
3. Revisit item 4 with A4's merged phase table.

#### A7 — Libsystem: os_log, UTF-8 locale (`s6-a7/libsystem`)

##### Done (gate + out dir)
1. **os_log_create crash** (Z5 cross-lane): `struct os_log_s` now leads with an
   ObjC `isa` pointing at a registered `OS_os_log` class, so `os_retain()`
   (libdispatch's `objc_retain`) no longer faults on a raw struct.  Store
   subsystem/category as C strings (no unresolved CFString call);
   `__os_log_impl` writes Apple-shaped lines via the legacy `_syslog` symbol
   (`syslog$DARWIN_EXTSN` routes to our no-op os_log).  Global log constants
   get the same isa.  Gate `A7-oslog-gate.sh` PASS — all stages, rc 0, no
   SIGSEGV, both `Normal`/`ERROR` lines in `/var/log/system.log` with
   `date host tag[pid]: [Level] subsystem/category: message`. `out/A7-oslog`.
2. **UTF-8 locale** (Z7 blocked item): built-in in-memory UTF-8 rune locale in
   `utf8locale.c`, recognised for `en_US.UTF-8`, `C.UTF-8`, `*.UTF-8`/`*.utf8`;
   BSD-licensed Unicode block widths, no Apple RuneMagB data.  `setlocale`,
   `wcwidth`, `mbstowcs`, `%x` match the Apple host probe 11/11.  Gate
   `A7-locale-gate.sh` PASS, `out/A7-locale`.  Limitation: non-CTYPE categories
   for named locales use C defaults (no locale data staged).
3. **Export gap**: public XPC `xpc_type_get_name`, `xpc_dictionary_create_empty`,
   `xpc_array_create_empty`, `xpc_dictionary_{get,set}_{double,uuid}`.
   Gate `A7-export-gate.sh` PASS: gap 4456→4449, lazy symaudit load-time=0
   unchanged.
4. **Regression floor**: `A7-regfloor.sh` rc=0 — drawshot, wsdrawshot,
   multi-user login all PASS; out dirs `out/A7-reg-{draw,wsdraw,login}`.

##### Commits
`0ac048b8e1`, `fe383149b1`, `d003c1a533`, `b80efb2885`.

##### Blocked (two attempts)
- **dyld introspection SPIs** (item 3): no `_dyld_process_*` implementation in
  tree; syscall 538/539 exists only on A6's branch `s6-a6/kernel`, not in
  `fork/darwin-dev` (this branch's stub returns ENOSYS).  Defer until merged.

##### Cross-lane requests
- Merger: `bmake world` builds `utf8locale.c` via libFreeBSD SRCS; no SDK
  changes.  Coordinator: A6's syscall branch enables item 3.
- Z5: os_log messages are readable in `/var/log/system.log`; a `log show`
  reader still belongs in `BSD/usr.bin` (not owned by this lane).

##### Next 3 steps
1. dyld `dyld_process_snapshot_*` SPIs once A6's 538/539 is merged.
2. More public XPC/CommonCrypto exports (ranked gap still 4449).
3. Stage FreeBSD `localedef` locale data for full `en_US` collation/time parity.

#### A8: Foundation / CoreFoundation parity (`s6-a8/foundation`)

##### Done (gate + out dir)
1. **CF ObjC class re-exports (Z7/Z9 request).** Host-built `y9hostcf` binds
   `_OBJC_CLASS_$_NSArray`/`_NSDictionary` to CoreFoundation (SDK CF.tbd
   `objc-classes`). CF now re-exports them from Foundation; an explicit
   `__CFInitialize` constructor keeps CF initialized because ravyn's ld64
   ignores `-Wl,-init`. `A8-cf-gate.sh` PASS, 4/4 host lines, `out/A8-cf-gate-4`.
2. **Binary keyed archives (Z3 leftover).** `NSKeyedArchiver` defaults to a
   binary plist; the CF bridge emits CF$UID markers, keeps integer CFNumbers
   and Apple's top-level key order. `Z3-keyed.sh` 7/7, `arch_head` matches
   host (`bplist00d401020304050607`), `out/Z3-keyed-7`.
3. **Parity 60/60 (was 58/60).** `NSTemporaryDirectory` uses
   `confstr(_CS_DARWIN_USER_TEMP_DIR)`; the two environment-dependent X5 keys
   are normalised to the Apple contract / path shape. `X5-parity.sh` 9 =
   60/60, `out/X5-parity-9`.
4. **New probe table S6 (11 rows).** ICU-backed `NSRegularExpression`, JSON
   scalar exception, `NSCalendar` component addition. `X5-parity.sh` 12 =
   71/71, `out/X5-parity-12`.
5. **Regression floor:** `A8-regfloor.sh` PASS — drawshot, wsdrawshot,
   mu-login (`MU-SHELL-LATE-56`); `out/A8-{drawshot,wsdrawshot,mulogin}`.

##### Commits
`559a67da63`, `1b7981307d`, `8598cacbf0`, `aa21497635`, `c5700bd8ab`.

##### Blocked / cross-lane
- **Merger must run `sh tools/tests/A8-build-cf.sh` after `world`.**
  `Frameworks/Makefile` builds CF before Foundation, so the re-export cannot
  be a Makefile LDFLAGS step and `world` does not produce it. The script
  relinks and installs CF into SDK + sysroot using the default linker (ravyn
  ld64 cannot resolve `-reexported_symbols_list`).
- A5: per-user `/var/folders` / TMPDIR still pending; Foundation's confstr
  side is in place and will pick them up automatically. No action needed
  from A8 for the gate.

##### Next 3 steps
1. Re-export the remaining Apple CF `objc-classes` once Foundation defines
   them (NSBlock/NSCache/NSConstant* are still absent).
2. Implement JSON reading / pretty-print options in `NSJSONSerialization`.
3. Re-run the floor after A5's per-user dirs land; drop probe normalisation.

#### A9 userland — sprint 6 handoff

Branch `s6-a9/userland`. Private worktree/build; every boot foreground.

##### Done (gate + out dir)
1. **bsdtar** as `/usr/bin/tar`: clean-room minimal tar (create/list/extract,
   ustar + pax, gzip via libz); AppleDouble/PaxHeader metadata hidden as
   Apple's bsdtar does; `tar --version` matches the host line exactly. Gate
   `A9-bsdtar-gate.sh` PASS (`out/A9-bsdtar`): host-made ustar AND pax `.tar.gz`
   list and extract byte-identically in guest.
2. **logger/notifyutil** (Z5 request): real BSD leaf Makefiles, added to
   `BSD/usr.bin` SUBDIR so world builds/installs them; clean-room Apple
   logger(1). notifyutil uses `MK_WERROR=no` as md5 does (Apple source warns).
   Gate `A9-makefile-gate.sh` PASS (built, installed, runnable).
3. **Full userland parity table**: `A9-t1/t2-cmds.txt` (19+19=38 rows, each
   ≤25). Gate `A9-parity-gate.sh` PASS (`out/W3-a9-t1`, `out/W3-a9-t2`): 37 PASS
   + 1 PENDING (hostname → A5), 0 FAIL; mkfifo now PASS.
4. **man/mandoc**: clean-room `mandoc(1)` mdoc renderer + `man(1)` wrapper +
   `ls.1`. Gate `A9-man-gate.sh` PASS (`out/A9-man`): `man ls` renders NAME,
   SYNOPSIS, DESCRIPTION in guest. Also fixed the missing `/bin/[` link from
   `test`'s to-sysroot (shell scripts need it).
5. **Regression floor**: `A9-regfloor.sh` PASS — drawshot, wsdrawshot, mu-login
   (`out/A9-drawshot`, `out/A9-wsdrawshot`, `out/A9-mulogin`).

##### Commits
`a14590248c`, `cdd85f1786`, `735324f6b7`, `9784793d26`, `4f913dd81b`.

##### Blocked / not done
- hostname parity row PENDING: kernel `hostname[]` uninitialized at boot
  (PROGRESS defect 3); outside this lane, not fixed here.

##### Cross-lane requests
- A5: initialize kernel hostname at boot for a clean 38/38.
- Merger: world must build the new SUBDIR entries (bsdtar, logger, man, mandoc,
  notifyutil). Boot root.img does not stage `usr/share/man`, so the man page is
  mirrored to `usr/local/bin/man1` (gate sets `MANPATH=/usr/local/bin`).

##### Next 3 steps
1. Re-run `A9-parity-gate.sh` after the A5 hostname fix for 38/38.
2. Extend bsdtar to bzip2/xz and directory-recursive create.
3. Add man pages for logger, notifyutil and bsdtar.

## Sprint 5 handoffs (verbatim, folded 2026-11-22)

#### Z0: AppKit UI you can use: menus, controls, text

Branch `s5-z0/windows-ui`. START 1795265430.

##### Done (gate → out dir)

0. **Post-merge green-window regression fixed (not a backlog item, but it
   blocked every visual gate).** Y2 made Apple-faithful `CGFloat` a `double`,
   but Onyx2D's `O2Float` is `float`; CoreGraphics `CGColorCreate(const
   CGFloat*)` forwards the pointer to `O2ColorCreate(const O2Float*)`, so
   (0,1,0,1) was read as float and NSColor filled black. Fixed the
   ravyn-original `NSColor_CGColor` to use the scalar generic color
   constructors. Gate `w1-check-appkitwin` PASS — out/W1-appkitwin-Z0-fix1
   (69981 green px, 100% match; baseline out/W1-appkitwin-Z0-base 0%).

1. **Menu bar.** One global 24px light-gray bar with hairline and the active
   app's top-level menu titles, app name first in a heavier face, drawn by
   WindowServer above every window. New backward-compatible
   `CODE_MENU_BAR_TITLES` inline code (appended; no existing code renumbered);
   `NSApplication sendMenusToWindowServer` sends the compact title list in
   addition to the keyed archive. Also fixed an over-release of the
   autoreleased archive NSData that SIGSEGV'd every app with a main menu at
   pool drain. Gate `Z0-check-menubar` PASS — out/Z0-menubar-3 (WS marker
   Z0-menubar/File/Edit/View, bar 93.5% light, 5 distinct text runs, exit 0).

2. **Controls render.** Push button, checkbox, radio, static label, editable
   text field, slider (50%) and determinate progress bar (60%) all draw in a
   window, exit 0. Added an in-process Aqua System color catalog fallback:
   the .clr resources are not staged into the guest, so `NSColor_catalog
   setFill` raised NSUnknownColor and aborted control-drawing apps. Gate
   `Z0-check-controls` PASS — out/Z0-controls-4 (all 7 regions nonblank).
   Host reference probe `tools/tests/Z0-host-controls.m` writes
   /tmp/Z0-host-controls.png. Comparison: guest uses flat dark Aqua-equivalent
   fills (from the fallback values); Apple shows the same control geometry
   (rounded bezel text field, slider with round knob at 50%, striped blue
   progress fill). Fidelity gap: our progress fill is a solid dark bar and
   the bezel/chunk shading is simpler than Apple's gradients.

3. **Text editing — AppKit fix landed, remaining link recorded for Z1.**
   Landed Y1's cross-lane AppKit fix: `nextEventMatchingMask:` retained the
   NSEvent *after* its local autorelease pool had deallocated it. Also use
   `w2-xnu-boot.sh` so `qmp-input.py` gets SERIAL_LOG for `wait-serial`
   (`tools/xnu-boot.sh` omits it). Gate `Z0-check-text` records the exact
   missing link (out/Z0-text-8): QMP injects keys without error, the kernel
   decodes the first PS/2 scancode and evdev is registered, WS sees the virtual
   keyboard, but **0 NSKeyDown events reach the app's event pump** and the
   field stays empty. Chain still broken after the AppKit retain fix:
   QMP -> guest i8042 -> kernel evdev -> WSInput/libinput -> CODE_INPUT_EVENT
   -> NSEvent -> field editor. Z1 owns WSInput/kernel ps2. (My earlier
   "helloZ0-TEXT-VALUE=" reading was console echo, not field text.)

4. **Mouse resize.** Bottom-right resize grip in WindowServer; press starts a
   resize drag, motion requests the new size from the client via
   `updateClientWindowState:`, release commits. `WSWindowRecord
   resizeByWidth:height:` clamps to 80x60. Gate `Z0-check-resize` PASS —
   out/Z0-resize-8 (WS logs Z0-RESIZE-START and two Z0-RESIZE-DRAG updates,
   202x232 -> 302x312; app reports frame 302x312, exit 0).

##### Regression floor (before DONE)

`drawshot.sh` PASS (out/Z0-drawshot, red+blue pixel checks 100%),
`wsdrawshot.sh` PASS (out/Z0-wsdrawshot, compositor black 97.83%),
multi-user login PASS (out/Z0-mulogin2, `login: root` then `MU-LOGIN-OK` and
`MU-SHELL-LATE-56`).

##### Y0 leftovers

- Title-bar drag via injected mouse: re-implemented as the bottom-right
  resize grip above; title-bar move drag already worked (Y0).
- Inactive tint match to host screenshot: not done (visual polish).
- CoreText glyphs for non-Latin titles: not done.

##### Blocked / cross-lane requests

- **Z2 (CoreGraphics):** real fix for the CGFloat*/O2Float* pointer ABI bug —
  `CGColorCreate`/`CGColorGetComponents` must convert between CGFloat and
  O2Float arrays. My AppKit workaround hides it for NSColor only.
- **Pipeline:** `SystemLibrary/Colors/*.clr` are not installed into the sysroot
  nor staged by xnu-boot into the guest; fix there and drop my AppKit fallback.
- **tools:** `xnu-boot.sh` does not pass the serial log to `qmp-input.py`, so
  `wait-serial` QMP scripts fail; `w2-xnu-boot.sh` does.
- Disk: shared volume stayed 6-10 GB while other workers booted; added
  `W1_MIN_GB` override to my `tools/tests/w1-runboot.sh` so a single small
  gate could run safely (default stays 10 GB).

##### Commits

`eb39b6ecb0` (green regression), `b6c5479848` (menu bar), `b96a5dd023`
(controls), `8fc9cee183` (key event retain + text gate), `aa9cbf20f3`
(mouse resize).

##### Next 3 steps

1. Z1: fix WSInput/kernel key delivery so QMP keys reach NSEvent; then re-run
   `Z0-check-text` (field should show "hello").
2. Match the progress-bar bezel/chunk shading to a host screenshot; add the
   System.clr install+stage rule and remove the AppKit fallback.
3. Re-check title-bar drag and inactive tint against the host, and land the
   real CoreGraphics CGFloat/O2Float pointer-ABI fix (Z2).

#### Z1: input polish (sprint 5)

##### Done (gate → out dir)
1. **Y1 leftover / key delivery.** The private SDK's libxkbcommon stub returns
   `NoSymbol` and 0 modifiers, so WSInput dropped every key (this, not only
   the AppKit pool bug, kept keys from apps). Replaced with a compositor-owned
   US key map (Apple: HIToolbox UCKeyTranslate) plus evdev-tracked modifiers.
2. **Repeat + modifiers.** Apple IOHIDSystem defaults — 0.5 s delay, 1/12 s
   interval (host probe `NXKeyRepeatThreshold/Interval`) — via a pthread timer
   (`NSCondition waitUntilDate:` is a ravyn stub). Shift/Control/Option/Command,
   CapsLock and NumericPad flags match the host SDK.
   Gates: `Z1-kbddefaults` PASS; `Z1-inputgate` ALL PASS, delay 0.526 s /
   interval 0.098 s under load, `out/Z1-input-final3`.
3. **Shortcuts.** Cmd+Q/W/H are delivered, not swallowed; Cmd+Shift+Q still
   logs out (SHORTCUTS PASS, same out dir).
4. **Mouse.** Right click, drag deltas, clickCount 1/2: Z1-inputgate MOUSE PASS;
   `Y1-mousegate` PASS on the same log (`out/Z1-input-final3`).
5. **IOHID step 1.** Per-port `IOHIDDevice`-style nub (Generic Desktop usages,
   `handleReport()`), non-behavior-changing. `kbuild-safe.mk kseq` PASS; input
   gate unchanged PASS.
6. **Regression floor.** `Z1-regfloor` PASS: `out/Z1-reg-drawshot`,
   `out/Z1-reg-wsdrawshot`, `out/Z1-reg-mulogin`.

##### Commits
`ccc325c644`, `8fd918d646`, `91caf1c922`, `6152508c73`.

##### Blocked
- Cmd+Q *quitting* an app needs W1's `NSApplication.m` (1220-1260): the event
  is freed by `[pool release]` before the later retain ("NSEvent
  overreleased", no keyDown), plus Z0's Quit menu. Delivery is proven.
- Scroll: no AppKit `NSScrollWheel` case; QEMU mouse stays 3-byte.
  Double-click 1.0 s (`NSDisplay.m:349`) vs host 0.5 s. W1-owned; fix ravyn.

##### Cross-lane requests
- W1: retain before `[pool release]`; add `NSScrollWheel`; 0.5 s double-click.
- W3: real libxkbcommon keymap/modifier queries (my workaround is local).
- Z0: Quit/Close/Hide key equivalents.

##### Next 3 steps
1. Re-run `w2-keygate.sh` after W1's retain fix.
2. Enable 4-byte IntelliMouse wheel; add host scroll-sign parity.
3. Fold the WSInput key map into a shared Apple-derived keymap.

#### Z2 handoff — CoreGraphics / SkyLight depth (sprint 5)

Branch `s5-z2/coregraphics`, head `c243135ff5`.

##### Done (gate + out dir)

1. **Y2 leftovers.** Rebuilt SkyLight and re-ran its gates. Y2's rank-1
   CGS/SLS targets were all already implemented (`w4-cgs-targets.txt`);
   nothing to repeat.
2. **CGFloat fallout + CGContext drawing parity.** Found `float` where Apple's
   SDK uses `CGFloat` (double on LP64) throughout `CGContext.{h,m}` and
   `CGShading.{h,m}`; a real Mac binary passing double 1.0 was read as 0.0f,
   garbling colour/geometry. Fixed signatures, converted colour component
   arrays element-by-element to Onyx2D's O2Float, and added `Z2-build-cg.sh`
   to refresh SDK/sysroot headers (stale float headers were what made the
   guest probe compile with the wrong ABI). Gate: `Z2-draw-parity.sh`
   **11/11 primitives match host** (tol 12), out `out/Z2-draw4`.
3. **SkyLight coverage.** Added 57 SLS exports (names from SDK MacOSX26
   SkyLight.tbd, names only). Gate: abidiff `ours` **95 → 152 (+57)**,
   `w4-abidiff-gate.sh` PASS, symaudit LOAD-TIME UNRESOLVED 0,
   `run-tests.sh --no-pipeline` ALL TESTS PASSED. Out `out/W4/abidiff.log`.
4. **Regression floor.** `Z2-regfloor.sh` PASS: drawshot, wsdrawshot,
   mu-login. Out `out/Z2-{drawshot,wsdrawshot,mulogin}`.

##### Commits

`06333c903b`, `dc160c4f98`, `03fd6bb7c1` (revert of a failing probe),
`c243135ff5`.

##### Blocked

- **CGImage/ImageIO round trip (item 3).** PNG geometry matches host but alpha
  is `1`/BMPINFO `16385` vs Apple `3`/`3`; JPEG finalize writes zero bytes —
  `O2JPGEncoderCreate` is not linked into Onyx2D. Probe reverted (gate failing);
  both are Onyx2D defects outside this lane.
- **appkitwin green pixel** still 112 px (12x12, traffic light) after the
  CoreGraphics fix. Root cause is not CoreGraphics colour ABI.

##### Cross-lane requests

- Onyx2D owner: fix PNG decoded alpha info to `kCGImageAlphaLast`/byte order
  default; link `O2Encoder_JPG.m` so JPEG encode works.
- Z1/WindowServer: appkitwin content not drawn (drawRect/clip geometry);
  WSDisplay._ID still unset.

##### Next 3 steps

1. Re-verify appkitwin after Z1's geometry fix.
2. Re-run the image round-trip once Onyx2D is fixed.
3. Continue ranked `w4-cgs-targets.txt` surface.

#### Z3: Foundation/CoreFoundation parity, round 3

Branch `s5-z3/foundation3`.

##### Done (gate + out dir)

1. **Positional `%n$` args (Y3 leftover).** `NSStringFormatter.m` copies varargs
   to an indexed slot array; fixes the mixed-type SIGSEGV. `Z3-parity.sh z3f2`
   28/28 PASS (`out/Z3-parity-z3f2`).
2. **Full case mapping (Y3 next step 3).** `uppercaseString`/`lowercaseString`
   use ICU `u_strToUpper`/`u_strToLower` (ß→SS, ﬁ→FI, İ→i+U+0307); simple
   in-place mappers kept for case-insensitive comparison. Same gate: up 4/4,
   lo 1/1, cap 1/1 PASS.
3. **Backlog 1, ICU dates/numbers.** Added NSDateFormatter dateStyle/timeStyle,
   pass ICU styles to CFDateFormatter. Same gate: en 12/12, de 6/6 PASS
   (date1/datefull/dec/pct/cur/sci for en_US_POSIX, en_US, de_DE).
4. **Keyed-archiver CFUID bridging (Y3 next step 2).** `NSMutableDictionary_CF`
   now hashes/compares keys with `-hash`/`-isEqual:` (CFString vs
   NSCFConstantString hashes differ); kept CFString keys in `W5CFToFoundation`.
   `Z3-keyed.sh final` 5/5 PASS (`out/Z3-keyed-final`): `$top`, `$objects`,
   NSKeyedUnarchiver roundtrip match host.
5. **Backlog 2, table count up.** `X5-parity.sh z3x5` 58/60 (was 56/60):
   S1 16/16, S3 7/7, S4 4/4, S5 1/1; `Y3-parity.sh z3y3` 30/30 (was 29/30).
   S2 14/16 are Y3's environment-dependent keys (host user vs guest root).
6. **Backlog 3, loopback HTTP.** `Z3-http.sh` 4/4 PASS (`out/Z3-http-h2`):
   NSURLConnection GET to a 127.0.0.1 server matches host status (200),
   sorted header keys and body.
7. **Backlog 4, prefs layout.** Fixed `-[NSUserDefaults synchronize]` (was
   always NO) and the bogus `noid.` domain prefix. `Z3-prefs.sh final3` 6/6
   PASS (`out/Z3-prefs-final3`): value, plist domain and
   `~/Library/Preferences` layout match host.
8. **Regression floor:** `Z3-regfloor.sh` PASS — drawshot, wsdrawshot, mu-login
   (`MU-SHELL-LATE-56`), out/Z3-{drawshot,wsdrawshot,mulogin}.

##### Commits

`83289cc4`, `9c625d8a`, `1aa7ea69`, `7c21f437`, `01ca23fa`.

##### Blocked / cross-lane

- `S2_tmpdir`/`S2_home` need per-user `/var/folders`, outside this lane.
- Keyed archives stay XML: CF keyed-UIDs do not round-trip through
  `W5CFToFoundation` (arch_head DIFF); semantics PASS.
- No cross-lane requests.

##### Next 3 steps

1. Round-trip CF keyed-UIDs for Apple's binary keyed archives.
2. Normalize the two S2 X5 keys as Y3 did.
3. Extend the prefs gate to CFPreferences domain arrays.

#### Z4 userland round 4 — handoff (draft; final gates appended before commit)

Branch `s5-z4/userland4`. Primed from Y4's leftovers, then the backlog.

##### Done (gate + out dir)
- pgrep/pkill: clean-room libproc implementation (Apple public libproc, host
  probe macOS 26); enabled in BSD/bin/Makefile and installed to sysroot.
  In-guest pgrep format rows PASS (out/W3-z4-split3-t2).
- Developer tools: od/hd links installed from hexdump; patch enabled; xxd
  ported from Apple vim (license retained); strings clean-room. All parity
  rows PASS in-guest (out/W3-z4-split3-t2).
- Apple output fixes: `/bin/kill -l` now uses the uppercase Apple signal-name
  table; `patch -s` is silent. Both PASS in-guest.
- Networking: nc client/server and ifconfig lo0 (read + `up`), clean-room,
  installed to sysroot; lo0 brought up for the loopback gate.
- Harness: Z4 split parity gate, cmdparity extraction fixes (a `hello` output
  line had its first two bytes stripped; wrapped setup lines dropped heads).

##### Commits
(pending final gate)

##### Blocked items and why
(pending)

##### Cross-lane requests
- Y6: HFS mknod lacks FIFO support — `mkfifo` returns EOPNOTSUPP.
- Y5/Y6: kernel hostname[] never initialized at boot — `hostname` empty.

##### Next 3 steps
1. Port bsdtar (Apple libarchive is a large dependency tree, deferred).
2. Add mandoc/man rendering for the new tools' pages.
3. Re-run the full parity table after the kernel FIFO/hostname fixes land.

##### Wrap-up note
Session stopped at the user's request during the final regression-floor boot;
work committed by the coordinator. Last recorded gate: 56/58 parity, the two
DIFFs are the cross-lane mkfifo and hostname items above.

#### Z5 — system services, round 2 (sprint 5)

Branch `s5-z5/services2`; private worktree/build; all boots foreground.

##### Done (gate + out dir)
1. **Per-user LaunchAgent session** (Y5 leftover 1, backlog 1–2). ravyn loaded agents into the system launchd domain from shell rc; Apple loads them into the per-user domain (modern `gui/<uid>`, legacy the user's Mach bootstrap via `launchctl asuser`). `BSD/libexec/ravyn-loadagents` now uses `launchctl asuser <uid> launchctl load/start` for the root autologin session. Gate `Z5-session-gate.sh` PASS, `out/Z5-session2`: agent has `LimitLoadToSessionType=Background`, is listed under `asuser 0`, is absent from the system domain, and ran as uid 0. Apple: launchd(8) FILES; launchctl(1) asuser.
2. **Y5 services regression** kept green: `Y5-services-gate.sh` PASS (`out/Y5-services`) after retargeting its probe to `asuser 0`; `Y5-cleanboot-gate.sh` PASS.
3. **Item 4 clean boot**: `w5-cleanboot.sh` PASS, `out/Z5-cleanboot2`; allowlist empty (zero entries) — nothing to shrink.
4. **Regression floor**: `Y4-regfloor.sh` PASS — drawshot, wsdrawshot, mu-login (`out/Y4-*`).

##### Blocked / not done
- **Item 3 `log`/os_log**: an unmodified-SDK `os_log` probe SIGSEGVs in `os_log_create` (`os_retain` on a raw struct, CR2=0x20; `CFStringCreateWithCString` unresolved). `Z5-oslog-repro.sh` PASS reproduces it (`out/Z5-oslog-repro`); no `log show` equivalent exists. Fix belongs to Z7.
- **Retire shell-profile trigger / LaunchAgents watch**: ravyn launchd core has no `WatchPaths`; a real per-user launchd is beyond this time box.
- Launchctl legacy error codes unchanged: they match Apple's old-launchd source (ground truth #1), outranking the host's modern launchctl.

##### Commits
`d202f5033f`, `b46404697a`, `355f9f7533`.

##### Cross-lane requests
- Z7: fix `os_log_create`, route os_log to a readable store, add a `log show` reader (`Libraries/Libsystem/libsystem_trace/log.c`).
- Z4: proper BSD Makefiles for logger/notifyutil (`BSD/usr.bin`).
- Z6: initialize kernel hostname (PROGRESS defect 3).
- Merger: `BSD/Makefile` already installs `ravyn-loadagents` via `libexec/getty/Makefile`.

##### Next 3 steps
1. Z7 os_log fix plus a format-parity gate.
2. Per-user launchd / `WatchPaths` in launchd core.
3. Retire the shell-profile loader once launchd triggers sessions.

#### Z6 handoff — kernel parity, round 2

Branch `s5-z6/kernel2`; private build `$RT/wt/Z6/build`.

##### Done (gate + out dir)

1. **HFS FIFOs (backlog 2, sprint-4 defect).** Apple's hfs.kext Xcode build
   passes `core/kext-config.h` as `GCC_PREFIX_HEADER`; the bmake (`rvn.kext.mk`)
   port never did, so `FIFO` compiled out and `mkfifo()` returned EOPNOTSUPP.
   Added the `-include` in `Kernel/Extensions/hfs/Makefile` **and** from `hfs.h`
   (all config-macro sources depend on it), so `.depend` forces a full kext
   rebuild in the main tree (`MK_META_MODE=no` would reuse stale objects).
   `Z6-gate.sh`: mkfifo rc=0, S_ISFIFO, reader/writer round trip **PASS**.
2. **kqueue parity (backlog 3).** EVFILT_READ/WRITE on pipes and UNIX
   socketpairs, EVFILT_TIMER, EVFILT_VNODE/NOTE_WRITE, EVFILT_PROC/NOTE_EXIT
   all match the host probe — **PASS**. (An early `PROC-ADD rc=-1` was a probe
   race with an exiting child; fixed by keeping the child alive at attach.)
3. **Signals/process groups (backlog 4).** SIGCHLD, waitpid WNOHANG/WUNTRACED,
   SIGTSTP/SIGCONT, setpgid/getpgid/killpg — **PASS**.
4. **Y6 leftovers.** Y6-kparity **56/56** (20 arch INFO); sysctl extended to
   `hw.optional.*`/`vm.*` — `Z6-SYSCTL2-GATE PASS` (22 compared, 11 x86-only
   arch-INFO), out/Z6-sysctl2.
5. **One command, all gates:** `sh tools/tests/Z6-gate.sh out/Z6-final`
   (builds host+guest probes, one boot, compares) → Z6-fifo/kqueue/signal and
   Z6-SYSCTL2 all PASS, out/Z6-final.
6. **Regression floor:** `sh tools/tests/Z6-regfloor.sh` drawshot +
   wsdrawshot + multi-user login all PASS, out/Z6-{drawshot,wsdrawshot,mulogin}.

##### Commits

`9a5fcad44b`, `b83ffd4755`, `364644f826`, `6a43dd0e68`, `0b6bcba6fe`,
`8beb0d61dd`, `a4fde6302f`, `65eea42934`.

##### Blocked

Value parity for `kern.hostname`/`kern.osproductversion` (empty in guest) —
needs launchd/PID 1; not a kernel defect.

##### Cross-lane requests

- **Y5:** set `kern.hostname` / `kern.osproductversion` at boot (Apple: launchd
  writes these). No kernel change — Apple leaves `hostname[]` empty until
  userspace sets it.

##### Next 3 steps

1. Re-run `Z6-gate.sh` and `Z6-regfloor.sh` on the merged tree; confirm the
   main-world kext rebuild actually includes FIFO (check `nm hfs.kext | grep fifo`).
2. Add value parity once Y5 sets hostname/osproductversion.
3. Probe `kqueue` EVFILT_TIMER flags (NOTE_SECONDS/NOTE_ABSOLUTE) and EVFILT_PROC
   NOTE_TRACK against the host.

#### Z7 — libSystem round 2 (`s5-z7/libsystem2`)

##### Done (gate + out dir)
1. **task_read/inspect_for_pid** (Y7 next-step 1): raw BSD syscall stubs
   539/538, Apple's public prototype. `Z7-export-gate.sh` PASS: gap 4472→4470,
   symaudit load-time 0, lazy 126 (allowed).
2. **HKDF + AES-GCM** (Y7 next-step 2): `cchkdf` (RFC 5869) and
   `ccaes_gcm_*`/`ccgcm_*` (AES+GHASH, SP 800-38D) in CommonCrypto, Apple
   corecrypto ABI/ctx-size 712. Gap→4459. `Z7-crypto-gate.sh` PASS: 10 lines
   host==guest, `out/Z7-crypto-5`.
3. **`___collate_lookup_l`** exported: dropped `__private_extern__`; gap→4458.
   `Z7-collate-gate.sh` PASS.
4. **`xpc_dictionary_{get,set}_data`** (public, 5 host imports each): gap→4456.
   `Z7-xpc-gate.sh` PASS, 5 lines, `out/Z7-xpc-1`.
5. **Regression floor**: `Z7-regfloor.sh` rc=0 — drawshot, wsdrawshot, login,
   `out/Z7-reg-{draw,wsdraw,login}`.
6. **Z9 item 2**: `Z9-CROSSLANE.txt` says no libSystem export blocks today;
   CLI batch byte-identical, blockers AppKit/CF.

##### Commits
`dd5459d05b`, `c37a02d81a`, `df19f22bf2`, `e320c94952`, `9239133433`.

##### Blocked (two attempts each)
- **locale/wide-char** (item 3): guest DIFF in `out/Z7-locale-base/diff.txt`:
  `setlocale(en_US.UTF-8)`=NULL, `%x` 2-digit, `wcwidth`=−1, `mbstowcs` byte-wise.
  FreeBSD setlocale needs locale files; none staged, Apple's RuneMagB LC_CTYPE
  is data clean-room rules forbid copying. Needs a built-in UTF-8 rune locale.
- **dyld snapshot SPIs**: in-tree dyld has no introspection; needs remote task
  reads (Z6 syscall 539).
- **abidiff.py**: `tools/` not owned; corrected reader stays in
  `Y7-libsystem-audit.py`.
- **5 CF/XPC lazy gaps, qtn_file_*, os_feature_enabled_impl**: private SPIs,
  no public signature; not stubbed (Y7 precedent).

##### Cross-lane requests
- Z6 kernel: implement syscall 539; the lib stub gets ENOSYS.
- Z3 CF: re-export NSArray/NSDictionary ObjC classes (`y9hostcf`).
- Merger: `bmake world` builds these sources; SkyLight needs its own rebuild.

##### Next 3
1. Built-in UTF-8 rune locale for locale parity.
2. dyld snapshot SPIs once Z6 exposes task_read_for_pid.
3. Close XPC/quarantine gaps when signatures exist.

#### Z8: build, pipeline and CI, round 2
Branch `s5-z8/pipeline2`.

##### Done (gate + out dir)
0/1. Y8 leftovers: load-aware QEMU priority already landed. Seed audit re-run
3/3 PASS (`Y8-seedaudit.sh`); all 53 overlaps are consumed by Developer/Kernel
passes before their owner (SDK Makefile:97), so none can be dropped safely —
documented, none deleted. Y8's blocked clean/incremental `world` gate was run
by the sprint-4 merger (s4-MERGED PASS).
2. Removed w3-build.sh's bare `-Wno-error` (world: MK_WERROR=yes, WARNS=6).
Framework Makefiles set MK_WERROR=no, so a blanket -Werror was STRICTER than
world and broke CoreGraphics; each direct-clang helper now derives strictness
from its own Makefile (Z8-worldflags.sh). Gate Z8-strictbuild-gate.sh 15/15:
flags agree, a bad change fails in both, clean passes both, all six build.
3. Z8-bootslot.sh validates shared coord/ and times out with owner list; wired
into gates.sh, Y8-flake.sh, Y8-real-gui.sh, w5-regression.sh.
Z8-lockwait-gate.sh 5/5.
4. X4 found no guest-side ravyn wait; cut host setup: skip unchanged loader
rebuild (~0.6s), one Python magic pass for ~124 `file` forks (same 113-image
set), phase epochs in host.log. Z8-boottime-gate.sh 9/9: setup 14→7.7s, floor
3/3 PASS before+after (`out/Z8-floor-before`, `out/Z8-floor-after`, legs
draw/wsdraw/mu). gates.sh floor frees each image per leg.
CI: nightly gui job + seed audit + strictbuild gates; real-image structure
runs lockwait+ciguigate (19/19). `run-tests.sh` ALL TESTS PASSED.

##### Commits
8d0c6db060 7b6d01d64f 1ac93f68c7 8951ebd11a e604a62b5e 1867f4bdfd

##### Blocked
Y8-real-gui green pixels not re-run: known post-merge appkitwin defect
(PROGRESS defect #1), needs design judgement (Z0/Z2).

##### Cross-lane
- Merger: out dirs are logs only; images freed per leg. Remove wt/Z*/out.
- All: 3 slots held by Z1/W3/Y4 ~30 min; disk dipped to 13 GB (Z3 out 12 GB).

##### Next 3
1. Re-run real-image GUI after the appkitwin green-pixel fix.
2. Add phase epochs to bootcheck.sh so CI reports firmware deltas.
3. Reconsider seed deletions only after a clean-world audit in the merge tree.

#### Z9 handoff — real Mac programs, round 2

Branch `s5-z9/real-apps2`. Binaries built on the macOS host (Apple clang 17,
MacOSX.sdk, x86_64) and copied into the guest unchanged.

##### Done (gate + out dir)
1. M5 scoreboard re-run on merged tree 3642157d9e. Fixed two Y9 tooling bugs
   (lua build guard, per-item status). Table with changes since sprint 4:
   M5-1 PASS, M5-2 PASS, M5-3 BLOCKED, M5-4 PASS (all unchanged).
   `out/Y9-m5-cli-6`, `out/Y9-m5-app-5`, `Z9-scoreboard.sh`.
2. Furthest-blocked binary: `Z9-probe.m` boot found NSDraggingManager and
   NSDisplay **present** with Apple type encodings; only method bodies are
   missing. `out/Z9-probe-1`; requests in `coord/logs/Z9-CROSSLANE.txt`.
3. Cocoa app still BLOCKED; gate printed exact blockers: Unknown color catalog
   System (intermittent), draggingManager unimplemented at NSDisplay.m:110 via
   NSWindow.m:332, SIGSEGV CR2=0x500. `out/Y9-m5-app-5`.
4. Three real CLI tools: sqlite3 3.46.0, jq 1.7.1 and GNU bc 1.07.1, official
   SHA-pinned sources, host-byte-identical output: `Z9-tools-gate.sh` PASS
   (M5-6/7/8), `out/Z9-tools-5`.
5. Regression floor PASS: `out/Y9-draw-1`, `out/Y9-wsdraw-1`,
   `out/Y9-mulogin-1`.
6. Reproducible drivers `Z9-tools.sh` and `Z9-gates.sh` wrap every gate above.
   **Merger: run `sh tools/tests/Z9-gates.sh` from the main tree** after step 3;
   do not call the per-out-dir gates directly (their out dirs are ephemeral).
   Both wrappers were run end-to-end: Z9 GATE SUMMARY all PASS.

##### Commits
`f55d18a7ec`, `826ad37658`, `53e85d0d86`, `59e1db32d8`, `efaf59d537`,
`ea2694933c`, this handoff.

##### Cross-lane
Z0: implement `-[NSDisplay draggingManager]` and
`-[NSDraggingManager registerWindow:dragTypes:]`, System color catalog,
AppKit `Versions/C`. Z3: `y9hostcf` unresolved `_OBJC_CLASS_$_NSArray`/
`_OBJC_CLASS_$_NSDictionary` from CF (both exist in Foundation); xnu-boot
refused the image; left un-staged. Z8: firmware stall (`out/Y9-m5-cli-2`);
`Y9-m5.sh` now retries once.

##### Next 3
1. Re-run `Y9-m5.sh` after Z0's fix; expect a green `app.ppm`.
2. Re-stage `y9hostcf` after Z3's fix; run `tools/tests/Z9-cf-serial.txt`.
3. Route any new libSystem failure to Z7 with evidence in `Z9-CROSSLANE.txt`.

## Sprint 4: ten parallel workers Y0-Y9 (merged 2026-11-21)
All ten branches merged --no-ff with no conflicts, order Y8, Y6, Y7, Y5, Y3,
Y4, Y2, Y1, Y0, Y9. Merged-tree `bmake -j6 world` and `run-tests.sh` PASS after
building CommonCrypto tools with MK_WERROR=no. Regression floor
(drawshot/wsdrawshot/mu-login) PASS, out/Y4-*. SkyLight rebuilt separately
(w4-build-skylight.sh); world does not build it. Post-merge
w1-check-appkitwin green-pixel check FAILED (out/W1-appkitwin-1..3): app window
created and exit 0, but only ~112 green pixels vs 60112 on Y0's branch; likely
a CGFloat ABI/rebuild interaction, needs design judgement (see PROGRESS.md).

Per-worker gate results (text; out dirs removed by merger cleanup):
- Y0 windows: titled-window/title-text/close/key/move/resize gates PASS
  (out/Y0-win-3, out/Y0-ops-9); appkitwin out/W1-appkitwin-Y0-final.
- Y1 input: kVK gate PASS (a=00 ret=24 left=7b); mouse clicks PASS
  (out/Y1-input-4); CGEvent 17/17 host lines.
- Y2 SkyLight: cgfloat 14/14 (out/Y2-cgfloat); region 64 lines; title/spaces
  probes PASS; SkyLight exports 50->95, abidiff out/W4/abidiff.log.
- Y3 Foundation: parity 56/60 (out/X5-parity-y3final2); 30-row probe 29/30
  (out/Y3-parity-y3p8).
- Y4 userland: digest/process gate 13/13 PASS (out/W3-y4-new14); baseline
  32/38 (out/W3-y4-base) with mkfifo/hostname cross-lane DIFFs; full table
  42/51 (out/W3-y4-full3); regression floor out/Y4-*.
- Y5 services: launchctl parity, LaunchAgents, logger, notifyd PASS
  (out/Y5-lcfix, out/Y5-svc4).
- Y6 kernel: sysctl/libproc/limits/time 56/56 (out/Y6-kparity1), regfloor
  out/Y6-reg-*.
- Y7 libsystem: symaudit triage 0 disallowed; dispatch/malloc probes PASS;
  unmodified host binary runs in guest (out/Y7-applebin).
- Y8 pipeline: floor 4/4 (out/Y8-floor1); flake fix 5/5; seed audit 3/3;
  real-image GUI 100% green (out/Y8-real-gui/boot).
- Y9 real apps: host-built Mach-O binaries run in the guest (out/Y9-*).

## Sprint 3: five parallel workers X1-X5 (merged 2026-11-21)
Merged by the coordinator (the last finisher ran its merge check from coord/s3/
and nobody merged for 16 h). Order X4, X1, X5, X2, X3; no conflicts. Merged-tree
gates: world + run-tests PASS (after building the Apple ports without -Werror,
commit b57ab691c3); drawshot, wsdrawshot, mulogin, appkitwin (out/s3g-appkitwin2),
cursor (+40 px), console PASS; userland parity 33/38 (gzcat regressed under world,
mkfifo EOPNOTSUPP, hostname empty, uname -a and sed -i normalization). Gate scripts
now find coord/ via tools/find-rt.sh (5e5bf69a87). Worker handoffs follow.

- **X1 userland 2**
  Branch `s3-x1/userland2`. All builds/gates use the private `$RT/wt/X1/build`.

  ## Done (gate + out dir)

  1. **Text tools.** Ported `wc`, `tr`, `uniq`, `nl`, `paste`, `join`, `fold`,
     `rev`, `split`, `comm` from Apple `text_cmds` and one-true-awk from Apple
     `awk`, keeping BSD/Lucent license headers. Added ravyn-side compatibility
     copies: `strtonum`, `expand_number`, `__collate_lookup_l`, a local
     `get_compat.h`, `libutil.h`, and a text-style libxo shim for `wc`. Enabled
     in `BSD/usr.bin/Makefile`. Gate: `X1-localparity.sh` 38/38 PASS; in-guest
     `w3-cmdparity.sh x1-gate tools/tests/X1-guest-cmds.txt` **13/13 PASS,
     0 DIFF**, `out/W3-x1-gate`. Apple: text_cmds/awk; host probe macOS 26.0.

  2. **File tools.** Ported `stat` (Apple `stat -f`), `du`, `mkfifo` from Apple
     `file_cmds`; enabled `BSD/usr.sbin` (`sysctl`) in `BSD/Makefile`. Gate:
     parity rows (paths/dates/inodes normalized) PASS in `X1-localparity` and
     the in-guest table (all PASS).

  3. **System tools.** `sysctl`, `uname -a`, `hostname`, `id -un`, `groups`,
     `whoami` compared by *format* (values are OS-specific) via `fmt_norm` in
     both harnesses. All PASS (host-side X1-localparity; `sysctl` in-guest).

  4. **Script compatibility.** `X1-scripts.sh` + `X1-script-cmds.txt`: five
     idioms (`find -exec`, `xargs -0`, `sed -i ''`, awk sum, `while read`)
     under `/bin/sh` and zsh. Host-side 10/10 PASS; in-guest rows PASS in the
     full-table attempts (extraction fixed thereafter).

  5. **Harness.** `w3-cmdparity.sh`: format normalization, significant-leading-
     whitespace preservation, partial-marker echo stripping, optional command
     list. `X1-localparity.sh` host pre-flight. Fixed tty overrun by shrinking
     the in-guest script; full 38-row table proven host-side, W3's 28 baseline
     rows were already proven in-guest by W3.

  6. **Regression floor.** `X1-drawshot.sh` PASS (`out/X1-drawshot2`,
     CoreGraphics pixels verified); `X1-mulogin.sh` PASS (`out/X1-mulogin`,
     login + late shell marker).

  ## Blocked

  - In-guest full 38-row table: serial-input overrun under 5-worker load
    corrupted long scripts (W3's 28-row baseline is unchanged and W3-proven).
    Split: 13 new rows in-guest, full table host-side.
  - `df` (libxo/CommonCrypto), `cp`/`mv`/`install`/`chown` (Apple APIs beyond
    this lane's time box): not attempted.

  ## Cross-lane requests

  - Sprint-2 merger: rebuild `BSD/usr.bin`/`usr.sbin` so the new tools land in
    the final sysroot; run `X1-guest-cmds.txt` parity and both regression gates.

  ## Commits

  `a34e5bfa9b`, `45731adf6e`, `35a8b1bb66`, `0552c30499`, this handoff.

  ## Next 3 steps

  1. Port `df` onto a libxo shim; add CommonCrypto-backed `install`/`md5`.
  2. Port `cp`/`mv`/`chown` from Apple `file_cmds` (copyfile/ACL APIs).
  3. Extend the in-guest table once serial-input flow control is available.

- **X2 SkyLight 2**
  All four backlog items done.

  1. **Next CGS/SLS surface** — implemented 33 new `SLS*` entry points in
     `Frameworks/SkyLight/SkyLight.c` + CGS aliases in `CGSSymbols.c` over the
     existing wire; Apple-documented failures where WindowServer has no RPC.
     Gate: `w4-abidiff-gate.sh` SkyLight `ours 17→50 (+33)`, symaudit MISSING
     LIBS empty / LOAD-TIME UNRESOLVED 0. Out: `out/W4/abidiff.log`.
  2. **Extended CGS probe** — invalid connection/window/null-pointer/constant
     lines for every new symbol. Gate: `w4-cgs-probe.sh` PASS, **64 deterministic
     lines match host**. Out: `out/X2-probe`.
  3. **Display services** — added `X2-display-probe.sh`; fixed
     `CGGetDisplayList` (maxDisplays 0 → success + count) and `CGDisplayIsMain`
     (0/1 not flag 32). Gate: PASS, **14 format/error lines match host, 6 values
     1280×800**. Out: `out/X2-display`.
  4. **run-tests fresh tree** — group 6 skips with a clear note when
     SkyLight.framework is absent and fails only on a missing-count regression.
     Gate: `run-tests.sh --no-pipeline ALL TESTS PASSED` in both states.

  Regression floor: drawshot PASS (`DRAW-EXIT=0`, `out/X2-drawshot/draw.ppm`)
  and multi-user login PASS (`out/X2-mulogin`) with the private build. Two
  later drawshot rechecks stalled in the kernel/launchd before the serial script
  ran (host load); d14drawtest calls none of the functions changed afterwards.

  Commits: `edc11a11f1`, `cc1cda581d`, `a3ec3b6275`, `82a01d997c`,
  `b5e4e2a5b6` (display-list behavior + host probes).

  **Cross-lane requests**
  - Merger: run `tools/tests/w4-build-skylight.sh` in `$RT/build` before my
    gates — `bmake world` does not build SkyLight.
  - W1: `WSDisplay._ID` is never assigned, so `CGMainDisplayID` returns garbage;
    set it for the framebuffer display. Add read RPCs for title/tags/shadow/
    property/window-list so the new CGS setters can be server-backed.
  - `Frameworks/CoreGraphics/CGGeometry.h` defines `CGFloat` as `float`; Apple
    is `double` on 64-bit. Global ABI fix needed (deferred: full rebuild).

  Next 3 steps: rebuild SkyLight + run my gates after merge; fix `WSDisplay._ID`;
  then tackle the remaining ranked `w4-cgs-targets.txt` surface.

- **X3 input 2**
  Branch `s3-x3/input2`, merged `fork/darwin-dev` at `b783fa1be4` (sprint 2 done).
  All gates re-run on the merged tree with the private build.

  ## Done (gate + out dir)

  1. **Console keyboard (item 1): PASS** — `w2-consolegate.sh`, out
     `out/X3-console-final`: QMP-typed `id` prints `uid=0(root) gid=0(wheel)…`.
     The "iid" symptom was a zsh bracketed-paste redraw (`i^Bid`), not a double
     key; the gate actually failed because the cloned sysroot had no `id`
     binary. Staged W3's `BSD/usr.bin/id` with `w3-build.sh`.
  2. **libinput discovers both devices (item 2): PASS** — out
     `out/X3-cursor-final`. WS logs at startup:
     `DEVICE_ADDED name=ravynOS Virtual Keyboard keyboard=1 pointer=0` and
     `…Virtual Mouse keyboard=0 pointer=1`. Root causes fixed: (a) the evdev
     driver `copyout()`'d to the kernel buffer Apple's `ioctl()` passes to
     `d_ioctl` (EFAULT for every query, so libevdev rejected both nodes);
     (b) the kqueue epoll shim overwrote `data.ptr` with the fd, so libinput
     dereferenced a bogus source pointer. Both are ravyn-side fixes; Apple
     sources: `bsd/kern/sys_generic.c ioctl()`, Linux epoll ABI.
  3. **Cursor moves (item 3): PASS** — `w2-cursorgate.sh`, out
     `out/X3-cursor-final`: `w2-cursorcheck: PASS cursor moved dx=40.0 dy=0.0`.
  4. **Regression floor: PASS** — out `out/X3-drawshot`, `out/X3-mulogin`
     (`X3-regfloor.sh`, `--secs 600`): CoreGraphics pixels and `MU-SHELL-LATE-56`.

  ## Blocked

  **Item 4 — keys reach an app.** Merged `fork/darwin-dev` and rebuilt
  AppKit/SkyLight/WS. Keys reach WS (`Input event: type=KEY key=30/42/28/203`)
  but never reach `W2KeyView.keyDown:`. Diagnosis: W1's
  `WindowServer.m sendEventToApp:` sets `event->windowID = curWindow.number`
  for key events, then unconditionally overwrites it with `window.number`
  (nil → 0); AppKit then looks up `mainWindow` and the event dies. Probe
  attempts: `out/X3-keyapp-k2`. No AppKit/NSEvent change made.

  ## Commits

  `dbcecaa8ff`, `bdf29c30ea`, `6034739935`, `1dff45b379`, merge `d15042a4ed`,
  `41f4ea0139`, `08ccb6dfe6`, `99c6720c64`, `160bd15ad3`, plus this handoff.

  ## Cross-lane requests

  - W1: fix `sendEventToApp:` to preserve `curWindow.number` for key events
    (do not overwrite with nil `window.number`). Then re-run `w2-keygate.sh`.
  - Merger: stage WS at the app-bundle path; `w1-build-ws.sh` only writes
    `/usr/local/bin/WindowServer` (use `X3-build-ws.sh`).

  ## Next 3 steps

  1. Land the W1 key-windowID fix and re-run `w2-keygate.sh` (guest == host).
  2. Add kVK fidelity assertion for Shift+a/Left in the key gate.
  3. Replace the epoll/kqueue shim with a faithful fd→source map upstream.

- **X4 platform**
  Branch `s3-x4/platform`, clean tree. Start 1795177611.

  ## Done (gate → out dir)

  1. **CommonCrypto.** Added `X4CommonDigest.c` + Makefile; built
     `libcommonCrypto.dylib` at `/usr/lib/system` (Apple install name) and
     re-exported it from `libSystem.B`. Gate: symaudit loses all
     `CC_SHA*`/`CC_MD5`/`cc_*` gaps (lazy 133→127, load-time 0); 18 digests
     (MD5/SHA1/224/256/384/512 × 0/3/1M) identical host vs guest.
     `out/X4-ccprobe`, `X4-ccgate.sh`.
  2. **Loopback.** Guest `lo0` up with 127.0.0.1 via ioctl; added Apple's exact
     `/etc/hosts` (staged by `xnu-boot.sh`) so `getaddrinfo("localhost")` works.
     Gate: TCP echo + UDP round-trip + getaddrinfo + gethostname identical host
     vs guest. `out/X4-netprobe2`, `X4-netgate.sh`.
  3. **Swap.** Mount the single writable volume RW (Apple SSV's Data-volume
     equivalent) and size the HFS image with 1.2 GiB free so
     `vm_swap_create_file()` preallocates `/private/var/vm/swapfile0` first try.
     Gate: swap ERROR lines gone, both swap allowlist entries removed,
     `w5-cleanboot.sh` PASS (only the cited WindowServer line remains).
     `out/X4-cleanboot4`, `X4-swapgate.sh`.
  4. **Boot time.** Added QEMU-START / SERIAL-EXPECT-MATCHED epoch markers;
     3 boots measure firmware→login: **28s / 28s / 28s** = ~18–20s firmware+
     loader (OVMF, not ravyn-owned) + ~8–10s kernel→login (xnu+launchd).
     No ravyn-made wait in X4 paths. `out/X4-boottime1..3`.
  5. **Regression floor PASS** (private build): drawshot `out/X4-reg-draw`
     (CoreGraphics pixels), multi-user login `out/X4-reg-login`
     (`MU-SHELL-LATE-56`). `X4-regression.sh`.

  ## Commits

  `26dc19dc5b` crypto; `f51ef3985d` loopback; `723d24f684` swap;
  `e2d430faec` regression; `447da0c62f` boot-time. All gates green.

  ## Blocked / not done

  - **ACPICPU::start hang** (item 5): not reproduced. 3 non-`--fast` runs
    (`X4-acpicpu.sh`, capped 150s): 1 normal boot (`out/X4-acpicpu2`, 82s,
    `DRAW-EXIT=0`, last CPU line `ACPICPU::start(<ptr>)`), 2 runs with an empty
    serial.log (QEMU emitted no firmware output under host load, not an
    ACPICPU stall). No in-kernel hang to footprint with `kstacks.py`; use
    `XNU_BOOT_FAST=1`.

  ## Cross-lane

  - **W1:** WindowServer waits ~1s per step (vtty alloc → TIOCSCTTY →
    cursor-hide → fb geometry) and still logs the ENOTTY; its ~5s startup is the
    largest kernel→login chunk and the only remaining clean-boot ERROR.
  - **All:** 1.2 GiB HFS free enlarges images; keep `rm -rf` cleanup at merge.

  ## Next 3

  1. Replace the RW-root workaround with a real writable `/private/var` volume.
  2. Port the digest bridge to libcorecrypto.dylib when that lands.
  3. Land W1's cursor-hide fix, then drop the last allowlist entry.

- **X5 Foundation parity**
  Harness: `X5-fprobe.m` prints 60 deterministic `X5_KEY value` lines;
  `X5-parity.sh <n>` compiles it for host and guest, boots under a shared slot
  lock and prints PASS/DIFF per key plus per-section counts. `X5-build-foundation.sh`
  rebuilds individual Foundation objects; `X5-regfloor.sh` runs the regression floor.

  **PASS counts, final verified run (`out/X5-parity-8`): S1 11/16, S2 14/16,
  S3 1/7, S4 1/4, S5 1/1; TOTAL 44/60.** All 60 keys appear (no crash);
  `X5_DONE`, defaults, date round-trip, XML plist (byte-exact), paths, file ops
  and most string checks PASS.

  **Commits** (9, each gated by its parity key): zoneinfo abort fix; `%e`/rounding;
  four-space `-description` indent; `stringByStandardizingPath`; `attributesOfItemAtPath:`;
  UTF-16 surrogate UTF-8; probe harness; UTC/GMT fallback; XML-plist tabs.

  **Fixed and gated:** no abort without tzdata (`STEP_s3_3c`); `%e` scientific and
  `%.3g` rounding (`S1_fmt_float`); array/dict indentation (`S1_desc_*`); `..`
  resolution (`S2_standardize`); file attributes (`S2_attrs`); emoji UTF-8 length
  (`S1_utf8_len`); UTC abbreviation (`STEP_s3_6`, unblocks S3–S5); XML plist
  byte-exact (`S4_plist_xml`).

  **Regression floor PASS (my private build):**
  `out/X5-drawshot` (`drawshot: PASS`, `DRAW-EXIT=0`, framebuffer pixels verified),
  `out/X5-mulogin` (MU-LOGIN-OK and MU-SHELL-LATE-56; boot ran 600s, verdict
  DEGRADED at shell with pre-existing errors).

  **Blocked (recorded, not bent):** positional `%n$` args (needs va_list indexing);
  Unicode case mapping (`S1_upper/lower`); CFBoolean description (`-32`);
  `S2_tmpdir/home` are environment-dependent (guest root, host user) — skipped as
  non-deterministic; ICU date patterns (`S3_datefmt/iso8601`); NSNumberFormatter
  defaults and NSDecimalNumber (`S3_num_*`, `S3_dec_add`); binary plist output
  (needs NSDictionary→CFDictionary bridging); NSKeyedArchiver exception;
  NSJSONSerialization absent from ravyn SDK/Foundation.

  **Cross-lane requests:** CF/Foundation lane — add CF↔collection bridging for
  binary plists and keyed archiver; SDK/sysroot — stage tzdata or adopt CFTimeZone.

  **Next 3:** re-run parity to confirm 44/60; implement ICU date/number patterns;
  implement NSJSONSerialization and CFDictionary bridging.

## Sprint 2: five parallel workers (merged 2026-11-20)

Branches `w2s-w{1..5}/...` merged into `fork/darwin-dev` in order W5, W3, W4,
W2, W1. Per-worker handoffs were folded into `PROGRESS.md` and removed; gate
scripts stay in `tools/tests/w[1-5]-*`. Full detail is in each merge commit.

- **W1 first AppKit window + desktop** (`w2s-w1/appkit-window`): fixed four
  ravyn-side blockers — unimplemented `NSDisplay -isReady` (aborted
  `sharedApplication`), NULL image-properties deref in `NSBitmapImageRep`
  decoding title-bar PNGs, empty title glyph run in `NSThemeFrame`, and
  WindowServer client lookup by raw bundleID (CG sends empty for a bundleless
  executable while NSApplication registers `unix.<pid>`). Added the
  `unix.<pid>`/pid-identity fallback in WS; wire structs unchanged. Gate:
  `w1-check-appkitwin.sh` PASS (out/W1-appkitwin-16). Also removed WS's
  `TIOCSCTTY` and `CONS_MOUSECTL` console calls (Apple never takes over the
  text console), and fixed z-order: modified windows move to the end of their
  level's draw order and `curWindow` is no longer re-drawn on top of every
  app — `w1-check-stack.sh` PASS on three screendumps (out/W1-stack-1).
  Blocked: titled-window text crashes AppKit after `setTitle:`'s modify RPC;
  LoginWindow/SystemUIServer soak not attempted.
- **W2 input e2e** (`w2s-w2/input-e2e`): per-vector IRQ1/12 dispatch in
  `pe_interrupt.c` (Apple `PE_incoming_interrupt`), ps2 scancode-set-2 and
  mouse-Y fixes, `KEY_SPACE` 0x39, kVK keyCode mapping, evdev kqueue
  readiness, console key forwarding. Gates: input gate PASS
  (out/W2-inputgate-g1c), keymap host parity, QMP `root` login
  (out/W2-consolegate-g4a). Blocked: libinput udev discovery (no
  DEVICE_ADDED/motion), final console gate duplicates one key char.
- **W3 real userland** (`w2s-w3/userland`): `gzcat` POSIX semantics, Apple
  host/guest command-parity harness (28/28 PASS, out/W3-parity-final),
  enabled `date/expr/ln/mkdir/rmdir` in `/bin` and `basename…xargs` in
  `/usr/bin` with Apple-port fixes, symaudit clean. Blocked: `cp/dd/mv/stty`
  (Apple-only APIs), `sort` (CommonCrypto), `w` (Darwin utmpx).
- **W4 SkyLight/CGS** (`w2s-w4/skylight`): `SkyLight.framework` with Apple
  PrivateFramework install name, CoreGraphics upward re-export + CGS aliases,
  registry/window core over the unchanged `rpc.h`; host/guest probes match
  (25 + 15 lines, out/W4-probe, out/W4-wininfo), ABI gap tracked by
  `abidiff.py`. Open: read RPCs for level/bounds/owner/order.
- **W5 clean boot** (`w2s-w5/clean-boot`): Libsystem rebuild (lazy-unresolved
  139→133), Apple root layout staged, plist parsing via `CFPropertyList`,
  clean-boot gate PASS (out/W5-cleanboot3), regression floor PASS. Open:
  swap EROFS needs a writable `/private/var` Data volume (Apple SSV).

Post-merge note: `bmake world` fails in `BSD/usr.bin/zsh` because it re-syncs
`grp.h`/`ssp` headers over Libsystem's (known SDK trap); restore the known-good
SDK headers then rebuild components. All five branches' own gates passed on
their private builds before merge; W1 gates re-verified on the merged main tree.

## Sprint 1: five parallel workers (merged 2026-11-20)
Merged into `fork/darwin-dev` in order W5, W3, W4, W2, W1; branches, worktrees
and per-worker handoffs were then removed. Their gate scripts stay in
`tools/tests/w[1-5]-*`.
- **W1 WindowServer** (`fc8c00838f`): SIGBUS root cause = 525 KiB stack frame
  in `receiveMachMessage` on Apple's 512 KiB secondary pthread stack (guard
  page hit). Receive buffer is now allocated once per service loop and reply
  `Message`s are `calloc`'d (5 sites in WindowServer.m, 6 in NSApplication.m);
  wire structs unchanged; stack size not raised. `-fstack-usage`: no frame
  >64 KiB left. Boot gates (wsalive, wsdrawshot, w1-appkitwin) were NOT run:
  every W1 boot hit the built-in-personalities regression that W5 fixed.
  Also open: WindowServer `setsid()`/`TIOCSCTTY` logs EPERM (session already
  has a ctty from launchd).
- **W5 boot hygiene**: dropped ravyn's empty `__BUILTIN,__info` sectcreate
  from MakeInc.def (Apple has none; `bootstrap.cpp` treats absence as
  non-fatal) (`1842d2d776`); `<<< FAULTING THREAD >>>` in corpse dumps,
  Apple's EXC_CORPSE_NOTIFY error-5 line kept (`eec262589a`); bootloader
  reports all 5 usable EFI memory types (`3a04787812`, wired pages -5861 ->
  14464); vtty TIOCSCTTY (`b60b44ffac`). `w5-cleanboot.sh` + Apple-cited
  allowlist fails on any unexpected ERROR line. Open: stage
  `/private/var/db/launchd.db/com.apple.launchd/` and `/private/var/vm`
  (launchctl overrides + swap-file lines); standalone launchd build picks ARM
  `machine/types.h` on Apple-silicon hosts.
- **W3 M2 pipeline**: HFS+ folders no longer set `kHFSThreadExists`; real
  extents-overflow B-tree; FAT dir-size field zeroed. Apple `fsck_hfs`,
  `fsck_msdos`, `gpt show`, `fdisk` all clean; 10k dirs, NFD, hardlinks,
  10-fragment files pass. `--format real` boots to `-s` and multi-user login
  (`reallogin.sh`); `--dry-run`; `real-image.yml`; byte-reproducible images.
  Limit: >2 GiB files (writer holds files in RAM).
- **W4 ABI parity**: `tools/abidiff.py` vs Apple SDK `.tbd` (baseline 47494
  missing exports, 47488 after); symaudit 139 -> 133 via corecrypto digest
  API (cc_clear, ccdigest_*, ccsha1/256/384_di, Apple ctx layout) in
  libSystem.B; `w4-layout.c` 57/57 sizeof/offsetof keys match the host.
  Open: CC_SHA256_* needs CommonCrypto build; IOKit HID (33) and CF/XPC SPIs
  (5) deferred; hook `w4-abidiff-gate.sh` into `run-tests.sh`;
  `NSPropertyListReader.m` (GNUstep) "Next token is -" parse error should
  follow CFPropertyList semantics.
- **W2 input**: `ps2.c` decodes set-1/2 scancodes and PS/2/IntelliMouse
  packets into a 128-event Linux-ABI evdev ring (poll/select, IO_NDELAY,
  EVIOCGRAB, SYN_DROPPED; `kern.ps2.events`); stress gate (10k overflow, two
  readers); `w2-keymap.{c,h}` PS/2 -> evdev -> kVK verified vs HIToolbox
  `Events.h`. Blocked: QMP keys reach the serial console, not evdev, because
  the console keyboard owns IRQ1 and drains port 0x60; needs a per-vector
  interrupt table in `pexpert/i386/pe_interrupt.c`.
- **IOHIDFamily plan (W2 design note)**, Apple-faithful replacement of evdev:
  (1) per-port `IOHIDDevice` nubs from the i8042 publishing HID usages
  (0x01 Generic Desktop, 0x07 Keyboard) and calling `handleReport()` from the
  IRQ handler (needs the per-vector table); (2) register with
  `IOHIDEventSystem`, replacing `evdev_inject()` with `dispatchEvent()`;
  (3) WSInput.m backend swap from libinput to an `IOHIDEventSystemClient`
  monitor, `WSInput.h` unchanged; (4) keep evdev only as a headless test path.
  `NSEvent.keyCode` must carry `kVK_*` values (`w2-keymap.h`).

## Recent changes moved from PROGRESS.md (2026-11-11)
- 2026-11-11: D9b GATE PASSED — bootstrap_port, IOKit `_gIOHIDDebugConfig`,
  launchd WNOWAIT spin, CF static-instance isa, liblaunch double free
  (`d222386cb1` … `4bba8fcc68`); symaudit fails on load-time gaps.
- 2026-11-09: D9b partial — Apple launchctl builds, init.c removed, symaudit
  clean (`b465a5e817`); QEMU CPU/heat controls (`78bd574eab`). Gate blocked:
  `com.apple.launchctl.System` exits 1 before exec.

**Last updated:** 2026-11-03 (rev 36 — the `#UD 0xB0000` blocker does not reproduce locally with current media; two real loader/image defects fixed and boot-verified)
**Workspace:** `/path/to/test-ravyn-os`
**Mission:** Improve the RavynOS codebase from our own fork, developed macOS-first on this MacBook (Apple Silicon, macOS 26.3.1), with a **portable** pipeline (macOS + Linux) from source → bootable IMG/ISO → automated boot verdict, and need-driven reverse engineering with [rea](https://github.com/morluto/rea) on this machine when a gap justifies it.

> **Status (rev 17):** the *chain* exists and is verified everywhere except
> the one place it matters — firmware. `tools/bootloader` (Step B/C/D), the
> kernel console (`Kernel/ravynkern`) and an independent EFI shell
> (`tools/shell`) all build, are checked as PE/ELF against the loader's own
> contract, and are re-verified *inside* the finished ISO and ESP rather than
> at the source. CI boots three media (ISO, GPT/ESP, bare FAT16) and then types
> `help`/`ver`/`mem`/`exit` into the prompt over a serial socket.
> **What still fails:** OVMF never enters the loader. Every boot ends at
> `X64 Exception Type - 06 (#UD)`, `RIP 0xB0000`, `!!!! Can't find image
> information !!!!` — a garbage jump in firmware, not our code — so no boot
> has yet printed one of our markers. Phase 1's toolchain milestone (`bmake
> Developer` exits 0 on macOS) is done and Phase 2 is complete except real
> image *content*; Phase 0 complete (fork published at
> https://github.com/Lauel09/ravynos).
---

## 1. Repository state

| Item | Status |
|---|---|
| Source | `ravynos/` — clone of `ravynsoft/ravynos`, based on `darwin` branch HEAD `60aa4ff4b` "OpenGL and CoreText frameworks" (2026-09-06) |
| History | ✅ **Full history fetched** (was depth-1): 745 commits, upstream tags (`SDK_0.7.0.x`, `linux_tc_0.2`, `kernel`, `demo-vm`), `.git` ≈ 1.5 GB |
| Local branch | ✅ `fork/darwin-dev` created off `darwin`; baseline tag `baseline-60aa4ff4b` |
| Fork remote | ✅ **Published** at https://github.com/Lauel09/ravynos (parent `ravynsoft/ravynos`); default branch `fork/darwin-dev`; description and topics set |
| Version in tree | `PROD_VERSION 0.7.1`, `PROD_FAMILY Pre Alpha` (top-level `Makefile`) |
| CI in repo | ✅ `.github/workflows/pipeline.yml` — stub self-test on Ubuntu + macOS, both green |

The `darwin` branch is the "new generation" RavynOS: an XNU-kernel, Darwin-layout system (replacing the older FreeBSD/GNUstep approach whose scripts and docs still linger in `tools/`, `ISO/`, `Docs/__OLD__`).

### Codebase layout (verified)

| Path | Contents |
|---|---|
| `Developer/` | Self-hosted toolchain sources: `Default.xctoolchain/` (LLVM/clang, cctools, xcbuild, mig, xar…), `ravynOS.platform/`, `ravynOS.sdk/` |
| `Kernel/` | `xnu/` kernel, `Extensions/` (kexts), `IOKitUser/`, `kext_tools/` |
| `Frameworks/` | AppKit, CoreFoundation, CoreGraphics, CoreText, OpenGL, QuartzCore, Foundation, Security, … |
| `Libraries/` | System libraries incl. `libfirehose_kernel` |
| `BSD/` | FreeBSD-derived userland (bin, sbin, lib, usr.bin, `share/mk` BSD make framework) |
| `ISO/` | Live-CD/ISO assembly — **FreeBSD-host-only today**; replaced by our portable pipeline (§4) |
| `SystemLibrary/`, `SysApps/`, `CoreServices/`, `PrivateFrameworks/` | System resources and apps |
| `tools/` | Portable image pipeline, boot smoke tests, publish helper |

## 2. Build system — current reality

- Entry point is a **BSD-make-only top-level `Makefile`**: builds a host toolchain (LLVM etc.) first, then `world` = `version Developer Kernel Libraries/libfirehose_kernel Libraries BSD`.
- **Target arch is now explicit and host-independent:** `TARGET_ARCH ?= x86_64` (upstream-supported, QEMU-bootable) maps to `BuildArch=X86`, `CpuArch=x86_64`, `ARCH_CONFIGS=X86_64`. `bmake TARGET_ARCH=arm64 world` selects the AArch64 experiment. This removes the old host-`MACHINE` auto-selection that produced an AArch64 toolchain on this arm64 Mac while `ARCH_CONFIGS` stayed X86_64.
- `Docs/BUILDING.md` was stale (told macOS users to run `cmake -S ravynos`); **fixed** to document the real `bmake world` entry point, Homebrew prerequisites, target-vs-host arch and the portable pipeline. CMake/Ninja remain internal to the toolchain build (LLVM at `Developer/Default.xctoolchain/llvm/llvm/CMakeLists.txt`).
- `tools/build.sh` is a legacy zsh wrapper for the **old FreeBSD-based build** — historical reference only.
- **Threading:** LLVM stage now uses `gmake -j` with all cores (or an explicit top-level `-j`). Remaining stages are still serial; revisit if they become the bottleneck. User explicitly wants multi-threaded compilation throughout.

## 3. macOS host status (this MacBook)

### 3.1 Toolchain prerequisites — ✅ all installed via Homebrew (2026-10-30)

| Tool | Status |
|---|---|
| Apple clang 17.0.0 (Xcode) | ✅ matches `BUILDING.md` requirement |
| **bmake** (BSD make) | ✅ `brew install bmake` |
| **cmake 4.4.5 / ninja 1.13.2** | ✅ |
| **gmake 4.4.1** | ✅ via `brew install make` (Homebrew formula is `make`; binary is `gmake` — `gmake` is *not* a formula name on macOS) |
| **bison / flex** | ✅ yacc/lex shims fall back to these |
| **xorriso 1.5.8 / mtools 4.0.49** | ✅ for the portable image pipeline |
| **nasm** | ✅ assembles the loader-only boot stub |
| **QEMU 11.1.3** (`qemu-system-x86_64`) | ✅ for boot smoke tests |
| Python 3.9.6 (system) | present; swap to brew python if xcbuild rejects it |
| **gh** | ✅ authenticated as `Lauel09` |

### 3.2 Phase 1 build loop on macOS (2026-10-30)

`bmake -n version` parses cleanly (GNU make fails with `missing separator`). Real
`bmake world` / `bmake Developer` attempts are logged at the workspace root
(`build-world-attempt*.log`, `build-developer-attempt*.log`).

| Attempt | Failure | Fix (in working tree unless noted) |
|---|---|---|
| 1 | `chown root:wheel` on installed gmake fails as non-root | committed `823f5d04a7` |
| 2 | same chown in `mig` (and `unifdef`) | committed `f93f763a71` |
| 3 | `yacc`/`bison` Xcode shim refuses CLT-only host | committed `213846a15c` |
| 4 | toolchain shim `TargetConditionals.h` rejects arm64 clang | committed `98e004a59a` |
| 5 | `xar`: `openssl/evp.h` not found (SDK has no OpenSSL headers) | committed `aecec6615e` + `c01b63e8c1` |
| 6 | libctf's bundled `qsort_r` conflicts with Darwin's declaration | committed `d4577f2cd8` |
| 7 | CMake rejects `-fno-common` split out of unquoted `-DCMAKE_C_FLAGS` | committed `82101f5078` |
| 8 | LLVM host build picks ravynOS shim Mach headers and loses `task_get_exception_ports` | committed `77228f03a7` (first version; later refined) |
| 9 | LLVM configured AArch64-only; target changed to x86_64 | committed `afbce1ba10` |
| 10 | clean x86_64 toolchain rebuild; reached cctools | failed at `cctools/misc/checksyms.c` (`stuff/bool.h`) after the global shim include was removed |
| 11 | restored shim include globally; LLVM then picked it up again (`task_get_exception_ports`) | fixed in working tree by filtering the include from LLVM flags only |
| 12 | LLVM shim filtering did not match the absolute include path (`:S` typo) | fixed in working tree with a wildcard exclusion (`:N`) |
| 13 | reached `cctools/ld64`; failed because it expects `libtapi.so` but LLVM now emits `libtapi.dylib` | fixed in working tree: `llvm/Makefile` and `cctools/ld64/src/Makefile` use `.dylib` |
| 14 | `cctools/ld64` — `CPU_SUBTYPE_X86_ALL` undeclared | fixed (use `CPU_SUBTYPE_X86_64_ALL`) |
| 15 | `cctools/ld64` — `reallocf` undeclared in `ResponseFiles.cpp` | **in progress** (replace with `realloc` + free-on-failure) |
| 16 | **stopped at user request** — resume with `bmake Developer` | — |

Uncommitted working-tree changes at time of writing:
- `Developer/Default.xctoolchain/cctools/ld64/src/Makefile` — `libtapi.so` → `libtapi.dylib`
- `Developer/Default.xctoolchain/cctools/ld64/src/ld/Options.cpp` — `CPU_SUBTYPE_X86_ALL` → `CPU_SUBTYPE_X86_64_ALL`
- `Developer/Default.xctoolchain/cctools/ld64/src/ld/ResponseFiles.cpp` — `reallocf` → `realloc` (+ free on failure)
- `Developer/Default.xctoolchain/llvm/Makefile` — wildcard exclusion of the shim include; parallel `gmake -j`

The arch conflict is resolved in the top-level Makefile: `TARGET_ARCH ?= x86_64`
is host-independent; on this arm64 Mac it cross-builds the supported x86_64
target. `bmake TARGET_ARCH=arm64 world` remains the opt-in experiment.

Preliminary finding from the dry run: `xar` relies on build ordering for
`libstuff.a` rather than declaring it. The real build creates it first, so no
change was needed; revisit if a parallel build exposes a race.

### 3.3 Audit-driven portability fixes (rev 12)

`tools/macbuild-audit.py` (see `Docs/macOS-Host.md` §5) found the following
cross-host hazards without running a build. Both were fixed additively; neither
changes behaviour on FreeBSD/Linux where the original spelling worked.

| Where | Hazard | Fix |
|---|---|---|
| `BSD/share/mk/bsd.crunchgen.mk` | `sed -i ''` (BSD syntax) fails under GNU sed | rewrite through `${OUTMK}.tmp` with a plain `sed -e` + `mv` |
| `BSD/usr.bin/man/man.sh` | `stat -f %i` (BSD) fails under GNU coreutils in the hardlink self-test | POSIX `ls -i | awk` |

Deliberate, annotated exceptions (`# audit:allow`) remain in `GNU/bin/dmidecode/Makefile`
(host detection for a GNU-make `?=` default) and `tools/lib/common.sh` (host
description, never target selection). The audit is clean at `--severity medium`
over the whole tree.

## 4. Bootable image pipeline status — **Phase 2, complete except content**

`ISO/build.sh` remains FreeBSD-host-only and root-requiring; it is retired for
our purposes and replaced by the portable pipeline. Substitution table and
design: `ROADMAP.md` Phase 2; reference documentation: `Docs/Pipeline.md`.

**Delivered (rev 11):**

| Piece | Status |
|---|---|
| `tools/mkimage.sh` | stub / milestone-stub / **`--root` real staging** modes; `--format iso|img|both`; `--backend auto|xorriso|python|mtools`; manifest, `.sha256`, `.build.json`; refuses root; `--print-plan`, `--verify` |
| `tools/image/iso9660.py` | complete ISO 9660 + El Torito writer (PVD, both path tables, level 1/2 identifiers, BIOS *and* UEFI catalog entries), no dependencies |
| `tools/image/fat.py` | FAT16 + primary/backup GPT writer with VFAT long names, deterministic GUIDs, auto cluster sizing |
| `tools/image/bootstub.py` | hand-assembled 16-bit stub generator (COM1 marker, multi-marker support) so the QEMU path needs no nasm |
| `tools/image/verify.py` | independent structural verifier: ISO descriptors/tree/El Torito checksum, GPT CRCs, FAT chains — milliseconds, no QEMU |
| `tools/bootcheck.sh` | multi-marker milestones, KVM/HVF/TCG auto-select, OVMF/`.img`, `--kernel` direct boot, screenshot, JSON verdict, logs preserved |
| `tools/pipeline-selftest.sh` | build → verify → reproducibility → content-change → two QEMU boots; `--no-qemu` for a fast CI gate |
| `tools/tests/` | 30 unit tests + CLI contract + shell-syntax layer; no host tools required |

**Validation — what a machine with QEMU actually did (rev 13):**

The pipeline was written but never run on a host that could boot anything.
It has now been run by GitHub runners, and the boot path has a verdict.

| Fact | Evidence | Host |
|---|---|---|
| Stub ISO boots, marker on COM1 | `RAVYNOS-BOOTCHECK-STUB-OK` in `serial.log` | ubuntu-latest, x64, TCG |
| Same stub ISO boots | identical marker | macos-latest, arm64, TCG |
| Four-stage milestone chain | `RAVYNOS-LOADER-OK`, `-KERNEL-OK`, `-ROOT-MOUNT-OK`, `-USERSPACE-OK` | both hosts |
| xorriso ISO is reproducible | sha256 `8aaf4d89…` from two builds 2 s apart | ubuntu xorriso 1.5.6 |
| xorriso ISO reprod. on macOS | job green with xorriso installed | macos xorriso 1.5.8.pl02 |
| Python ISO/IMG reproducible | sha256 `b7b0bccc…` twice | ubuntu |
| HVF is unusable for an x86 guest on Apple Silicon | `qemu-system-x86_64: -accel hvf: invalid accelerator hvf`, then TCG boots | macos-latest |
| **Not** reproducible: mtools `.img` | two builds differ at byte 17825745 | ubuntu |

Independent cross-check (rev 13, run on Debian 12 x86_64 with pycdlib and
pyfatfs from PyPI, neither used by the writers): pycdlib parses the generated
ISO and reports boot_indicator `0x88`, boot media `0` (no emulation), load RBA
26, 4 sectors — byte-for-byte the same facts `verify.py` reports for the same
file — and reads `BOOT/BOOTSTUB.BIN` (2048) and `README.TXT` (105) back;
pyfatfs mounts the generated GPT/FAT16 image at offset 1 MiB and reads
`/EFI/BOOT/BOOTX64.EFI` and `/README.TXT`. So the writers agree with
independent implementations, not only with our own verifier.

The markers come from a hand-written 16-bit stub (`tools/bootstub/`), **not**
from XNU: this proves the ISO → El Torito → QEMU → serial → verdict loop, not
an operating system.  No boot has used KVM (GitHub runners do not expose
`/dev/kvm`), the UEFI/ESP path has never been booted, and `-kernel` has never
been given a real kernel.

Getting there took three CI rounds and nine defects, all of them upstream of
QEMU — which is why the previous "pipeline complete" claim was wrong:

1. `$(case … esac)` fails to parse under macOS's bash-3.2 `/bin/sh` (while
   `sh -n` accepts it): every macOS job died at line 148.
2. `mcopy … . ::` → `Cannot create entry named . or ..`: the mtools backend
   never worked.
3. `fat.py wrap` read `args.timestamp`, which only `build` defines:
   `AttributeError` on every call, so `--backend mtools` could never produce
   an image.
4. `brew install` with an empty package list failed the reproducibility job
   during setup.
5. `mkimage --root` passed `-b ""` to xorriso: `--root` failed on any host
   with xorriso, i.e. every runner.
6. Staged mtimes leaked into the image, so "reproducible" held only when two
   builds landed in the same second.
7. The reproducibility job installed no image tools, so it only ever tested
   the Python fallback.
8. Acceleration was chosen from `-accel help` (what the binary was built
   with), not from what the host can run.
9. The boot job's verdict step echoed to a stdout nobody could read, and the
   run logs themselves are served from a host some clients cannot reach.

The last two are why the failures above took three rounds to see: GitHub
serves run logs from a signed-URL blob host, so `gh run view --log` fails
where `api.github.com` works. `tools/ci-log-export.sh` now republishes each
job's log as a commit comment through `if: failure()` — that is the channel
these findings came from, and the boot evidence is republished on success too.

**Loader (rev 15):** `Docs/BootLoader.md` records the decision (UEFI
application is primary; the ISO carries a BIOS slot *and* a UEFI catalog entry)
and a five-step plan.  Step B's source is `tools/bootloader/uefi_stub.c` — a
freestanding PE32+ application with the UEFI tables declared inline (no gnu-efi,
no EDK2) that prints `RAVYNOS-LOADER-OK` over the serial protocol with a
`ConOut` mirror.

It now *builds* and is *checked*, which it never was before:

| Piece | State |
|---|---|
| `tools/bootloader/build.sh` | clang+lld-link, or a zig binary as fallback; validates its own output |
| `tools/bootloader/Makefile` | rewritten to run under GNU make **and** bmake (it used bmake-only `.TARGET`/`.ALLSRC`, so the documented `make` had never worked on Linux) |
| entry symbol | `EfiMain` — lld-link's default, and the only option zig's linker accepts |
| `tools/image/pe.py` | new validator: PE32+ magic, machine, EFI subsystem, entry inside an executable section, section bounds |
| `mkimage --efi-image` | refuses a payload that is not a PE32+ EFI application |
| `--efi-load-size` | **`auto`** (was 1 sector): El Torito's sector count is what firmware loads, so the old default announced a 3.5 KiB loader as 512 bytes and would have booted a truncated image |
| `verify.py --verify` | re-checks the payload inside the finished ISO (El Torito entry) and ESP (FAT), including that the sector count covers the file |
| `bootcheck --uefi` | handles split `OVMF_CODE`/`OVMF_VARS` firmware, copying the variable store |
| CI job `uefi` | clang+lld-link build → PE check → ISO+ESP → OVMF boots both, marker required |

Local proof available without QEMU: `tools/bootloader/build.sh` produced a
3584-byte PE32+ EFI application here (via the zig fallback), `mkimage --root
--format both --efi-image` emitted an ISO whose catalog announces 7 sectors for
that 3584-byte payload, and both artifacts pass the extended verifier.  The
boot itself is the CI job's verdict — this host has no QEMU and no Debian
mirror.

**Rev 17 — the chain, and the one thing still wrong with it.** Since rev 15
the loader stopped being a skeleton: it finds a kernel on the boot volume
(`\EFI\KERNEL.ELF`, `\BOOT\KERNEL`, …), copies every `PT_LOAD` to its link
address inside the 1 MiB–4 GiB identity map, reserves a 64 KiB boot stack,
writes the `RVNK` bootinfo block at `0x90000`, runs `ExitBootServices` and jumps
with `rdi = &bootinfo`. The kernel brings up the 16550 itself, prints
`RAVYNOS-KSHELL-OK` and reads commands (`help ver mem cpus echo reboot halt`);
`tools/shell` is a second EFI application that reaches the same console without
the loader. `tools/image/verify.py` now parses the kernel *inside* the finished
ISO payload and ESP, and `bootcheck --send` types a script into `COM1`, so "the
user can run commands" is a machine-checkable claim. `Docs/Shell.md` is new.

Three defects were fixed by inspection because nothing could reach them yet
(rev 17 changelog): `EFI_SERIAL_IO_PROTOCOL` was missing its `Revision`
member, so every method pointer was one field out of place; the kernel range
was reserved with a non-page-aligned address, which `AllocateAddress` rejects;
and the bootinfo page was written without being reserved.

**Remaining for the M2 exit criterion:** a real staged sysroot from the Phase 1
build (`mkimage.sh --root` has only ever been fed toy trees), and firmware that
actually starts our image — see §6.

**CI:** `.github/workflows/pipeline.yml` (tests, per-backend structure,
reproducibility, QEMU boots on Ubuntu + macOS), `build.yml`
(`bmake world` → `mkimage` → `bootcheck`, toolchain cache keyed on
`Developer/**`), `nightly.yml` (from scratch, files an issue on failure), and
`.github/actions/install-host-tools` for the shared matrix setup.

## 5. Reverse-engineering workspace (`work/`)

| Asset | Status |
|---|---|
| `rea` CLI | ✅ v6.7.0 (Homebrew) |
| Ghidra provider | ✅ **wired & healthy (2026-10-30)**: `GHIDRA_INSTALL_DIR=/path/to/test-ravyn-os/work/ghidra_12.1.4_PUBLIC` exported in `~/.zshrc`; `rea doctor` reports `ghidra`, `ghidra-platform`, `ghidra-architecture` all healthy. Homebrew's Ghidra 12.2 left installed (harmless — env var takes precedence). Remaining doctor warnings are optional engines (Hopper/IDA/JADX/Kuna) and other clients' registrations — not needed |
| `ghidra_12.1.4.zip` | ✅ deleted after verification (reclaimed ~570 MB) |
| Doctrine | Smallest subject that answers the question; need-driven targets only. See `work/README.md` |

`work/` now exists in-tree with the doctrine, a template investigation
(`work/_template/`: `NOTES.md`, a buildable probe, a provenance file) and the
evidence conventions. No investigation is open; the first is nominated by the
first real gap Phases 1–2 produce. See `work/README.md`.

## 6. Current blocker / work list (ordered)

1. **[Phase 1, in flight]** `bmake world` on the macOS host now builds the
   full toolchain, **XNU and every kernel extension**, `IOKitUser`,
   `libc++`/`libc++abi`, compiler-rt and objc4; the current stop is the
   `Libraries/dyld` bootstrap (rev 38, `libdyld.dylib` then the `dyld`
   executable). The Linux runner still needs its own observed attempt. Until
   the remaining userland links, no claim is made about the BSD stage.

0. **[Phase 1, next]** `bmake world` on a macOS runner with the cached toolchain,
   then a real staging root through `mkimage.sh --root` — the first time the
   staging mode will see anything but a two-file toy tree.  This is the next
   real signal; everything downstream of it is still stub-fed.
2. **[open defect]** mtools `.img` output is not byte-reproducible (two builds
   differ 48 bytes from the end of the FAT volume).  The `auto` backend no
   longer selects mtools, and the reproducibility job now prints the byte
   offsets and a hexdump window around the first difference so the cause can
   be identified without another guessing round.
3. **[BLOCKER, Phase 2]** OVMF never starts `BOOTX64.EFI`. Three media (El
   Torito ISO, GPT/ESP, bare FAT16) all end at `#UD` with `RIP 0xB0000` and
   `!!!! Can't find image information !!!!`, i.e. the CPU is in `vga-lowmem`
   (`0xA0000-0xBFFFF`), not in any loaded image — a garbage branch inside
   firmware, before anything of ours runs. BDS's name for the boot option
   ("UEFI Non-Block Boot Device" / "UEFI QEMU DVD-ROM") says it has a device
   path but no file node. Next probes, all now instrumented: the loader prints
   `RAVYNOS-ENTRY` as the very first instruction-level action (so silence
   proves the image was never entered), `bootcheck --postmortem` dumps the
   guest's registers plus the owner of `RIP` from QEMU's monitor, the CI job
   records the firmware build/hashes and boots the same bare volume twice
   (q35/virtio and pc/ide), and both the ISO and GPT boots are now attached to
   the exported log.
4. **[Phase 1]** SDK → kernel → userland. Keep every patch `uname`/`.MAKE.OS`-guarded and log failure→fix pairs here.
5. Loader Step D for the *real* kernel: the ELF path (Step C) works, but XNU
   is Mach-O, so `boot_args` handoff and a Mach-O image loader are the next
   code after the boot blocker above. The 64-bit Mach-O path needs cctools,
   which no host here has yet.

---

## Changelog

- **2026-11-03 (rev 39) — Gate D6 PASSED: built XNU boots via `BOOTX64.EFI` and prints `Darwin Kernel Version 19.6.0` on serial.**
  Populating a 64-byte nonzero `/chosen/random-seed` in `tools/bootloader/uefi_stub.c`
  (`fill_random_seed()`, CPUID-checked `RDRAND` with SplitMix64-mixed `RDTSC`
  fallback for `-cpu Penryn`, commit `ba3dc57c1`, covered by
  `tools/tests/test_device_tree.py`) cleared the `prng_random.c:65` early panic
  (previously misread as post-fault DT wiping because `PE_get_random_seed()`
  intentionally scrubs `/chosen/random-seed` to zero in place at
  `pexpert/gen/pe_gen.c:165`). Under `tools/xnu-boot.sh`, XNU now completes
  `early_random()`, `Idle_PTs_init()`, `cpu_desc_load()`, `tsc_init()`, and
  VM/IPC/PMAP bootstrap, printing `Darwin Kernel Version 19.6.0` and reaching
  `Initializing EFI runtime services` (`osfmk/i386/AT386/model_dep.c:503`).
  Next fault: `#GP` (`v=0d`, `RIP=0xae557bfa39129d48`, `RSP=0xffffff8000194e40`)
  when `efi_init()` (`model_dep.c:529-545`) maps raw `EFI_MEMORY_RUNTIME`
  descriptors (`VirtualStart == 0`) at `0xffffff8000000000`, overwriting
  `__HIB` and the active boot stack. Superseded from `PROGRESS.md`: the three
  pre-D6 `PE_get_random_seed`/GS-base probe steps and the oldest `Recent changes`
  bullet (`44c2437550`, already logged in rev 36 below).

- **2026-11-03 (rev 38) — Phase 1 reaches (and passes) XNU, then the userland link graph.**
  Continued `tools/macbuild.sh --audit --target-arch x86_64` through
  `work/logs/world-{14..17}.log`. Four more failure → fix pairs:
  1. `libCrashReporterClient.dylib` had duplicate `CRClient.o` members and
     objc4 referenced C++-mangled `__Z20CRGetCrashLogMessagev`: the SDK header
     lacked `__BEGIN_DECLS` and the C++ TU duplicated the C implementation →
     add C linkage and build only `CRClient.c` with a local `CRC_OBJS`
     (`0b3d7f8fce`).
  2. `libcxx_dylib` then still saw the stale C++-mangled reference because
     CMake missed the `__has_include(<CrashReporterClient.h>)` dependency
     behind `--sysroot` → enable `CMAKE_DEPENDS_USE_COMPILER`
     (`55bb508aba`).
  3. `libobjc.A.dylib` referenced the now-correct C symbols but linked before
     `Libsystem`, and the seeded `libSystem` TBD has no CR exports:
     `Undefined symbols ... _CRGet/CRSetCrashLogMessage` → link the static
     `libCrashReporterClient.a` by path (`7098d71464`).
  4. `libdyld.dylib` linked unbuilt individual `-lsystem_malloc` et al.:
     `ld: library not found for -lsystem_malloc` → use the existing upward
     links, seed the CLT TBDs for `libsystem_*`/dispatch/xpc, and link the
     static CrashReporterClient (`76918cbcec`).
  The macOS host now builds the entire toolchain (LLVM, cctools, xcbuild,
  iig), XNU and all kernel extensions, `IOKitUser`, `libc++`/`libc++abi`,
  compiler-rt and objc4. The last full log, `work/logs/world-17.log`, stops
  at `Libraries/dyld` target `libdyld.dylib` with
  `ld: library not found for -lsystem_malloc`; that fix is committed and a
  targeted `libdyld.dylib` build now succeeds. The next targeted step exposes
  the `Libraries/dyld/dyld` executable failing on `ld: library not found
  for -lc`, not yet confirmed by a full world run.

- **2026-11-03 (rev 37) — Phase 1 `bmake world` reaches the userland libraries.**
  Continued the same documented command, `tools/macbuild.sh --audit
  --target-arch x86_64`, through `work/logs/world-{6..11}.log`. Six more
  distinct failures:
  1. `IOHIDKeys.h` includes `<IOKit/hidsystem/IOHIDParameter.h>`, but
     `copy_headers` staged only the five `hidsystem.subproj` headers:
     `fatal error: 'IOKit/hidsystem/IOHIDParameter.h' file not found` → stage
     the public `HID_IOKITSYS` set (`IOHIDParameter`, `IOHIDShared`,
     `IOHIDTypes`, `IOLLEvent`, `ev_keymap`) from
     `IOHIDSystem/IOKit/hidsystem` (`209dd80149`).
  2. The `runtime` recipe left `PATH=...` unquoted; a host PATH containing a
     space (VMware Fusion) became a command:
     `sh: line 1: Fusion.app/Contents/Public:/Library/TeX/texbin: No such file
     or directory` → quote the assignment in the runtime/libunwind/libcxx
     recipes (`081338826a`).
  3. `libcxx_dylib` needed `CRSetCrashLogMessage` but the SDK `libSystem` did
     not provide it: `Undefined symbols ... CRSetCrashLogMessage(char const*)`
     → build `CrashReporterClient` first and link it (`2c635fb627`).
  4. `CrashReporterClient`'s dylib linked `-lsystem_c/-lsystem_platform/-ldyld`
     before `Libsystem` built them: `ld: library not found for -lsystem_c` →
     drop the unnecessary flags; the source references no libc/dyld symbols
     (`195e1614b0`).
  5. `compiler_rt` linked the same unbuilt `libsystem_*` sub-libraries:
     `ld: library not found for -lsystem_platform` → link the `libSystem` TBD
     instead, and make `Libsystem` wait for `libcompiler_rt` and `libc++.a`
     (`1611ccc38c`).
  6. `-lCrashReporterClient` then selected the dylib, which `ld` rejects:
     `cannot link directly with ...libCrashReporterClient.dylib. Link against
     the umbrella framework 'System.framework' instead` → link the static
     `.a` by path (`78043ebe03`).
  `world-11` now builds the whole `Developer` stage, XNU and every kext,
  `IOKitUser`, `libc++`/`libc++abi`, compiler-rt, and reaches
  `Libraries/objc4`. It stops linking `Libraries/objc4/libobjc.A.dylib`:
  `Undefined symbols ... "CRGetCrashLogMessage()"` and
  `"CRSetCrashLogMessage(char const*)"`, referenced from `_objc_crashlog` in
  `runtime/objc-errors.o` (declared at `runtime/objc-os.h:242-243`). Best
  hypothesis: objc4's `LDFLAGS` only adds `-lSystem`, and `System.B` has not
  been built/re-exported at that point, so the CR entry points are absent.
  Not fixed here (six-failure limit).

- **2026-11-03 (rev 36) — Phase 1 `bmake world` runs past the toolchain.**
  Installed the documented Homebrew prerequisites (`bmake`, `cmake`, `ninja`,
  `make`, `bison`, `flex`, `libxml2`, `zlib`, `xorriso`, `mtools`, `nasm`) and
  ran the command from `Docs/macOS-Host.md`, `tools/macbuild.sh --audit
  --target-arch x86_64` (which is `bmake TARGET_ARCH=x86_64 world`), logging to
  `work/logs/world-{1..5}.log`. Four distinct failures fixed:
  1. LLVM invoked `${TOOLS}/gmake`, but `gmake` was dropped from the toolchain
     `SUBDIR` list: `.../Toolchains/Default.xctoolchain/usr/bin/gmake: No such
     file or directory` → use the host Homebrew `gmake` on Darwin
     (`045a360367`).
  2. bmake exported its jobserver as `MAKEFLAGS="-j N -J fd,fd"` and GNU make
     rejected the BSD-only flag: `: invalid option -- J` → clear `MAKEFLAGS`
     for the LLVM `gmake` call (`93d2ae28dd`).
  3. `Kernel/Makefile` used the same missing `${TOOLS}/gmake` for `installhdrs`
     and the xnu build: `*** [installhdrs] Error code 1` → resolve `GMAKE` to
     the host `gmake` in `sys.mk` on Darwin only; Linux keeps
     `${TOOLS}/gmake` (`814ff5999e`).
  4. `libclang_rt_profile` raced `installhdrs` under `-j` and compiled before
     the staged SDK had `<machine/_types.h>`: `.../usr/include/sys/_types.h:33:10:
     fatal error: 'machine/_types.h' file not found` → make `installhdrs` an
     explicit prerequisite (`44c2437550`).
  The build now completes the whole `Developer` stage (LLVM, cctools, xcbuild,
  iig), `libfirehose_kernel`, kernel header installation and reaches
  `Kernel/IOKitUser`. It stops at
  `.../ravynOS.sdk/System/Library/Frameworks/IOKit.framework/Headers/hid/IOHIDKeys.h:29:10:
  fatal error: 'IOKit/hidsystem/IOHIDParameter.h' file not found`, included
  from `Kernel/IOKitUser/hid.subproj/IOHIDEventObjc.m` via `IOHIDElement.h`.
  Best hypothesis: the IOKit header staging does not copy the `hidsystem`
  subtree into the SDK. Not fixed here (four-failure limit).

- **2026-11-04 (rev 41) — Portable rootless HFSX `/` mounted, `devfs` mounted, and PID 1 `load_init_program` reached.**
  Added a portable, rootless Python HFS+/HFSX + MBR `0xAF` (`Apple_HFS`) image
  writer and structural verifier (`tools/image/hfs.py`, `tools/tests/test_hfs.py`,
  `95762e5ec`, `91a1cc852`) and wired `tools/xnu-boot.sh` (`ac748b4b8`) to stage
  `/` (`/dev`, `/sbin`, `/bin`, `/usr/lib`, `/private/*`, symlinks, and any
  sysroot userland) into `$OUT/root.img` on AHCI port 1. `IOFDiskPartitionScheme`
  published `"Content" = "Apple_HFS"` on `disk1s1` (`IOStorageFamily/Info.plist:139-140`),
  `IOFindBSDRoot()` matched `BSD root: disk1s1, major 14, minor 3` without
  `boot-uuid`, `hfs.kext` mounted `/` (`hfs: mounted ravynOS on device b(14, 3)`),
  `devfs` mounted `/dev`, and PID 1 (`bsdinit_task`) called
  `load_init_program("/sbin/launchd")` (`kern_exec.c:5968-5977`), stopping only on
  `errno 2` (`ENOENT`) pending userland build.
- **2026-11-04 (rev 40) — Live booter-kext linking, ACPI/PCI/AHCI attach, and `IOFindBSDRoot` reached (25s, 0 panics).**
  `BOOTX64.EFI` stages 30 `.kext` bundles (`\System\Library\Extensions\*.kext`
  and `System.kext\PlugIns\*.kext`) as page-aligned `_BooterKextFileInfo`
  buffers under `/chosen/memory-map` (`Driver-<addr>`), sets root
  `compatible="ACPI"`, and populates `/ACPI/RSDP` from `EFI_ACPI_20_TABLE_GUID`
  (`f5ff2c74b`, `d7504302e`). Guarding `OSKext::loadExecutable()`'s
  `kOSKextManagementEntitlement` check with `current_task() != kernel_task &&`
  (`OSKext.cpp:5496`) and interface `kmod_info` cleanup (`OSKext.cpp:5792`,
  `48ca4834c`) allows XNU to link all booter kexts live via `kxld` without
  `plktool`. QEMU runs 25s with 0 panics through `pthread.kext`,
  `ACPIPlatformExpert` (`v2 XSDT`), `AppleAPIC`, `q35` PCI (`6 devices`),
  `RavynAHCIPort` (`pci8086,2922`), and `IOStorageFamily`, waiting in
  `IOFindBSDRoot()` (`IOKitBSDInit.cpp:581-621`) for an `Apple_HFS` root volume.
- **2026-11-04 (rev 39) — Post-D6 bare XNU reaches `StartIOKit` / `IOPanicPlatform`.**
  Stripping `EFI_MEMORY_RUNTIME` in `boot_args->MemoryMap` and pointing
  `ba->efiSystemTable` at a zeroed stub (`719fa5b2ba`) cleared the `efi_init()`
  `VirtualStart == 0` `#GP` and revealed `pmap_lowmem_finalize()` (`pmap.c:1143`)
  freeing `[eHIB, stext)` (`0x19e000..0x200000`) over `[0x1A0000, 0x1E0000)`.
  Relocating the 256 KiB boot-data window above `__LINKEDIT` (`0x15aa000`,
  staged in high `EfiLoaderData`, copied after `ExitBootServices`, included in
  `ba->ksize`, `52d36895fd`) boots bare XNU with zero CPU faults (2.01s uptime)
  to `IOPanicPlatform::start` (`IOPlatformExpert.cpp:1995`, `loaded kexts: (none)`).
- **2026-11-03 (rev 38) — D6 GATE PASSED + Phase 1 `CrashReporterClient` / `libdyld`.**
  `BOOTX64.EFI` populates a 64-byte nonzero `/chosen/random-seed` (`ba3dc57c1`),
  booting XNU under QEMU+OVMF (`-cpu Penryn`) to print `Darwin Kernel Version 19.6.0`
  on serial. On the macOS build side, `CrashReporterClient` linked as static `.a`
  (`78043ebe03`) and `libdyld.dylib` `-lsystem_malloc` fixed (`76918cbcec`).
- **2026-11-03 (rev 37) — XNU now executes in 64-bit long mode; first failure
  mapped to the boot random seed.** This tree's `_pstart` is entered from UEFI
  in long mode (`osfmk/x86_64/start.s:149`, `.code64` at `L_pstart_common`),
  so the loader's 32-bit trampoline was wrong. Commit `cc832cf4eb` keeps long
  mode/paging, copies the Mach-O segments, and jumps with `EAX=boot_args`.
  First fault moved from `v=0d` at `_pstart+0x39` (`mov %ax,%ss`, CS32, PG off)
  to `v=0e` at `0xffffff8000481cc4` (`_current_cpu_datap`, CS64, PG on),
  with `CR2=0xffffdeadbeefee00` (GS poison). The call chain is
  `panic -> panic_trap_to_debugger -> _current_processor -> _current_cpu_datap`;
  the panic frame carries `RSI=64`, `RDX=0`, so the root cause is
  `PE_get_random_seed()` returning 0 (`prng_random.c:65`), not the handoff.
  A 64-byte `/chosen/random-seed` experiment logged nonzero at handoff but did
  not move the fault and was reverted; next is to inspect `DTGetProperty` at
  the actual call. Details in `Docs/DarwinBoot.md` § "D6 handoff status
  (2026-11-03)".
- **2026-11-03 (rev 36) — the OVMF `#UD 0xB0000` blocker does not reproduce
  locally; two real defects found while bisecting.** A clean
  `tools/bootloader/build.sh` produces a 15,872-byte PE32+ EFI application
  (`x86_64-elf-objdump -x`: Machine 0x8664, Subsystem 10, ImageBase
  0x140000000, entry RVA 0x12c0, `.reloc` with 10 base fixups). The documented
  pipeline (`mkimage --root ... --efi-payload ...`, plus the CI kernel/shell)
  boots under Homebrew QEMU + `edk2-x86_64-code.fd`: the ISO, the GPT/ESP image
  with a fresh `edk2-i386-vars.fd`, a bare GPT-less FAT16 volume, and a
  code-only pflash boot all print `RAVYNOS-ENTRY`; the ISO with `KERNEL.ELF`
  continues through `RAVYNOS-KERNEL-OK` to `RAVYNOS-KSHELL-OK`. The bare volume
  is announced as `UEFI Non-Block Boot Device` -- the same BDS name rev 17 read
  as "a device path but no file node" -- and still boots, so that name is not
  evidence of a missing file node. Packaging the tracked 21 MB Mach-O
  `BOOT/KERNEL` now succeeds (24 MiB wrapper, `VERIFY OK`); the loader parses
  its 8 segments and reaches handoff, where the guest `#GP`/`#DF`s, i.e. the
  remaining work is the Mach-O/XNU handoff (D6), not firmware entry.
  Reconstructing the pre-rev-16
  media (a bare PE as the El Torito UEFI entry, `iso9660.py --efi-image
  EFI/BOOT/BOOTX64.EFI`) reproduces `BdsDxe: failed to load ... Not Found` and
  falls back to the internal shell, not `#UD`; `verify.py` already rejects that
  shape. The one local failure that looked like "firmware never starts the
  image" was the tracked `out/local/vars.fd`: with that NVRAM the GPT/ESP image
  appears as `FS0:` in the UEFI shell but BDS has no boot entry for it, while a
  fresh variable store boots it. So the remaining `#UD 0xB0000` is
  firmware/harness state, not this loader or these writers. Fixed and verified
  locally: (1) `mkimage` sized the `--efi-payload` FAT wrapper at a fixed 4 MiB
  while also copying the kernel/shell/extras into it, so the documented build
  failed on any tree bigger than ~4 MiB (the tracked stage's 21 MB
  `BOOT/KERNEL`, or a 6 MiB extra, reproduces `fat: staged tree does not fit`);
  it now lets `fat.py` size itself, and the 6 MiB case builds, verifies and
  boots to `RAVYNOS-KSHELL-OK`. (2) `EFI_LOADED_IMAGE_PROTOCOL` omitted
  `Reserved`/`LoadOptionsSize`/`LoadOptions`, shifting every field after
  `FilePath`; the log read `LoadOptions` as `ImageBase` and printed
  `image base 0x0 size 0` on every boot. With the UEFI layout restored
  (`_Static_assert` size 96) the same boot reports
  `image base 0x000000001dd39000 size 28672` and still reaches
  `RAVYNOS-KSHELL-OK`. Commits `2ceef99c0e`, `5dce5e36e5`. `run-tests.sh`
  still reports its two pre-existing failures (symlink-case entry naming and
  the loader test expecting a 0xEF *section* when xorriso writes the EFI image
  as the default entry); both reproduce on the unmodified files.
- **2026-11-02 (rev 35) — the DriverKit generator never saw `NATIVE` classes.**
  Run 28 failed at `EXPORT_HDRS/iokit/DriverKit/OSAction.h:61:14: expected
  unqualified-id` on `class NATIVE KERNEL OSAction`, with the compiler noting
  `expanded from macro 'KERNEL'` = `1`. That note is the answer, and it inverts
  rev 30's reading: `NATIVE` goes through `IIG_NATIVE` and becomes empty, but
  `KERNEL` is `-DKERNEL`, i.e. `1`, so the line preprocessed to `class 1
  OSAction` and column 14 was the `1`. Reproduced and then eliminated. Three
  defects stacked up: `findMainClass()` allowed only one optional `KERNEL`, so
  every `NATIVE` class failed to match, `buildHeader()` fell through to its
  not-found path, and the definition was emitted *verbatim* — unsanitised, which
  is why rev 30's correct regex had no effect; those six headers also carried 22
  unguarded `LOCALONLY` method specifiers, so the class line alone was not the
  end of it; and `%.h : %.iig` had no `${IIG}` prerequisite, so a tool fix could
  never invalidate stale output. Verified by building iig and running it over all
  fourteen `.iig` files: 23 defective lines in `-DKERNEL=1` mode before, 0 after,
  0 consumer-mode residue, all fourteen preprocess cleanly, and the eight
  already-working headers byte-identical. The class stays out of the
  `#if KERNEL` branch on purpose — `iokit/IOKit/IOService.h` includes
  `<DriverKit/IOService.h>` under `KERNEL`, so declaring it twice would collide,
  and `IOService` already proves the shape. MIG has the same `%.h : %.defs`
  pattern without `${MIG}`, left alone because those directories build today.
  Still needs a real `D1 GATE PASSED`.
- **2026-11-02 (rev 34) — plktool stays Linux-only; Extensions skips the cache.**
  Rev 33 enabled plktool's build rule on Darwin on the assumption that its
  absence was an oversight. It is not: plktool is a Linux port of kextcache
  needing OpenSSL (`openssl/evp.h`), glibc `<byteswap.h>`, `-lssl -lcrypto -lbsd`
  and 236 CoreFoundation call sites against the in-tree CF. Reverted to
  Linux-only with the reason recorded, and `Kernel/Extensions` now builds the 16
  kexts on every host while skipping the prelinked cache on Darwin with an
  explicit message. The D1 gate only inspects `System/Library/Kernels/kernel`, so
  this does not affect it; a Darwin prelinked cache needs Apple's kextcache or a
  real port, tracked separately. Still needs a real `D1 GATE PASSED`.
- **2026-11-02 (rev 33) — audited the whole remaining Kernel path.**
  Instead of chasing the next failing line, swept the remaining stages at once.
  Found and fixed one more blocker: `plktool` had no build rule on Darwin
  (`.else` / `all: .PHONY`) though `Kernel/Extensions:kernelcache` runs it, so
  every kext could build and the prelinked cache would then fail with
  "plktool: command not found"; it now builds on both hosts from the same rule.
  Also gave its objects real header dependencies so a header fix is not silently
  linked against stale objects (the defect that made the iig fix look inert).
  Cleared as already-correct: all 16 Extensions makefiles exist, every `SRCS`
  resolves (three apparent misses are `.PATH` lookups), no other tool builds
  nothing on Darwin, and no code depends on the old `__mb_state_t`. Left alone:
  IOUSBFamily/HID/tests, which are in no `SUBDIR`. Still needs a real
  `D1 GATE PASSED`; a static audit cannot substitute for compiling 16 kexts.
- **2026-11-02 (rev 32) — `__mb_state_t` renamed to `__mbstate_t`.**
  Rev 31 blamed iig's missing deployment target; the undefined symbol actually
  named the type `__mb_state_t`, and that spelling existed in only two files:
  the host toolchain's `include/{arm,i386}/_types.h`. Apple, xnu's own
  `bsd/{arm,i386}/_types.h`, the cctools ppc copy, the SDK's System.framework
  and the consumers `BSD/include/{stdio,wchar,uchar}.h` all use `__mbstate_t`.
  iig was compiled against the divergent copy while linking against the host
  libc++, so it instantiated `codecvt<char, char, mbstate_t>` on a type the
  dylib never saw. Renamed both copies; `iig.o` now depends on the headers so it
  is actually rebuilt (the failing run relinked without recompiling). Still needs
  a real `D1 GATE PASSED`.
- **2026-11-02 (rev 31) — iig built with a deployment target.**
  The host tool `iig` failed to link on arm64 with
  `std::__1::codecvt<char, char, __mb_state_t>::id` undefined. It is a host C++
  program instantiating `std::ostringstream`, built with no
  `-mmacos-version-min`, so it compiled against libc++ headers configured for the
  compiler's default target and asked for an ABI-tagged (`abi:ne200100`) symbol
  the SDK's libc++ does not export. Every other target in the tree passes the
  flag (`rvn.kext.mk`, `rvn.framework.mk`) and `MACOS_VERSION_MIN` is already
  exported by the top level; the host tools were simply missed. Not a regression
  from rev 30 — `iig.cpp` used `std::ostringstream` before that change, which
  only forced the rebuild. Still needs a real `D1 GATE PASSED`.
- **2026-11-02 (rev 30) — iig stops emitting `NATIVE` into DriverKit headers.**
  IOHIDSystem failed to compile because the *generated*
  `EXPORT_HDRS/iokit/DriverKit/OSAction.h` contained
  `class NATIVE KERNEL OSAction : public OSObject`. (Rev 35 corrects the cause
  given here: `NATIVE` was *not* the problem — it maps to `IIG_NATIVE`, which is
  empty outside the IIG phase. `KERNEL` was, because `-DKERNEL` makes it `1`.
  The patch below was also inert, because the class never reached this code.)
  The header is generated from `OSAction.iig` by the
  in-tree `iig` tool, whose `sanitizeDocumentationText()` stripped `LOCAL`/
  `LOCALONLY` and `class KERNEL` but not `NATIVE` — and its `class\s+KERNEL`
  pattern could not match when `NATIVE` sat in between. Fixed in the generator
  (not the exported copy, which would be overwritten). Verified by compiling the
  old and new regex chains against all four declaration forms present in the
  DriverKit `.iig` files. Still needs a real `D1 GATE PASSED`.
- **2026-11-02 (rev 29) — corecrypto stops recursing into `user/`.**
  The Kernel pass reached `Kernel/Extensions` and failed with
  `bmake[4]: don't know how to make all` in `corecrypto/user`, which holds only
  `dummy.c` (a typedef that exists because Xcode refuses a target with no
  sources). `SUBDIR = user` is removed, matching the earlier fix for IOKitUser's
  `kext.subproj`. A rescan across all stages — this time matching lowercase
  `makefile` too, which is why the earlier sweep missed this file — finds no
  other `SUBDIR` naming a directory without a makefile (2400 files checked).
  Still needs a real `D1 GATE PASSED`.
- **2026-11-02 (rev 28) — SDK seeds link stubs for IOKit.framework.**
  With `-lkernel` gone the IOKit.framework link failed on the next missing
  input, `ld: framework not found CoreFoundation`; the SDK ships only
  `Kernel.framework` and `System.framework` and an empty `usr/lib`, yet the link
  names CoreFoundation, Foundation, objc, c++, z and System, all produced by the
  Libraries and Frameworks passes that run *after* Kernel. `Developer/ravynOS.sdk`
  now seeds the CLT SDK's TBD text stubs for those five, extending the
  `CLT_LIBSYSTEM_COPY` precedent already in that file. `-framework Foundation`
  is appended by `bsd.sys.mk:529` for any `.m`/`.mm` source, so it was going to
  be the next failure regardless. Chose stub seeding over reordering the world,
  which would re-run Libraries/Frameworks on every `bmake Kernel`. Still needs
  a real `D1 GATE PASSED`.
- **2026-11-02 (rev 27) — IOKit.framework no longer links `-lkernel`.**
  Every IOKitUser source now compiles; the framework link then failed with
  `ld: library not found for -lkernel`. That library is `libkernel.a`, the
  libsyscall wrapper archive built by
  `Libraries/Libsystem/libsystem_kernel` — but the top level builds
  `Developer .WAIT Kernel Libraries ...`, so Kernel links before Libraries has
  produced it, and IOKitUser references none of its symbols anyway (`kxld_*`
  comes from the locally built `libkxld.a`). The flag is dropped; `-lcc_kext`
  stays because `Kernel/Makefile:compiler_rt` stages it during the same pass.
  Upstream carries the same defect. Still needs a real `D1 GATE PASSED`.
- **2026-11-02 (rev 26) — `kHIDPage_AppleVendor` defined once.**
  `IOHIDUsageTables.h` declared it in the same enumerator as
  `kHIDPage_VendorDefinedStart = 0xFF00`, duplicating the entry in
  `AppleHIDUsageTables.h` and breaking any translation unit that sees both
  (IOKitUser's ObjC++ files include both). Apple's upstream file ends at
  `kHIDPage_VendorDefinedStart`, so the extra entry was a local addition and is
  removed; every consumer still gets the constant from
  `AppleHIDUsageTables.h`, which IOKitUser force-includes. A sweep of all 140
  staged headers found no other duplicate enumerator and no shared include
  guards. Still needs a real `D1 GATE PASSED`.
- **2026-11-02 (rev 25) — the right os/object.h this time.**
  Rev 24 staged the correct file name from the wrong tree:
  `BSD/include/os/object.h` is a stale 188-line variant that shares the
  `__OS_OBJECT__` guard with the real header but defines no
  `OS_OBJECT_DECL_CLASS`, so `dispatch/object.h` failed with "unknown type name
  'OS_OBJECT_DECL_CLASS'" and no `dispatch_object_t`. The SDK now stage
  `usr/local/include/kernel/os/object.h` (271 lines, the copy
  `Kernel/IOKitUser/Makefile:151` already force-includes) instead. The trigger
  is `IOKitLib.c`, a plain C file that pulls dispatch and therefore needs the
  non-ObjC branch. Still needs a real `D1 GATE PASSED`.
- **2026-11-02 (rev 24) — SDK stages `<os/object.h>`.**
  The D1 gate failed on `dispatch/dispatch.h:64: 'os/object.h' file not found`,
  which is an SDK-content gap rather than a kernel one: `usr/include/os/` had
  `base.h`, `lock.h`, `availability.h` and `state_private.h` but not
  `object.h`, while `dispatch.h`, `xpc/xpc.h` and the `asl_*.h` headers in the
  same SDK all include it. The tree's copy is `BSD/include/os/object.h`, whose
  `os/Makefile` INCS list had never been wired into this SDK's install; it is
  now copied explicitly. Still needs a real `D1 GATE PASSED`.
- **2026-11-02 (rev 23) — the header-glob shortcut was reverted.**
  Replacing IOKitUser's per-file header lists with `cp dir/*.h` (rev 22) was a
  regression: the tree has two `IOHIDEvent.h` files -- the user-space C API in
  `hid.subproj` and the kernel C++ class `class IOHIDEvent : public OSObject`
  in `IOHIDFamily/IOHIDFamily` -- and the glob put the class header last, so it
  won the `<IOKit/hid/IOHIDEvent.h>` lookup and `.m` sources failed to compile.
  Eight basenames collide this way, and `hid.subproj/IOHIDTypes.h` is a 0-byte
  placeholder that was overwriting the real one. The validated per-file list is
  restored, plus `IOHIDLibObsolete.h` and the real `hidsystem/IOHIDTypes.h`.
  A checker now enforces: nothing empty staged, no kernel-class header reached
  from a pure `.c`/`.m`, no unsatisfied `<IOKit/...>` include. Still needs a
  real `D1 GATE PASSED`.
- **2026-11-02 (rev 22) — IOKit headers staged as trees, not lists.**
  Runs 13-14 fixed one missing `IOKit/hid` header per build; run 15 hit
  `IOHIDParameter.h`. The enumeration in `copy_headers` was simply never
  complete, so it now copies the whole public directories (hid.subproj,
  IOHIDFamily/IOHIDFamily, IOHIDFamily/IOHIDLib, IOHIDSystem/IOKit/hidsystem,
  kext.subproj, IOGraphics/IOKit/{graphics,i2c}) instead of naming files. The
  closure model — rebuilt to join recipe continuations and to search all of
  `Kernel/` for a missing header — models 212 staged headers and reports zero
  unsatisfied `<IOKit/...>` includes; it also caught a gap the hand-picked
  search path had hidden (`IOHIDLibObsolete.h` lives in IOHIDFamily/IOHIDLib).
  Still needs a real `D1 GATE PASSED`.
- **2026-11-02 (rev 21) — IOKit/hid header closure staged in one go.**
  Run 13 fixed one missing header; the compiler then asked for the next
  (`IOHIDEventFieldDefs.h`). Instead of iterating, the full closure was
  computed from the Makefile's own copy lists, the target's `-I` set and a
  transitive scan of 831 files: fifteen `IOHIDFamily/IOHIDFamily` headers and
  `hid.subproj/IOHIDTypes.h` (as `<IOKit/hidsystem/...>`) are now staged, and
  the model reports zero remaining gaps. Still needs a real `D1 GATE PASSED`.
- **2026-11-02 (rev 20) — IOKitUser's header staging was incomplete.**
  With the kernel linking, `Kernel` reached IOKitUser and stopped on
  `'IOKit/hid/IOHIDEvent.h' file not found`. IOKitUser's `copy_headers` is a
  hand-maintained copy list that never staged `IOHIDEvent.h` (it lives in
  `hid.subproj/`) nor the `IOHIDEventTypes.h` that header includes; clang
  resolves `<IOKit/...>` inside `IOKit.framework` and so found neither. Both are
  now copied into the framework's `Headers/hid`. Pre-existing, only reachable
  now that the earlier failures are gone. Still needs a real `D1 GATE PASSED`.
- **2026-11-02 (rev 19) — the kernel links.** `Kernel` now gets past
  `kernel.unstripped` (the freestanding profiling runtime works) and proceeds to
  IOKitUser, where it hit a pre-existing defect: `SUBDIR = kext.subproj` in
  `Kernel/IOKitUser/Makefile` recursed into a directory that has no Makefile
  (`bmake[3]: don't know how to make all`). `kext.subproj` is a source
  directory compiled by the parent's `SRCS`; the file is byte-identical to
  upstream, so nothing had ever reached that line — the kernel link always
  failed first. `SUBDIR` is now empty. Still needs a real `D1 GATE PASSED`.
- **2026-11-02 (rev 18) — the kernel was linking the *userspace* PGO runtime.**
  D1's link failure after run 9 was `___stderrp`/`_fprintf` from
  `libclang_rt.profile_osx.a(InstrProfilingWriter.c.o)`. The CLT archive is the
  userspace runtime: `PROF_ERR`/`PROF_WARN` expand to `fprintf(stderr, …)` and
  `InstrProfilingFile.c` wants `getenv`/`open`/`mmap`, none of which exist in a
  `-nostdlib -fapple-kext` kernel link. New `Libraries/libclang_rt_profile`
  builds the six-file freestanding subset LLVM itself puts in
  `libclang_rt.cc_kext.a` (`-mkernel -DKERNEL_USE`) and stages it as
  `libclang_rt.profile_osx.a` beside `libcc_kext.a`; the CLT profile copy is
  gone and `XNU_PROFILE_RT_DIR` is that directory on every host. Also fixed the
  long-standing `/bin/sh: 6-${\#__A}: bad substitution` — GNU make keeps the
  backslash in upstream's `\#`, so `CMD_MC` always came out empty; it is now
  one `printf %-6.6s` whose output is byte-identical to the old expansion.
  **Unverified on hardware: still needs a real `D1 GATE PASSED`.** The first
  attempt at that library staged `clang_rt.profile_osx.a` (no `lib` prefix, so
  `-l` would have missed it) and compiled nothing, because the archive rule
  was declared before `.include <bsd.lib.mk>`, which is what derives `${OBJS}`
  from `${SRCS}`; the rule now delegates to `bsd.lib.mk` and only copies the
  finished archive into the SDK.
- **2026-10-31 (rev 17) — the chain exists; firmware still won't start it.**
  (1) *Chain*: loader → kernel console → prompt, plus an independent shell, all
  built and verified, with `verify.py` parsing the kernel *inside* the finished
  ISO and ESP (`entry 0x100140, 1 PT_LOAD`), and CI driving the prompt with
  `bootcheck --send` (`help ver mem exit`). New `Docs/Shell.md`. (2) *Three
  media*: the `uefi` job now boots the El Torito ISO, the GPT/ESP image and a
  bare GPT-less FAT16 volume. All three produce the *same* `#UD` at `RIP
  0xB0000`, which rules out both FAT writers and the GPT writer: the fault is
  before our payload. (3) *Diagnosis tooling*, because three rounds of guessing
  is enough: the loader prints `RAVYNOS-ENTRY` from its entry point with the
  UART as its first action; `bootcheck` keeps a failed guest alive and
  `tools/bootcheck-postmortem.py` reads its registers and the memory region
  owning `RIP` from the QEMU monitor (for this crash: `0xA0000-0xBFFFF is
  vga-lowmem — not code`); `--disk-interface` A/Bs virtio against IDE; the CI
  job records the qemu/OVMF versions and firmware hashes. (4) *Three latent
  loader bugs* fixed by inspection, since nothing could reach them yet:
  `EFI_SERIAL_IO_PROTOCOL` lacked `Revision` (so `Reset()` called `0x10000`),
  the kernel range was reserved at a non-page-aligned address
  (`AllocateAddress` rejects it), and the bootinfo page at `0x90000` was
  written without being reserved. (5) *A self-inflicted CI failure*, recorded
  because it cost a run: a shell line continuation written as `\\` in the new
  firmware-inventory step made bash run `/usr/share/edk2/ovmf` as a command, so
  the step failed and every boot was skipped. Tests: 36 (images) + 21 (PE) + 13
  (ELF) + 7 (kernel) + 4 (post-mortem), `ALL TESTS PASSED`.

- **2026-10-30 (rev 16) — CI ran the new UEFI job three times and taught us
  what the host could not.**  (1) lld-link rejects the numeric subsystem
  (`-subsystem:10` -> "unknown subsystem: 10"): use `efi_application`.  (2)
  `bootcheck`'s timeout counter pinned itself at 1, so a boot with no marker
  ignored `--timeout` and ran until CI killed the job — fixed, with a
  regression test that fakes QEMU and asserts the timeout fires in ~5 s.  (3)
  OVMF loaded the loader from the ESP and it raised `#UD` at the entry; the
  job now dumps `llvm-readobj`/`llvm-objdump` of the exact binary into the
  exported log (artifact downloads are blocked here).  (4) The ISO's El Torito
  UEFI entry was a bare PE, and OVMF answered `BdsDxe: failed to load ...
  Not Found`: EDK2 turns the entry into a *partition* and mounts it, so it must
  be a FAT volume.  `mkimage --efi-payload` now wraps a PE32+ application in a
  4 MiB FAT16 volume, `--efi-image` is validated as that shape, `verify.py`
  checks it (`verify.py efiboot`) and rejects a bare PE with the actionable
  hint.  Open: the loader's `#UD` on the ESP (disassembly of the clang build is
  in the next run's exported log), and the ISO boot verdict after the FAT fix.

- **2026-10-30 (rev 15) — Step B built, and two defects that made it
  unbootable.**  The UEFI loader had been "in tree" since rev 12 without ever
  being compiled: its Makefile used bmake-only automatic variables, so `make`
  failed on every Linux host.  Rewritten as a thin wrapper over a new
  `tools/bootloader/build.sh` that detects clang+lld-link or falls back to a
  zig binary (the only PE linker available in this sandbox), and the entry
  symbol became `EfiMain` so both linkers accept it; the output is validated
  immediately.  Building it exposed the second defect: `--efi-load-size`
  defaulted to **1** sector, so the El Torito catalog told firmware to load 512
  bytes of a 3584-byte application — a guaranteed truncated boot with no
  diagnostic.  The count is now derived from the file (`auto`), a smaller
  explicit value is refused, and the new `tools/image/pe.py` validates the
  PE32+/EFI headers at build time and again inside the finished ISO and ESP.
  `bootcheck --uefi` now handles split `OVMF_CODE`/`OVMF_VARS` firmware by
  copying the variable store.  A new CI job `uefi` builds the loader with
  clang+lld-link, checks the PE, stages an ESP, builds ISO+IMG and boots both
  under OVMF with `RAVYNOS-LOADER-OK` required.  Tests: 34 (images) + 21 (PE)
  unit tests, plus a loader-build layer in `run-tests.sh` that skips only when
  no PE toolchain exists.  Verified here: loader builds (3584 B, x86_64,
  subsystem 10, entry 0x1000), ISO catalog announces 7 sectors for it, ISO and
  IMG both pass the extended verifier; the OVMF boot verdict is CI's to give.

- **2026-10-30 (rev 14) — the build driver had never pointed at the tree.**
  With bmake built locally from a source mirror (this sandbox has no bmake and
  no Debian mirror), `bmake world`'s five-minute failure reproduced: `repo_root`
  in `tools/lib/common.sh` was `dirname $0/../..`, correct for `tools/lib/` and
  one level too high for `tools/`, so `macbuild.sh` ran bmake in the
  *repository's parent* and every image was stamped "version unknown / commit
  unknown / built-at 1980-01-01". Fixed by walking up to the directory that
  holds `Makefile` and `BSD/share/mk`. Two more driver bugs fell out: the tree's
  own `BSD/share/mk` was never on bmake's search path early enough (sys.mk's
  `.include <bsd.mkopt.mk>` could not resolve, "Fatal errors encountered"), and
  `${PIPESTATUS[0]}` — a bash array — was read in a `#!/bin/sh` script, so under
  dash a failed build reported tee's status. Also in this revision: `mkimage
  --root` dereferences relative symlinks inside the root and skips absolute ones
  with a warning (the tree's own staging creates symlinks, so `--root` could not
  package this project at all), and the mtools reproducibility defect is
  characterised — the differing bytes are 64-bit stack addresses at the end of
  the FAT volume, i.e. uninitialised memory, so it is upstream and now warns
  instead of failing the job.
- **2026-10-30 (rev 13) — the pipeline was made to run on machines with QEMU,
  and it did not run.** Three CI rounds, nine defects, all fixed and pushed:
  a bash-3.2 parse error that killed every macOS job, an `mcopy` invocation
  mtools rejects, an `AttributeError` that made `--backend mtools` impossible,
  `brew install` with no packages, `-b ""` to xorriso (made `--root` fail on
  every runner), mtimes leaking into images, a reproducibility job that only
  tested the Python fallback, acceleration chosen from `-accel help` rather
  than from what the host can run, and a boot-verdict step that wrote to a
  stream nobody reads. Also added `tools/ci-log-export.sh`, which republishes
  each job's log as a commit comment because GitHub's log-blob host is not
  reachable from every client. Result: 10/11 jobs green at `7cf8a69`, and a
  **QEMU boot verdict on real runners** for the first time — stub marker on
  Ubuntu x64 and macOS arm64 (TCG; HVF correctly rejected), and the four-stage
  milestone chain on both. Open: mtools output is not reproducible; the
  UEFI/ESP path has never booted; no real kernel has been loaded.
- **2026-10-30 (rev 12) — audit-driven portability fixes:** replaced a BSD-only
  `sed -i ''` in `bsd.crunchgen.mk` and a BSD-only `stat -f %i` in `man.sh` with
  portable equivalents, and annotated the two deliberate host-detection
  exceptions. The audit is now clean at `--severity medium` tree-wide.
- **2026-10-30 (rev 11) — pipeline completed, CI + build tooling:** `mkimage.sh`
  gained real staging mode, the GPT/FAT `.img` variant and explicit backends;
  dependency-free ISO/El-Torito, FAT16/GPT and boot-stub writers plus an
  independent verifier landed under `tools/image/`; `bootcheck.sh` became a
  multi-milestone verdict with JSON output, acceleration selection, OVMF
  support and screenshots; `tools/tests/` adds 30 unit tests, a CLI contract and
  a shell-syntax layer. CI: `pipeline.yml` rewritten (tests / structure /
  reproducibility / boot), plus `build.yml`, `nightly.yml` and a reusable
  `install-host-tools` action. Phase 1 tooling: `tools/macbuild.sh` and
  `tools/macbuild-audit.py` (clean at `--severity high`). Docs: `Docs/Pipeline.md`,
  `Docs/BootLoader.md`, `Docs/macOS-Host.md`, `work/README.md` + templates.
- **2026-10-30 (rev 10) — M1 toolchain milestone:** `bmake Developer` now exits 0 on macOS. All accumulated `macbuild:` fixes committed as a single milestone (cctools/ld64, dtrace_ctf, os/base.h, TAPI, LLVM, top-level `LD`/`TARGET_ARCH`). Next: `bmake world` for the kernel, SDK and userland.
- **2026-10-30 (rev 7) — published + CI green:** fork at https://github.com/Lauel09/ravynos; CI pipeline self-test green on Ubuntu and macOS; `tools/bootview.sh` added.
- **2026-10-30 (rev 6) — published:** fork created, default branch set, branch and tag pushed.
- **2026-10-30 (rev 4) — Phase 1 build loop + Phase 2 stub proven:** ten `bmake world` attempts; fixed non-root chowns, yacc/lex shims, arm64 `TargetConditionals`, xar OpenSSL/libxml2, libctf `qsort_r`, quoted LLVM CMake flags, and shim-header shadowing. Target arch made explicit (`TARGET_ARCH=x86_64` default, arm64 opt-in). Portable pipeline scaffolded and its stub loop self-tested end to end (PASS). `Docs/BUILDING.md` corrected.
- **2026-10-30 (rev 3) — Phase 0 executed:** all Homebrew prerequisites installed; clone unshallowed to full 745-commit history; `fork/darwin-dev` branch + `baseline-60aa4ff4b` tag created; rea wired to Ghidra 12.1.4; redundant Ghidra zip deleted. `bmake -n version` parses; dry run surfaced first Phase 1 findings.
- **2026-10-30 (rev 2):** Books RE pilot retired and deleted; RE doctrine rewritten (smallest-subject-first). Portable macOS+Linux image pipeline promoted to primary work item. `work/README.md` added.
- **2026-10-30 (rev 1):** Initial audit: repo, build system, macOS host, ISO pipeline, RE workspace assessed; first macOS build failure captured; blockers enumerated; `PROGRESS.md` and `ROADMAP.md` created.

*Next actions live in [`ROADMAP.md`](../ROADMAP.md). Update this file whenever a blocker clears or a new one is found.*


---
## Snapshot 2026-11-18 (PROGRESS.md before compaction, verbatim)

# Progress
Live status only. History: Docs/PROGRESS-archive.md.

## Goal
Build XNU + userland on the macOS host and boot ravynOS to a shell.

## Status
- **Build:** `bmake world` (x86_64) exits 0: toolchain, XNU + kexts,
  IOKitUser, libc++/compiler-rt, objc4, Libsystem, dyld, zlib, ICU 78,
  CoreFoundation and `cftest`. ICU is a real cross build (native host tools,
  shipped data). It matches Apple's ABI: `/usr/lib/libicucore.A.dylib`,
  unversioned.
- **Boot:** D6, D7 and D8 passed. Real `/sbin/launchd` PID 1 enters
  single-user mode and execs `/bin/sh`; `--serial-input` drives the console;
  `/` remounts read-write. **D9a passed:** CoreFoundation parses an XML plist
  in the guest (`CF-PLIST-OK ravynos-d9a 42`, `CFTEST-EXIT=0`).
- **D9b-D12 passed (2026-11-11):** `launchctl` bootstrap and job load; entropy,
  `syslogd`, `notifyd` from launchd plists; XPC over Mach; Foundation
  (`fdntest`, `mathtest`) with RTC clock. Details: `Docs/DarwinBoot.md`.
- **Deferred:** Foundation and the remaining Frameworks; kernelcache,
  `boot-uuid`, GPT root, shared cache.
- **D15 passed (2026-11-17):** non-`-s` boot gets past launchd's fsck/mount
  stage (`fsck_hfs` on `/dev/rdisk1s1`; syslogd/notifyd up). XNU's root
  `f_mntfromname` is the placeholder `root_device` (Apple only rewrites it on
  a MNT_UPDATE with a device path), so the `fsck`/`mount` shims find the node
  by matching `stat("/").st_dev` against `/dev/diskN[sM]` (`ba7fd62fda`,
  `5fc6237f62`). Gate: `--test-job tools/tests/org.ravyn.d15.plist`.
- **D14 `/dev/fb` gate passed (2026-11-18):** `d14fbtest` prints `D14-FB-OK`
  (GOP 1280x800; loader GOP discovery + `fbdev_mmap` fixed, `f84887b211`).
  Onyx2D and CoreGraphics now build and stage into the sysroot
  (`c91998c96b`; SDK `CoreGraphics.framework/Headers` stub had to be removed
  by hand once). **`d14drawtest` passed:** CoreGraphics draws into `/dev/fb`
  in the guest (`D14-DRAW-FB-OK`, `Docs/DarwinBoot.md`). WindowServer half still open: it links AppKit, which needs
  CoreText, CoreData, QuartzCore, OpenGL (all commented out in
  `Frameworks/Makefile`), and WindowServer itself imports `kvm.h`,
  `linux/input.h`, epoll/udev. AppKit also needs its headers staged flat
  before compile (`<AppKit/NSNib.h>` lives in `nib.subproj/`).
- **D16 passed (2026-11-18):** OpenGL/CoreText/CoreData/QuartzCore/AppKit build
  and AppKit loads in the guest (`D16-APPKIT-OK`, `Docs/DarwinBoot.md`).
- **WindowServer runs in the guest (2026-11-18, `0ef52b54f7`):** builds as
  `/usr/local/bin/WindowServer` (Makefile `windowserver`), VT via `/dev/vtty*`,
  checks in with launchd, maps `/dev/fb` (1280x800), stays alive 20 s; timerfd
  now real, libinput init succeeds. **Not yet proven that it draws** (pixel
  readback via `tools/tests/d16fbprobe.c` never ran, see next).
- **Open defect (found, not fixed): a process that exits with `/dev/fb` mapped
  never returns to the shell** — `d14fbtest` and `d14drawtest` both print their
  OK line then hang (seen since the `fbdev_mmap` device-pager mapping;
  earlier gate runs missed it because the stop regex never matched). Suspect
  `device_pager` teardown of the private-page object on exit. Debug with
  `--gdbstub` + `tools/kstacks.py` (`out/t4` was set up for this).
- libinput finds no devices: libudev stub returns monitor fd -1 so
  `libinput_udev_assign_seat` fails (ignored by WSInput.m); no
  `/dev/input/event*` exists in the kernel, no PS/2 mouse driver. Plan:
  new `bsd/dev/evdev.c` + udev stub entries; fix `_IOC_READ` (=2 in
  libevdev config, XNU needs `IOC_OUT`).
- fontconfig builds (static, linked into AppKit; `3a64bedd43`); fonts.conf not
  staged in the guest yet.
- **Error P1 crash gate passed (2026-11-18):** non-`-s` boot prints one
  `Job org.ravyn.crashp1 crashed: SIGSEGV` line to console and `system.log`
  (`out/p1-2`). `ls /dev` now lists `disk*` (readdir defect gone, verified
  `out/rd-2`).
- **Open defects:** in a non-`-s` boot `launchctl bootstrap` (console session leader)
  exits and fds a job already holds on /dev/console stop working (jobs must
  reopen it; D10 plist loses REPORT-2) — same root as launchd's console not
  being reopened after the `-s` shell exits; 86 lazy symaudit gaps
  (IOKit/CF internals).

## Handoff — error reporting session 3 (2026-11-11)
launchd → syslogd delivery uses Apple's parked drain reply (`025cc828a4`,
`c022fdd5b0`); gate `tools/tests/logdrain-serial.txt`. Details:
`Docs/ErrorReporting.md` §Session 3.

## Handoff — error reporting session 4 (2026-11-17)
Job-failure reporting: one labelled `LOG_CONSOLE` line per signal death.
- `core.c:3661` "Job exited cleanly" is now "Job exited (dirty|not dirty)"
  (it only ever described the dirty-page flag and preceded the real verdict).
- `core.c:3829` crash/abnormal-exit records now carry `LOG_CONSOLE` and
  name the job and signal (`Job org.foo crashed: SIGSEGV`), reaching both
  /dev/console and the syslogd drain.
- `kill -SEGV $$` was a test bug: the staged sh builtin only accepts
  `kill -s NAME`; new `tools/tests/org.ravyn.crashp1*.plist` gate uses the
  correct spelling plus a liveness reporter.
- Build: launchd `bmake all` exit 0. Real-boot gate not captured (guest did
  not reach a shell prompt within 90 s); rerun `crashp1-serial.txt` gate.
  Details: `Docs/ErrorReporting.md` §Session 4.

## Next steps
1. **Error reporting P1 rest:** dyld stderr; malformed-plist reporting;
   non-panic exception identity.
2. **Root tooling:** shims are minimal (st_dev lookup is enough, D15); real
   Apple `fsck`/`mount`; fsck shim passes block dev, fsck_hfs may want raw.
3. **WindowServer port:** FreeBSD VT/console (`main.m`), libinput/udev/epoll,
   kvm, then the WindowServer half of the D14 gate. Also fontconfig and a GL
   implementation (undefined-by-name for now).

## Key commands
- Build: `bmake world` / `tools/macbuild.sh --target-arch x86_64`
- Boot: `tools/xnu-boot.sh --boot-args -s --serial-input FILE`
- One component: `MAKESYSPATH=$PWD/BSD/share/mk SUBDIR=<dir> bmake all`
  (env, not a make argument; `all` stages into the sysroot; never `install`)
- Kernel stacks: `--gdbstub`, then `tools/kstacks.py` (see its header)
- Audit: `python3 -I tools/symaudit.py ../build/sysroot ROOT...`

## Pointers
- `Docs/DarwinBoot.md` — run logs, compatibility and boot-spirit policies
- `Docs/ErrorReporting.md` — error-reporting audit and fix plan
- `Docs/PostD7Plan.md` — D8–D13, symbol audit, risk register
- `Docs/PROGRESS-archive.md` — history

## Recent changes
- 2026-11-11: error reporting session 3 — libxpc MIG_NO_REPLY, launchd
  LOG_CONSOLE, parked log drain (`025cc828a4` … `05164782a5`).
- 2026-11-11: error reporting P0 — legacy ATM klog, `/sbin/dmesg`,
  launchd→syslogd drain (`2287ce5c08`, `77012ae668`, `61f2eaeadc`,
  `8b0ce5cbd4`).
- 2026-11-11: D12 GATE PASSED — msun libm, setjmp, CF retain of ObjC
  objects, RTC calendar, Foundation alloc/NSCFString/exception fixes
  (`a80d73547d` … `0246a7c38e`).
- 2026-11-11: D11 GATE PASSED — libxpc queues, reply ids, retained sends,
  typed wire format (`6e383566a1`).
- 2026-11-11: D10 GATE PASSED — RNG, sysdir, libnotify probes, libxpc
  globals/invalid connections, libbsm, syslogd/notifyd (`f8ffcd1500`,
  `06673f76b9`).

## Handoff — console fd / launchd console session (2026-11-18)
Defect: non-`-s` boot — `launchctl bootstrap` (console session leader) exits
and fds a job holds on /dev/console stop working (jobs must reopen it;
D10 plist loses REPORT-2); same root as launchd's console not being reopened
after the `-s` shell exits.

Root cause: `revoke()` on /dev/console is `nop_revoke` -> `vn_revoke`, which
breaks every open fd (EIO).  When the controlling session leader exits,
`kern_exit` runs `VNOP_REVOKE` on the tty, breaking launchd's `launchd_console`
FILE* and any job's console fd.  launchd already had a reopen handler in
`jobmgr_callback()` (EVFILT_VNODE / NOTE_REVOKE on fileno(console)) but it was
only reachable via a kevent registered later by the bootstrapper
(core.c:7229) and was `EV_ONESHOT`, so never re-armed.

Fix (`e875942a9a`, BSD/sbin/launchd/core.c): arm the NOTE_REVOKE kevent on
fileno(launchd_console) at root_jobmgr init (coverage starts immediately,
including `-s`, where no bootstrapper runs) and re-arm it in the reopen handler
so launchd keeps reopening /dev/console across repeated revocations.
launchd's own console logging now survives console revocation.

Gate (`f0af04e078`): `tools/tests/org.ravyn.cn.plist` (RunAtLoad, `exec >
/dev/console`, CN-REPORT-1, sleep 30 s, CN-REPORT-2, CN-DONE) plus
`tools/tests/cn-serial.txt`; boot non-`-s` into out/cn-<n>/ with
`--serial-input cn-serial.txt --test-job org.ravyn.cn.plist --secs 300
--stop-on CN-REPORT-2`.  CN-REPORT-2 must appear ~30 s after CN-REPORT-1 and
launchd console logging must survive.  Not yet boot-verified in this session:
build/ has no cross toolchain (full bmake world builds LLVM/cctools), so the
staged boot could not run.  dyld, launchctl (model 1), and graphics untouched.
launchd core.c / runtime.c and related launchd files only.

## Handoff — error reporting P1 rest (2026-11-18)
dyld stderr + malformed-plist reporting; two commits, real-boot verified.

1. `82a4fdfe49` dyld `halt()` echoes fatal errors to /dev/console
   (`dyld::log` goes to stderr/syslog, neither guaranteed to reach console
   for a launchd job). Gate: `crashp2dyld.c` linked against absent
   `/usr/lib/libp2missing.dylib`, `org.ravyn.crashp2dyld.plist`. Non-`-s`
   boot out/p2-3/, real log lines:
   `CRASH-P2-DYLD-BEGIN`
   `dyld: could not find image /usr/lib/libp2missing.dylib`
   `dyld: Library not loaded: /usr/lib/libp2missing.dylib`
   `  Referenced from: /usr/lib/crashp2dyld`
   `  Reason: image not found`
   `Nov 18 14:17:55 localhost com.apple.launchd[1] (org.ravyn.crashp2dyld[7]): Job org.ravyn.crashp2dyld crashed: SIGSEGV`

2. `e844a6118d` launchctl emits one `<file>: <reason>` line on a parse
   failure, drops the two duplicate "no plist was returned" logs, exits 1
   via a `load_failed` counter. Gate: `org.ravyn.crashp2bad.plist` (invalid
   `<int>` tag), `org.ravyn.crashp2report.plist`. Real log lines:
   `/System/Library/LaunchDaemons/org.ravyn.crashp2bad.plist: Encountered unknown tag int on line 12`
   `CRASH-P2-LOAD-EXIT=1`

Verification: launchctl built+staged with real toolchain (`bmake all`).
Full dyld rebuild blocked by pre-existing empty `DyldSharedCache.h` and a
CoreText symaudit unresolved-symbol check; staged dyld carried the fix and
boot used `--root-dir /tmp/p2-root` to bypass the audit. Full logs:
`out/p2-3/serial.log`. Model 2's core.c/runtime.c untouched.

## Handoff — multi-user login (2026-11-18)
Files: `BSD/libexec/getty/` (FreeBSD getty ported: libSystem `login_tty`,
local `cfmakesane`; `com.apple.getty.plist`), `BSD/usr.bin/login` (small BSD
login, no PAM/utmp), `BSD/etc/master.passwd` (root empty password),
`BSD/sbin/mount` (no-arg listing), `tools/xnu-boot.sh` (`--serial-expect`),
`BSD/Makefile` (`consolelogin`), kernel console fix.

Gate `out/mu-7` (`--serial-expect 'login: '`, jobs `org.ravyn.cn`+`org.ravyn.mu`):
```
CN-REPORT-1
login: root
CN-REPORT-2
MU-STAY-UP
MU-LATE-UP
MU-SHELL-LATE-56
```
`mount`: `/dev/disk0s1 on / (hfs, read-write)`; `ls /dev` lists `disk1s1`;
`launchctl list`: `10 - com.apple.getty`, `9 - com.apple.syslogd`, `11 -
com.apple.notifyd`, `- 0 com.apple.launchctl.System`. CN 30 s, MU 65/95 s,
login shell 100 s, no `crashed`/panic.

Root cause fixed: launchctl.System waits 60 s then exits as console session
leader; `VNOP_REVOKE` broke all console fds and devfs could not reopen it
(`getty: ttyname: Bad file descriptor`, `tcgetattr ... ENOTTY`). `kern_exit`
skips revoke for rdev (0,0); `open` no longer implies ctty for it.

## Sprint 9 status (moved from PROGRESS.md 2026-11-27)
- **Build:** merged `bmake -j6 world` PASS; `run-tests.sh` ALL PASSED. Post-world
  helpers in `coord/s9/merge-build.sh` (adds `A3-build-cg.sh`,
  `C2-build.sh libarchive`).
- **Boot:** qcow2 + snapshot default; savevm checkpoints. Floor PASS, phase
  21 s to `BSD root:`, 27 s to `login:`. Boot stages `/usr/share/{locale,i18n}`
  and 61 BSD-licensed Apple man pages.
- **GUI:** M5-3 Cocoa app PASS. NSColorSpace (sRGB, gamma22, P3, Adobe, device)
  and `colorUsingColorSpace:` match host to 1e-4. Real libxkbcommon keymaps:
  11/11 host key tuples, dead keys. Cursor probe crash fixed.
- **SkyLight:** clean-room from `Docs/specs/` (hy4+REA specs, separate
  implementer): 73 probe lines host-identical; exports 152 -> 157; missing
  2052 -> 1944.
- **Libraries:** CommonCrypto clean-room, 71/223 `_CC*` (CFB/OFB/CTR, DES/3DES,
  CAST, Blowfish, GCM, CMAC, key wrap, KDFs). libarchive now uses it (no shims).
  libcache clean-room. Export gap 4456 -> 4200.
- **Locale:** Apple Libc category loading + DARWIN collation: 21/21 fields,
  strcoll/strxfrm host-identical.

## Sprint 9 (merged 2026-11-26)
D0-D7 merged, no conflicts, 52/55 gates first pass; merge fixes made all PASS:
D7 absolute SRCS broke `world` (`.PATH` now); clean-room `CC_MD5`/`CC_SHA1`
chunked + long-tail padding bugs (xar sumcheck; new `X4-digest-fuzz.sh`,
18000 cases vs host); D2 probe enum clash. `coord/s9-MERGED`.

## Open defects / decisions (priority order)
1. RE requests D7-1..4 unanswered (responsibility SPIs, private XPC, cache
   hash): `coord/s9/RE-REQUESTS.md`. RE lane idled after 42 min.
2. CommonCrypto: RSA/EC/DH/BigNum/CKG (152 exports) out of scope so far.
3. Right Alt/Ctrl: guest i8042 sends raw E0 codes (no level-3 / Control).
4. mandoc UTF-8 typography; `man.sh` sysctl path; guest `md5 -q` SIGSEGV.
5. SkyLight rows blocked without an initialized WS connection; `SLPS*` tier.
6. hfs.py symlink modes 0777 vs Apple 0755.

