<!-- SPDX-License-Identifier: MPL-2.0 -->
# PD6 - kext/kernel ABI reconciliation after PD5 (arm64)

Closes the three ABI findings PD5 worked around. CANON Phase 1 (XNU/kext ABI parity).

## 1. _ptmf2ptf is 2-argument on arm64
- SDK: MacOSX15.5/26.0 Kernel.framework libkern/c++/OSMetaClass.h declares `_ptmf2ptf(self, func)` for arm64; the 3-arg inline is the x86_64 branch only.
- Apple source: XNU 12377.121.6 libkern/libkern/c++/OSMetaClass.h (the 12377 work tree) has the same 2-arg arm64 form.
- Fix: Kernel/xnu/libkern/libkern/c++/OSMetaClass.h arm64 declaration is 2-arg; OSMemberFunctionCast passes typeDisc only on non-arm; x86_64 path unchanged.
- PD5's compat overlay (out/PD5/compat) is obsolete: it rewrote exactly this declaration and its regex no longer matches.

## 2. IOVirtIOBlock (and IOVirtIONet) imported the retired 3-arg form
- Live kexts from PD2/PD4 were built against a staged EXPORT_HDRS copy of the old 3-arg header; the 12377 kernel exports only the 2-arg form, so kcgen could not prelink them.
- Fix: rebuilt both from their lane sources against the fixed header; both now import `__ZN15OSMetaClassBase9_ptmf2ptfEPKS_MS_FvvE`.

## 3. IOPlatformExpert::metaClass export
- Live kernel 15046a19 keeps the symbol only as a local (unstripped); the stripped kernel exports none of the 61 IOPlatformExpert members because K7 replaced the Private.exports wildcard (`__ZN16IOPlatformExpert*`) with an expansion against the then-current export set (all-kpi.exp 6524 -> 5832).
- Repo source is correct: Kernel/xnu/config/Private.exports still has the wildcard.
- Restore: append `__ZN16IOPlatformExpert9metaClassE` to the kernel export list and relink; export delta vs 15046a19 is exactly +1, 0 removed (kernel 2f07e81b).
- The full kernel build still fails after the link at symbolset generation (kextsymboltool: "exported name not in import list" for OSAction/IODataQueueDispatchSource/IOInterruptDispatchSource vtables) - a pre-existing build-tree issue, unrelated to this symbol; the kernel binary is linked and usable.

## Result
- REQ-RUN PD6 r1 PASS 10/10 twice (BULKTEST2 2026-12-14 20:43 and 20:47 IST, cold 130 s / 108 s): all PD kexts loaded, PD6-PROBE-PLATFORM yes, PCI configuration end, virtio-blk 32768 blocks, virtio-net MAC, root mounted. Results: ../fleet/test-results/PD6.md.
- Promoted into ../build/sysroot-arm64 (under coord/buildlock, out/PD6/promote.log): kernel 2f07e81b, kernelcache d2f0e638, IOVirtIOBlock 0b037704, IOVirtIONet 4d6008eb.

## Files
- Kernel/xnu/libkern/libkern/c++/OSMetaClass.h
- tools/tests/PD6-probe/ (PD6Probe kext: OSDynamicCast(IOPlatformExpert) proof), tools/tests/PD6-kc-check.sh
- Build scripts live in out/PD6/ (scratch).
