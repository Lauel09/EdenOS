# W5 triage: every ERROR / WARN / assert in a boot (Gate 1)

Evidence: fresh `-s` boot `out/W5-triage-s2` (kernel `5855c5b9`, base `e1be12e6ea`)
plus existing `out/wsfinal`, `out/realboot-*-check`, `out/log-*`. Classification from
`tools/bootlog.py`. Ground truth: xnu tag `xnu-6153.141.1` (Darwin 19.6.0) unless
noted. "Apple-faithful" lines stay; ravyn bugs get fixed in ravyn code.

| Line (as printed) | Source | Apple prints this? | Decision |
|---|---|---|---|
| `WARNING: ignoring first page in [0x0:0x9f]` | `Kernel/xnu/osfmk/i386/i386_vm_init.c:431` | Yes — byte-for-byte in `xnu-6153.141.1/osfmk/i386/i386_vm_init.c:431` | KEEP |
| `Error unserializing built-in personalities: OSUnserializeXML: unexpected end of buffer near line 1` | `Kernel/xnu/libsa/bootstrap.cpp:943-946` | Format is Apple's, but Apple's `makedefs/MakeInc.def` has **no** `__BUILTIN,__info` sectcreate. Ravyn added one from `/dev/null` (`MakeInc.def:479`), making an empty blob. | FIX: remove the empty section; Apple's `bootstrap.cpp:925-928` treats a missing section as non-fatal. |
| `Kext ...hfs.kext - library kext ...hfs.encodings.kext not found` + `Failed to load kext ...hfs.kext` | kext loader; Info.plist dependency in `hfs.kext` | No — Apple ships `hfs_encodings.kext`. | ENVIRONMENT: my private build clone lacked the kext (the loader's `HFS_ENC_SRC` path is baked with the main-tree ROOT). Not a source bug; staged the kext into my private sysroot so boots mount root. |
| `Failed to open swap file 2` / `vm_swap_create_file failed @ N secs` | `Kernel/xnu/bsd/vm/vm_compressor_backing_file.c:64`, `Kernel/xnu/osfmk/vm/vm_compressor_backing_store.c:706` | Apple prints these if it cannot create `/private/var/vm/swapfile0`. | KEEP (faithful); ravyn's minimal root image has no `/private/var/vm` (W3 image scope — cross-lane note only). |
| `Could not open job overrides database at: /private/var/db/launchd.db/com.apple.launchd/overrides.plist: 2` | `BSD/old-launchd/support/launchctl.c:2723` (built by `BSD/bin/launchctl`) | Apple launchctl prints this only when the dir is absent; on macOS the dir always exists. | FIX: have launchd create its DB dir at startup (`BSD/sbin/launchd/launchd.c`, my path) so `open(O_CREAT)` succeeds. |
| `propertyListFromData: ... Parse error ... Next token is -` | `Frameworks/Foundation/NSPropertyList/NSPropertyListReader.m:39` (W4 owns `Frameworks/**`) | No — Apple's launchd/CF uses CFPropertyList, not this GNUstep reader. | CROSS-LANE to W4; in the crashp2 gate the malformed `org.ravyn.crashp2bad.plist` deliberately triggers it (expected there). |
| `Failed to send exception EXC_CORPSE_NOTIFY. error code: 5 for pid N` | `Kernel/xnu/osfmk/kern/task.c:2167` | YES — `xnu-6153.141.1/osfmk/kern/task.c:2122` is byte-for-byte identical. With no registered handler, `exception_triage_thread` returns `KERN_FAILURE` and Apple prints this too. | KEEP (Apple-faithful). Ravyn-only enhancement: mark the faulting thread in the register dump (the `thread` arg). |
| `getty: assertion failed ... 0x16` | `BSD/sbin/launchd/core.c:2768-2781` | No — ravyn-specific `kevent_mod` on `/dev/console` returned EINVAL. | Already FIXED in base commit (skip kevent on `S_ISCHR` stdin); verify gone. |
| `vm_page_bootstrap: ... -5861 wired pages` | `Kernel/xnu/osfmk/vm/vm_resident.c:1218` | Apple uses the same `atop_64(max_mem) - free - lopage` formula; negative means the booter under-reported RAM. Bootloader (`tools/bootloader/uefi_stub.c`) counted only `EfiConventionalMemory` while xnu treats 5 types as usable. | FIX in bootloader: report all 5 types in `PhysicalMemorySize` so `max_mem` covers every free page. |
| `hfs: set NearLowDisk` on a fresh root | HFS+ kext | Apple-faithful for a nearly-full volume. | NOTE only — belongs to W3 image sizing. |
| `WindowServer ... TIOCSCTTY: Inappropriate ioctl for device`, `Cannot hide console mouse cursor: Inappropriate ioctl for device` | `CoreServices/WindowServer/main.m:148-149` + kernel `Kernel/xnu/bsd/dev/vtty.c:163` (`default: ENOTTY`) | macOS `TIOCSCTTY` is supported on ttys; vnode layer sets `s_ttyvp` only when the driver ioctl returns 0 (`bsd/vfs/vfs_vnops.c:1527-1533`). | Kernel-side FIX (my path): make `vtty_ioctl` accept `TIOCSCTTY` with Apple's session-leader checks. WindowServer's logging is W1's path. |
| `vtty: devfs_make_node(/dev/ttyvN) failed`, `devfs: ttyvN: name slot allocation failed (Errno=17)` (older logs) | devfs/vt | No. | Not in current baseline boot; monitor. |

Apple citations: `Apple: xnu-6153.141.1 libsa/bootstrap.cpp, osfmk/kern/task.c,
osfmk/i386/i386_vm_init.c, osfmk/vm/vm_resident.c, bsd/vfs/vfs_vnops.c,
makedefs/MakeInc.def`; `Apple: launchd main/src/launchd.c`; host SDK available at
`/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk`.
