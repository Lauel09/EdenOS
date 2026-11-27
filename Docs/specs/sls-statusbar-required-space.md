Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)). Sources: a shared-cache-extracted SkyLight dylib (macOS 26.0 25A354, arm64e, SHA-256 `bc039ae29aad6c54de6682a135691035d7f8ea498957a9e7ee21ab85ab35549f`) read with REA's Ghidra 12.2 backend (instruction-level register use, argument and return boundary); host `dlsym` probes built and run on the host Mac (`re/probes/D0-sls-status1.m`, `D0-sls-status2.m`, outside the repository); the s9/s10 probe `tools/tests/IMPL1-sls-probe.c` and request `coord/s11/RE-REQUESTS.md` item M10-1. Contains no Apple code, assembly or decompiler text in published form.

# `SLSStatusBarGetRequiredSpace` — source of its width (s11 M10-1)

## 1. Signature and observable return

- [R1] The export takes **no arguments** (REA native-API boundary: `parameters: []`).
- [R2] On the host the first 8-byte word of the result is a double equal to the required-space **width**. The second word is **not written by the function**: at return only the first FP return register is assigned, and a callee-saved register is merely restored. Host probes that pre-fill nothing see an arbitrary second word (for example an increasing value around 817460353); the s9/s10 probe happened to observe 0. Therefore only the first component is a defined value. A caller that declares a two-field struct must not compare or depend on the second field. (REA's synthesized 16-byte return type had *low* confidence; the instruction-level observation is the evidence.)
- [R3] The value is a double produced by converting an **unsigned 32-bit integer** read from the main connection's state; it is not a computed floating-point measurement.

## 2. Where the width comes from

- [R4] The function first obtains the main connection through the same private entry point used by `SLSMainConnection`; if that call yields no connection (zero), the returned width is **0**.
- [R5] With a connection, it loads a 32-bit word at offset `0x38` of a subobject whose pointer is stored at offset `0x60` of the connection object, zero-extends it and converts it to the returned double. The width is therefore a **field maintained in the main connection object by WindowServer/the menu-bar machinery**; it is not derived inside this function from a status-item count, item widths, display geometry or menu-bar state.
- [R6] No status-item, display or menu-bar input is read by this function (REA instruction list: autorelease-pool push, main-connection lookup, one 32-bit load, one unsigned conversion, autorelease-pool pop, return). Earlier sources had no header or documentation for it; REA was needed because the width's origin is not observable from the public API or from files.
- [R7] A separate SkyLight export, `_SLSCopySystemStatusBarMetrics(void)`, obtains the main connection's Mach port and sends it a Mach message (request ID `0x7725`, accepting reply ID `0x7789`), then returns a CFDictionary deserialized from the reply bytes. Status-bar metrics are therefore maintained by the WindowServer and retrieved over the connection; the getter's cached field is consistent with that model. Which server reply writes that cached field was not established.

## 3. Host probe results (2026-11-27, macOS 26.0 25A354)

- [P1] With no AppKit application running: width **182** (raw double `0x4066c00000000000`). Repeated calls in the same process were identical until unrelated work ran.
- [P2] Creating and removing `NSStatusItem`s — variable-length and constant-length (37), titles `A`, a 26-character title, and empty — produced **no change** (182 throughout).
- [P3] Opening an owned window, activating Finder, SystemUIServer and Terminal, and hiding/showing the menu bar (with Dock, as AppKit requires) likewise left the width at **182**. Online-display count was 1 and main display ID 1 in these probes.
- [P4] The value 190 recorded in `skylight-missing-1.md` row 8 came from an earlier host session; 182 was observed on 2026-11-27. The difference is host-session state in the connection object, not a change in this function's ABI. A constant in an implementation can never be correct across sessions.

## 4. Answer to M10-1

The width is **a 32-bit unsigned integer stored in the main connection object** (at the `0x60`/`0x38` pointer chain above) and returned as a double; when there is no main connection it is 0. It is **not** derived from status-item count/widths, the display, or menu-bar visibility by this function. On this host on 2026-11-27, with no status items created by the probing process, it is **182**. Because the field is server-maintained session state, an implementation must obtain it from its own connection state (the equivalent field) rather than hard-code a number; a guest that does not maintain the field cannot compute it from local status items.

## 5. Note for the failing gate

`IMPL1-sls-gate.sh` regenerates its host output at gate time, so the host side reports the current session's width while line 61 compares against the guest's fixed 190. Only the width should be compared: the probe's `%.0f,%.0f` second component is undefined on the host as well, so a gate that keeps that field in the comparison is itself flaky. This spec records the fact; the implementation change belongs to the implementer lane.

## 6. Evidence limits

- Which code writes the connection field was not established: no in-tree source, SDK header, Apple documentation or OSS caller covers it, and the writer is in the closed WindowServer/menu-bar machinery outside the examined SkyLight function. The fact needed for interoperability — where the function reads the value and that it is session state — is settled; the writer is recorded as not determinable from the sources used.
- No probe changed system-wide menu extras (no `defaults` writes, no ControlCenter restart); the observed invariance is for inputs a probing process can legitimately change.
