# Lane A1g — close the A1c kernel export gap (kcgen strict rc=1, arm64)

## Verdict

There is **no export-list gap**. Every symbol the staged arm64 kexts
import from the kernel is defined in the arm64 kernel and exported in
the generic+arm64 `.exports` union. The rc=1 came from a kcgen parser
bug: alias entries `name:target` were stored as one literal token, so
imports of the left (KPI) name never matched. Fixed in the kcgen tool
only; no `.exports` file, symbol-set makefile, kernel or kext changed.

## Evidence

Reproduction (background, host; `out/arm64-A1g/`):

- `python3 tools/tests/test_kcgen.py`: 8/8 OK, rc=0
  (`test_kcgen.log`).
- `kcgen --check --format coalesced` strict (15 files: 7 generic sets +
  7 `.arm64` sets + `Unused.exports`, per `Kernel/xnu/config/Makefile:49`
  `EXPORTS_FILES`), rc=1 (`kcgen-check-strict.log`):

  ```
  UNRESOLVED com.apple.filesystems.hfs.kext: _kalloc, _sysctlbyname, _ubc_create_upl
  UNRESOLVED com.apple.filesystems.msdosfs: __MALLOC
  UNRESOLVED com.apple.iokit.IOStorageFamily: _IOLockLock, _IOLockUnlock, _IOSimpleLockLock, _IOSimpleLockUnlock
  UNRESOLVED com.apple.kec.pthread: _mach_vm_allocate, _mach_vm_map, _vm_fault
  UNRESOLVED com.ravynos.driver.RavynAHCIPort: _IOLockLock, _IOLockUnlock
  UNRESOLVED com.ravynos.iokit.IOGOPFramebuffer: _IOLockLock, _IOLockTryLock, _IOLockUnlock, _os_ref_init_count_external, _os_ref_release_barrier_external, _os_ref_retain_external, _os_ref_retain_try_external, _vm_map_wire
  ```

  17 distinct symbols, 6 kexts. The other 7 kexts (incl. IOPCIFamily,
  IOHIDFamily, IOUSBFamily, RavynXHCIPort, corecrypto, hfs_encodings,
  AppleFileSystemDriver) fully resolved — same pattern as X2/A7b.
- `kcgen` build strict vs the real arm64 kernel binary, rc=0,
  13 kexts + 7 library kexts (`kcgen-build-strict.log`), exactly as
  A1e reported. Build mode resolves against the kernel Mach-O symtab
  and never needs the export-name fallback, which is why it passed.

Full audit (`out/arm64-A1g/audit.py` → `audit.txt`, alias-aware exports
parser, kernel from `../build/sysroot-arm64/System/Library/Kernels/kernel`):

- 1073 distinct external-undefined imports across the 13 staged kexts:
  48 defined by another staged kext, 1025 defined in the arm64 kernel
  **and** in the alias-aware left side of the generic+arm64 union;
  `kernel_not_exported = 0`, `nowhere = 0`,
  `kernel_and_export_rightonly = 0` (every kernel import is a left
  name; the 8 imports that are also alias targets — `_SHA1Init`,
  `_SHA1Update`, `_lck_mtx_lock`, `_lck_mtx_unlock`,
  `_lck_rw_lock_exclusive`, `_lck_rw_lock_shared`, `_lck_spin_lock`,
  `_lck_spin_unlock` — are plain left entries elsewhere too).
- All 17 check-failing symbols: `left=True, kern=True, raw=False`
  (present only as alias lefts, never as whole tokens), in sets
  Unsupported (`_kalloc`, `_vm_map_wire`), Libkern (`_sysctlbyname`,
  `_os_ref_*_external` ×4), BSDKernel (`_ubc_create_upl`, `__MALLOC`),
  IOKit (`_IOLock*`, `_IOSimpleLock*`), Private (`_mach_vm_allocate`,
  `_mach_vm_map` via `Private.arm64.exports:25`, `_vm_fault`).
- Export-union vs kernel: arm64 left=4806, right-only=39, union=4845;
  kernel defined globals=4854; alias rights missing in kernel = 0;
  lefts missing in kernel = 6 wildcard patterns only
  (`_atm_mana*`, `_bank_mana*`, `_dtrace_zero*`,
  `_ipc_importance_mana*`, `_user_data_mana*`,
  `__ZN17IONVRAMController*` in `Unused.arm64.exports` etc.). No staged
  kext imports a name matching those patterns, so kcgen needs no
  wildcard expansion for the current set (recorded here so a future
  kext importing e.g. `_atm_mana...` fails check mode loudly rather
  than silently — build mode would still resolve it from the kernel).
- x86_64-only left symbols defined in the arm64 kernel: 0. So there is
  no symbol the x86_64 sets export, the arm64 kernel defines, and the
  arm64 sets omit.

## Root cause (source of truth: Apple build scripts in-tree)

- `Kernel/xnu/config/generate_linker_exports.sh`: non-colon lines
  as-is; colon lines `awk -F: '{print $1; print $2}'` — "we used to
  export both sides of the alias since forever; for now keep doing
  this". So the kernel linker exports **both** alias names.
- `Kernel/xnu/config/generate_linker_aliases.sh`: emits `target alias`
  (`$2 $1`) pairs for the linker.
