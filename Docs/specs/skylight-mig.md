# SkyLight MIG wire shapes to the WindowServer (W1)

Clean-room spec: interoperability facts only. Sources: host probe `tools/tests/skylight-probe/` (`host-trace.txt` `MACHMSG`/`MACHBODY` lines, macOS 26.3.1 arm64, connection to `com.apple.CARenderServer` service port); SDK tbds for symbol presence. Raw bodies are in the trace file; this doc records field facts only.

## Transport facts

- Client connects by `bootstrap_look_up(com.apple.CARenderServer)` (kr=0), then speaks Mach MIG (`mach_msg`) to that service port; every observed WindowServer message has `remote=` that port and a stable per-process `local=` reply port.
- Messages are standard MIG: `mach_msg_header_t` (bits, size, remote port, local port, reserved, id) followed by inline body words and OOL descriptors later in the body.
- The wrapper logs pre-call headers: `msgh_size` may read 0 before `mach_msg` fills it; authoritative sizes are the `send_size`/`recv_size` call parameters logged on the same line.
- Observed request `msgh_bits` value for connection create: `0x80131513`; for small requests: `0x131513`. Bit-field semantics beyond port/id/size: `INFO_NEEDED: full msgh_bits/body descriptor decoding per message id (sources tried: pre-call header+body word dump)`.

## Observed message ids (to CARenderServer port)

- 40202 — connection creation: send 108 bytes, recv 152 bytes; immediately follows `CGSNewConnection(0,&cid)` / main-connection setup; body words and OOL-looking descriptor words (`00130000` patterns) in trace `MACHBODY` lines adjacent to trace lines 5 and 13.
- 40254 — send 24, recv 48; sent right after the first 40202 during setup.
- 40273 — send 24, recv 56; sent right after 40254 during setup.
- 40208 — send 24, recv 64; repeated (4x in trace) at window draw/flush points; candidate flush/update operation, unproven. `INFO_NEEDED: msgh_id → operation mapping for 40208/40254/40273 (sources tried: call-sequence correlation in host-trace.txt)`.
- 96519 — send 56 to `com.apple.dock.server` port (not WindowServer; shown for contrast in trace line 38).

## Reply shape

- Replies come back on the per-connection local port with recv buffers sized above; connection-create reply (152 bytes) carries the server-assigned connection id consumed by `CGSNewConnection`/`SLSMainConnectionID` (cid values are per-run, e.g. `0xba527`/`0xc97cb` in traces; never hardcode).

## INFO_NEEDED summary for implementers

- msgh_id → SLS/CGS operation table for window create/order/shape/flush and menu-bar install.
- Body field layouts per id (args order, descriptor placement, reply fields).
- Whether `com.apple.windowserver` (vs `CARenderServer`) is also contacted via any private path.
- Event-port message format beyond 248-byte record size.

## CANON gate advanced

- Phase 4 item C: MIG shapes needed by the SkyLight rewrite (A14 §11.5 step 2). Frozen ravyn `rpc.h` protocol (`CoreServices/WindowServer/rpc.h`) is not this protocol and must not be patched toward it.

## W3 resolution (probe2, host PASS 15/15)

Source: `tools/tests/skylight-probe2/` (DYLD interposer2 + `hello2` phased MARKs + direct verified-signature calls; `host-trace.txt` 1607 lines, `verify.sh` SKYLIGHT-PROBE2-PASS). Replies carry id+100. Method caveat: direct calls from the main executable bypass interpose stubs; AppKit-internal calls are captured.

