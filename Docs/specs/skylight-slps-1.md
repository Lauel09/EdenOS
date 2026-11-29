# SkyLight `SLPS*` process SPIs (sprint 10)

Clean-room spec: interoperability facts only (Indian Copyright Act s52(1)(ab)).
Sources: host `dyld_info -imports/-exports` (AppKit, HIToolbox, CoreGraphics and
`-all_dyld_cache`), SDK `CGDirectDisplay.h`/`CGGeometry.h`, host `dlsym` probes
`re/probes/D0-slps1.m` and `D0-slps2.m` with an initialized WindowServer
connection (`SLSMainConnectionID()`), and REA Ghidra 12.2 `inspect_native_api` on
the extracted SkyLight dylib (SHA-256
`bc039ae29aad6c54de6682a135691035d7f8ea498957a9e7ee21ab85ab35549f`). Contains
no Apple code, assembly or decompiler text.

Evidence: **I** = import/export listing, **R** = REA argument/return observation,
**P** = host probe.

## Selection and reading of "most imported"

AppKit and HIToolbox import **no** `SLPS*` symbols on this host; their process
calls use `SLS*` names. Across the whole dyld cache, CoreGraphics imports 45
distinct `SLPS*` symbols (one reference each), AirPlayReceiverKit 2 and
TextInputMenuUI 1. I therefore rank by (number of distinct importing images,
then symbol name): the five symbols imported by two images come first, then the
ten alphabetically first of the single-image import set. This is the stated
reading of the lane's "15 most imported by AppKit/HIToolbox" item (**I**).

## Signatures and observed values

| # | Symbol | Signature (REA unless noted) | Host observation | Evidence |
|---|---|---|---|---|
| 1 | `SLPSEqualProcess` | 2 pointers to 32-bit process IDs; 1-byte boolean return | Pointers to 0 and 0 → 1; to 0 and 1 → 0; to two equal `0xb00b00000000` PSNs → 1 | I, R, P |
| 2 | `SLPSGetCurrentProcess` | 1 pointer, 64-bit out; 32-bit return | 0; writes a 64-bit PSN (host `0xc20c200000000`) | I, R, P |
| 3 | `SLPSGetFrontProcess` | 1 pointer, 64-bit out; 32-bit return (REA typed the parameter as a 64-bit value, but the host writes through it as a pointer) | With a pointer: 0, writes PSN `0x4204200000000`; with 0: `0xfffffda8` | I, R, P |
| 4 | `SLPSRegisterWithServer` | 1 64-bit value; void | 0 with the WindowServer connection ID and with 0 | I, R, P |
| 5 | `SLPSSetFrontProcessWithOptions` | 3 arguments: pointer to 32-bit PSN, `int` options, 64-bit value; 32-bit mach return | PSN 0, options 0, value 0 → `0x3eb` (1003); no front-process change observed | I, R, P |
| 6 | `SLPSBringNextToFront` | 0 parameters (REA); 32-bit mach return | `0x3eb` (1003) | I, R, P |
| 7 | `SLPSCompleteServiceReq` | 2 × 64-bit; 64-bit return | 0 for (0,0) | I, R, P |
| 8 | `SLPSCompleteServiceReqOnConnection` | 3 × 64-bit; void per REA, 64-bit return observed | `0x10000003` for the connection ID with two zeros | I, R, P |
| 9 | `_SLPSCreateStubApplicationWithConnection` (C name has one leading underscore; Ghidra symbol has two) | 4 arguments: `int`, 64-bit connection, `int *`, pointer-to-pointer; 64-bit return | (0, connection ID, out, out2) → `0x3eb` (1003), outputs unchanged | I, R, P |
| 10 | `SLPSDequeueServiceReq` | 1 × 64-bit; 64-bit return | `0x3eb` for 0 | I, R, P |
| 11 | `SLPSDequeueServiceReqOnConnection` | 2 × 64-bit; 64-bit return | Connection ID with 0 → `0x10000003`; a pointer instead of a connection → SIGSEGV | I, R, P |
| 12 | `SLPSEnableForegroundOperation` | 1 pointer to 32-bit value; 64-bit return | With a zero PSN pointer → `0xfffffda8`; output unchanged | I, R, P |
| 13 | `SLPSExitSpecialKeyMode` | 1 × 64-bit, `int`; 64-bit return | 0 with the connection ID and flag 0 | I, R, P |
| 14 | `SLPSFindProcessByDisplayName` | 3 × 64-bit; 64-bit return | (0,0,0) → 0; passing a CFString with nil remaining arguments raises `NSInvalidArgumentException` in the host probe | I, R, P |
| 15 | `SLPSFindProcessByPID` | `int` PID, 64-bit out pointer; 64-bit return | PID 0 and host PID → 0, out unchanged | I, R, P |

`0x10000003` is the Mach `MACH_SEND_INVALID_DEST` return; `0xfffffda8` is the
observed 32-bit value (`-600` when read as signed) and is published as an
observed value, not a named error. All calls above were made from a forked host
child with `SLSMainConnectionID()` initialized in the parent (**P**).

## Facts not settled

- `INFO_NEEDED: meaning of the options argument of SLPSSetFrontProcessWithOptions and of the 64-bit value argument of SLPSRegisterWithServer (sources tried: SDK headers, Apple OSS, REA register classes, host probes with 0/connection ID — only 0 and 0x3eb were observed).`
- `INFO_NEEDED: valid argument shapes for SLPSFindProcessByDisplayName and SLPSFindProcessByPID that return a PSN (sources tried: SDK headers, host probes with CFString and PID inputs — 0 or an exception).`
- `INFO_NEEDED: argument count for SLPSBringNextToFront (REA rendered 0 parameters; the host call with no arguments returned 0x3eb, so no evidence of a used argument was obtained).`

### s12 (E0) follow-up: `SLPSBringNextToFront` argument model

Clean-room note: instruction-level register-use observation of the same
shared-cache-extracted SkyLight dylib (SHA-256
`bc039ae29aad6c54de6682a135691035d7f8ea498957a9e7ee21ab85ab35549f`) in REA
Ghidra 12.2; only register use and constants are published, no assembly,
pseudocode or control-flow description. Evidence tag **I2**.

- [I2] At entry (`0x186e4af68`) the function saves callee registers and a
  stack-guard value, then calls an internal helper and keeps that helper's
  `x0` in `x19`. It does not save or rewrite `x0` before that first internal
  call, so a caller-supplied `x0` could be forwarded; no caller-supplied
  `x1`–`x8` value is used, and `x0` is later set to the stack pointer for a
  Mach-message build. The REA boundary reports zero parameters and the
  no-argument host call above returned `0x3eb`; no evidence of a used
  argument was obtained, so **zero arguments remains the published model**
  rather than a proved absence of an implicit value. The meaning of `0x3eb`
  is unchanged and is not guessed here.

The other two `INFO_NEEDED` items in this section remain open: no public
source or probe in this leg established the options/value meanings or a PSN-
returning shape for the lookup calls.

## REA notes

REA supplied parameter counts and register classes for all 15 entries; the
`SLPSGetFrontProcess` parameter type (value vs pointer) disagreed with the host
write-through observation, and `SLPSCompleteServiceReqOnConnection` was rendered
`void` while the host return register carried `0x10000003`. Both are published
with the host observation. No decompiler text is included.