- `Kernel/xnu/config/list_supported.sh`: `sed "s/:.*//"` lists the
  left name as the supported KPI name.
- `tools/image/kcgen.py:673` `read_export_lists()` stored
  `line.split()[0]` verbatim (`_IOLockLock:_lck_mtx_lock`), which can
  never equal an import name. A6.md §5/A1e.md already flagged
  alias-aware parsing as required; kcgen was the one consumer that
  did not do it (this is the "shared A1c kernel export gap" of
  X2.md:90-99 / A7.md — a tooling misread, not a kernel gap).

## Fix landed (kcgen + its test only; arch-neutral)

- `tools/image/kcgen.py` `read_export_lists()`: split the first token
  on `:` and add every non-empty part — both alias sides, mirroring
  `generate_linker_exports.sh`. Plain entries unchanged. Pure python,
  no arch/QEMU constants; works for x86_64 export lists identically.
- `tools/tests/test_kcgen.py`: `test_check_mode_synthetic_kernel_vas`
  (existing test, count stays 8) now writes the alias form
  `_kern_data:_kern_data_internal`, asserts `read_export_lists`
  returns both names, and still requires resolution via the left name
  plus failure without any export.

## Host verification after the fix (background logs in `out/arm64-A1g/`)

- `test_kcgen.py`: 8/8 OK rc=0 (`test_kcgen-after.log`).
- `kcgen --check` strict coalesced: rc=0,
  `CHECK PASS: 13 kexts, all undefined symbols resolve; 7 library kexts satisfied`
  (`kcgen-check-after.log`).
- `kcgen --check` strict old format: rc=0, same PASS line
  (`kcgen-check-old-after.log`).
- `kcgen` build strict vs kernel: rc=0; emitted kernelcache
  byte-identical to the pre-fix build (sha256
  `764af711014a55d8bf672b8428922a35fc944cd5d0e5586564d15f17935f9bfe`,
  14696448 B) — the fix only affects check-mode synthetic VAs and the
  unused-in-build fallback name set, so no kext load byte can change.

## Per-set differences vs x86_64 (investigated, deliberately unchanged)

7 imported symbols sit in a different set on arm64 than on x86_64.
All are inside Apple's own arch-specific `.exports` files (imported
verbatim; `EXPORTS_FILES` unions generic+arch per set,
`config/Makefile:49`), and kcgen/kernel resolution is union/global,
so set membership does not affect linking or prelinked loading:

| symbol | arm64 set (file) | x86_64 set (file) |
|---|---|---|
| `_OSSynchronizeIO` | IOKit (`IOKit.arm64.exports:1`) | — (not exported) |
| `_PAGE_SHIFT_CONST` | Libkern (`Libkern.arm64.exports:3`) | — |
| `__Z16IODTSetResolving...PFxj...` | IOKit (`IOKit.arm64.exports:4`) | IOKit (`IOKit.x86_64.exports:12`, `PFij` signature differs per arch) |
| `__ZN14IOPMrootDomain20claimSystemWakeEvent...` | IOKit (`IOKit.arm64.exports:71`) | Private (`Private.x86_64.exports:5`) |
| `__ZN15OSMetaClassBase9_ptmf2ptf...` | Libkern (`Libkern.arm64.exports:4`) | — |
| `_file_vnode` | BSDKernel (`BSDKernel.arm64.exports:1`) | Private (`Private.x86_64.exports:83`) |
| `_suser` | BSDKernel (`BSDKernel.arm64.exports:15`) | Private (`Private.x86_64.exports:85`) |

Moving entries between Apple's set files to force x86_64 parity would
bend the Apple import for no linking benefit; the symbolset contents
on arm64 are what Apple's arm64 build produces. Left intact.

## Guest proof

BULKTEST cycle313 (`fleet/test-results/A1g.md`, 2026-12-11) —
**VERIFIED end-to-end, no follow-up fix needed**:

- Host gates independently rerun by BULKTEST: `test_kcgen.py` 8/8 OK;
  `kcgen --check` strict rc=0 in BOTH coalesced and old formats
  (`CHECK PASS: 13 kexts, all undefined symbols resolve; 7 library
  kexts satisfied`) — closes the rc=1 reports from cycles307/311.
- Strict re-emit vs kernel `8f56c58e…`: rc=0, kernelcache sha256
  `764af711…` byte-identical to the staged sysroot kc and to this
  lane's pre/post-fix scratch builds; no restage needed.
- Ladder on that kc (plain, `-smp 1`): **PASS R1–R9 to `login:`**
  (R1 `RAVYNOS-LOADER-OK64`, R3 `RAVYNOS-KERNEL-LOAD64`, R4 Darwin
  banner + `kernel_bootstrap:`, R6 `corecrypto loaded` +
  `Starting pthread kext`, R7 `hfs: mounted RAVYNOS`, R8 launchd,
  R9 login). Serial counts: `panic` 0, `not loaded` 0,
  `unresolved` 0 — no kext-load regression.
- R10–R12 were not repeated in cycle313; BULKTEST notes they were
  proven minutes earlier on this byte-identical kc in cycle312
  (smp4 R10+R11 PASS; R12 FAIL on a driver-regex only, A3e-owned,
  pre-existing and unrelated to exports).