- 40202 = connection create (proven): exactly one per direct `SLSNewConnection(0,&cid)` / `CGSNewConnection(0,&cid)` (trace phases lines 19-34), and during first `SLSMainConnectionID` (line 6). Request 108 B: header, word6=5, four 12-byte port descriptors (type word `00130000`), eight inline words. Instances during window alloc carry a different inline tail (per-window ticket word, `4`, `01000100`, `0x7e` twice) — same id, different argument flavour; `INFO_NEEDED: inline-tail field names`.
- 40302 reply (120 B actual, recv buf 152): RetCode word = 2, two port descriptors (type `00110000`, names vary per connection — send window ops here, not to the service port), inline: 0, 1, random ticket, `0xa9`, 0, `0x25`, then a 36-char connection UUID string + NUL.
- 40254/40273: header-only requests (send 24, no body words beyond header), fired exactly once during main-connection init (lines 10-17, between first 40202 and `SLSMainConnectionID` return), never repeated by later `SLSNewConnection` calls. Replies: 40354 (40 B) ret 0, words 1, 0, `0x10`; 40373 (48 B) ret 0, words 1, 0, `0x4000`, `0x4000`, `0x8000`. Implementers: emit both once after the first 40202 on the main connection only. `INFO_NEEDED: operation names for 40254/40273 (no interposable call precedes them; main-init internal)`.
- 40208: header-only (send 24). Fires at window alloc, resize/draw, second-window alloc (e.g. lines 173, 696, 766, 890); zero occurrences during direct `SLSConnectionBarrier`/`SLSGetEventPort`/`SLSGetWindowBounds`/`SLSMoveWindow`/`SLSSetWindowAlpha`/`SLSGetWindowEventMask`/`SLSSetWindowTitle` phases (also zero `mach_msg_send` in id range 40000-41000 in those phases). Reply 40308 (56 B): ret 1, one port descriptor (`00110000`) with a fresh port name per call, inline monotonic counter. Flush identity remains unproven; recorded as window-lifecycle sync candidate only.
- 40209 (new): request/response on a per-connection port (40202-reply descriptor), send 84 / recv 120, once per window order-front and resize (lines 340, 700, 840, 1026); reply 40309 = 112 B. `INFO_NEEDED: operation name (window-realize candidate)`.
- 40002/40004/40005: send-only bulk traffic to connection ports during draw phases (40002: 72 B, 100+ per window phase; 40004: 1964 B; 40005: 92 B, recv 0). Raw bodies in trace only. `INFO_NEEDED: semantics (damage/telemetry candidates, unproven)`.
- `CGSNewWindowWithOpaqueShape(cid, 5, p, p, 0x10000, p5, 0x40, ...)`: x2==x3, same pointer and identical pointee for two different windows and two runs (lines 182 vs 899); pointee contains no rect values — a shared/global object, not bounds/shape rect. x5 pointee byte-identical pre/post call (lines 184/186): input struct, not out-param; holds main cid at offsets 24 and 32, constant 6 at offsets 16 and 40. Bounds are in none of x2/x3/x5 (first 64 B) or FP regs: `INFO_NEEDED: bounds conveyance (same-image calls bypass interpose; cf. per-window 40202 tail + 40209)`.
- Menu bars: `setMainMenu:` phase (lines 127-142) emits zero MIG and zero menu interposes (`CGSGetMenuBar`, `CGSGetProcessMenuBarWindowList`, `CGSCopy/SetActiveMenuBarDisplayIdentifier`, `CGSGetRevealedMenuBarBounds`, `CGSIsMenuBarVisibleOnSpace`, `SLSGetMenuBar` armed, none fired). Only menu trace: `SLSGetDisplayMenubarHeight(did=1, ...)` once (line 88). Direct `SLSSetMenuBars`/`CGSSetMenuBars`: `(cid, NULL, 0)` returns 0; every non-NULL array shape tried (`(cid,&wid,n)`, `(cid,n,&wid)`, CFArray forms) segfaults/traps in a forked child before any MIG. Proven: stock hello menu install does not call them via interposable symbols. `INFO_NEEDED: true SLSSetMenuBars signature (sources tried: 9 fork-isolated shapes)`.
- W3 follow-up (run4): four further `SLSSetMenuBars` shapes in forked children (`(cid,widArr,&cnt)`, proper pointer-element CFArray, 4-arg display form, CFArray+`&cnt`) also crash (SIGTRAP/SIGSEGV) before any MIG; 13 shapes total tried. Signature stays `INFO_NEEDED`.
