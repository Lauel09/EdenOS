# IMPL1 handoff: clean-room implementation of the sprint-8 specs

Clean-room implementation from Docs/specs/libquarantine.md and Docs/specs/skylight-abi-audit.md (interoperability, Indian Copyright Act s52(1)(ab)); no Apple code. Branch `s8-impl/specs`. No `re/` material read; nothing disassembled.

## Items
1. **libquarantine (all 49 exports)**, commit 7186c7027b. `IMPL1-qtn-gate.sh out/IMPL1-qtn-3` PASS: 273 + 14 lines identical host vs guest (qtn_error -1/-2/-3, set_flags(0x400)=22, xattr text round trip, to_data/init_with_data). `A7-export-gate.sh` PASS (gap 4456 -> 4346).
2. **SkyLight ABI**, commit d34ec81ad7: every confirmed row in spec §1-§2 (target-cid window lists, so CGWindowInfo.m passes 0, not -1; cid+CGError cursor/event calls; float warp; pointer MoveWindow; bool opacity; double resolution; DefaultConnection functions; 64-bit CGSSpaceID; SLSSpaceCopySpaces dropped). Gates: `IMPL1-sls-gate.sh out/IMPL1-slsprobe-6` PASS (36 lines host==guest), `B2-sls.sh out/IMPL1-sls` PASS, `A1-gate34.sh 9` M5-3 PASS (out/Y9-m5-app-A1-9), `wsdrawshot.sh out/IMPL1-wsdrawshot` PASS, A3 export parity PASS.
3. **Y4-regfloor** (run twice): drawshot, wsdrawshot and mu-login PASS (out/Y4-drawshot, out/Y4-wsdrawshot, out/Y4-mulogin). **Phase gate FAIL**: KERNEL-ROOT took 129/131s against a 24s baseline. The stall is in kernel boot (pmap_startup 5.0s vs 0.9s) and main-tree boots today stall the same way (100-170s). Not this branch; cause unknown.

## Known failure (pre-existing)
`A3-cgs-probe.sh`: the cursor probe segfaults right after `A3CURSOR-BEGIN`. It fails the same way with the main build's SkyLight/CoreGraphics (out/IMPL1-a3cgs-base). Its export floor now counts Apple-matching exports (132); dropping two non-Apple extras took the total from 154 to 152.

## Spec gaps / decisions
- MaxOpenGLSurfaceSize: a host probe shows 16 bytes written (CGSize 16384x16384), not the spec's 8.
- MenuBarAutohideEnabled: 1 byte written; bool* used (the header says int*).
- Shadow/rim get: first two outs declared float (spec §4).
- `_CGSDefaultConnection` is a CoreGraphics wrapper, not the same address as SkyLight's.

## Skipped (spec §4 uncertain, §5 not audited)
GetWindowFrameBounds, GetWindowSize, GetWindowLayerContext, GetWindowResizeState, GetZoomParameters, GetEventTapTimeout, GetCurrentMouseButtonState, GetDisplayBrightness, ConnectionGetHeldWindowRights, GetLoginName, Autofill return value, SLSFlushWindow (3 args likely), SLDisplay* family.
