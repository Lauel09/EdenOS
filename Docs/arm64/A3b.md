# Lane A3b — arm64 userland completion + root filesystem

Successor of A3 (Docs/arm64/A3.md: Libraries+BSD arm64 PASS). Owner:
Libraries/, BSD/, Kernel/IOKitUser, tools/mkimage.sh,
tools/tests/wA3-build-arm64.sh, this file. Not owned: Frameworks/
(CoreFoundation), loader (A2e), osfmk/pexpert (A1c), PCI/AHCI kexts (A7).

## Result

`Kernel/IOKitUser` scoped arm64 build PASS (run6, -j2, buildlock):
`libIOKit.a` + `IOKit.framework/Versions/A/IOKit` (Mach-O arm64,
install name /System/Library/Frameworks/IOKit.framework/Versions/A/IOKit)
in sysroot-arm64 + arm64 SDK. `BSD/sbin` scoped PASS: `sbin/fsck_hfs`
and `sbin/newfs_hfs` (arm64) now staged — previously skipped/absent.
`SystemLibrary` scoped PASS: `SystemVersion.plist` staged.
`tools/mkimage.sh --arch arm64 --format real` host build PASS with
`--verify` (out/arm64-A3b/mkimage.log): HFS root 3115 files incl.
launchd, /etc skeleton, getty plist, login/getty, 14 kexts; ESP
BOOTAA64.EFI + kernel aliases. Contents host-verified by read-only
hdiutil attach (all key files present, launchd/dyld/libSystem arm64).
`tools/tests/wA3-build-arm64.sh` extended, 36 checks PASS on host
(tools/tests/wA3-build-arm64.host.txt). Guest ladder run filed:
fleet/test-requests/A3b.md (R1–R3 regression check; R7–R9 gated on
A1c's kernel reaching IOKit matching).

## IOKitUser fixes (Kernel/IOKitUser/Makefile, arch-neutral ordering)

1. copy_headers race: `all:` listed `copy_headers ${FRAMEWORK}
   to-sysroot` as parallel prereqs; under -j2 objects compiled before
   the SDK headers landed (`IOKit/hid/IOHIDEvent.h file not found`,
   runs1–4) and `to-sysroot` copied an empty framework. Now
   `all: copy_headers .WAIT libkxld.a kext.subproj ${FRAMEWORK} .WAIT
   to-sysroot` and `to-sysroot: ${FRAMEWORK}` (Makefile:299-310 area).
2. libkxld.a copy skipped when the objdir file pre-existed from an
   earlier run against a different SDK (`ld: library not found for
   -lkxld` on a fresh arm64 SDK). Target is now `.PHONY` (sub-make is
   incremental) + `mkdir -p` the SDK kernel lib dir (Makefile:494+).
3. (Prev. session) stubs/msgtracer_client.c `va_start(args, domain)`
   arg order (arm64 clang hard error); Makefile.kxld arm64 PAGE_SIZE
   shim (kxld-arm64-pagesize.h, 16K pages per host sysconf probe).

Link note: the framework links `-framework CoreFoundation` against
the x86_64-only CF in the arm64 SDK with `-undefined,warning`, so the
arm64 IOKit binary records the CF dependency (compatibility 150.0.0)
but cannot resolve CF symbols at runtime until an arm64
CoreFoundation.framework is staged (see INFO_NEEDED). The login path
does not load IOKit.framework (launchd/login/getty: libSystem only).

## BSD/sbin completion (BSD/sbin/Makefile:5-9 guard retained)

- newfs_hfs: PROG was `fsck_hfs` (upstream copy bug — would have
  overwritten sbin/fsck_hfs); now `PROG=newfs_hfs`, added to SUBDIR
  under the existing libIOKit.a-exists guard next to fsck_hfs.
- fsck_hfs/newfs_hfs/mount_hfs + dfalib: `${ROOT_BINARY_DIR}` →
  `${MAKEOBJDIRPREFIX}` in -L and libIOKit.a paths (A3 change,
  verified working: both tools link the arm64 libIOKit.a).
- Root-critical parity with the x86 sysroot now holds for: sbin/*
  (launchd, mount, mount_hfs, fsck, fsck_hfs, newfs_hfs, dmesg,
  reboot/shutdown/halt/poweroff), bin/sh, usr/bin/login,
  usr/libexec/getty, LaunchDaemons/com.apple.getty.plist,
  private/etc/{gettytab,paths,paths.d}, SystemVersion.plist.
  Remaining x86-only items are correctly absent on arm64 (x86 kexts)
  or pre-existing gaps in both sysroots (usr/bin/launchctl absent in
  x86 too — BSD/bin/launchctl never staged by either arch build).

## mkimage / boot-args coordination

- `--format real` arm64 root = stage_root copies sysroot-arm64, then
  stage_minimal_root adds the Darwin skeleton + BSD/etc files
  (passwd/group/master.passwd/shells/profile/zprofile/zshrc/hosts —
  hosts added this lineage) with Apple modes; symlinks etc/var/tmp.
  Arch-generic already; A3b verified the arm64 image carries them
  (hdiutil list: private/etc has all 11 entries).
- ESP staging (A6b, retained): BOOTAA64.EFI via ensure_arm64_loader,
  kernelcache→EFI/KERNEL(+aliases) when present else plain kernel;
  PE machine checked vs --arch. Kernelcache is currently ABSENT from
  sysroot-arm64 (A6b regenerates; ladder R6 NOT-YET until then, not
  an A3b regression).
- Boot-args: `rd=` stays UNSET (Docs/arm64/A7.md §4, x86 reference
  identical: kernel finds AHCI HFS root via the storage stack).
  mkimage writes \boot-args only when --boot-args is passed
  (tools/mkimage.sh:832); the ladder passes none. If A1c's
  IOFindBSDRoot ever needs an explicit root, A7 supplies the exact
  `rd=diskXsY` string for the ESP file. No conflict with A2e found.

## INFO_NEEDED (Frameworks lane — not an A3b edit) — RESOLVED by A3c, see addendum below

arm64 CoreFoundation cannot build: Frameworks/CoreFoundation/
CFInternal.h:145-153 defines HALT only for __i386__/__x86_64__
(116 HALT; uses across CF sources; first failure CFArray.c:869).
Exact fact needed: Apple's arm64 HALT spelling in upstream
CoreFoundation (sources tried: in-tree CFInternal.h x86-only forms;
host SDK ships no CFInternal.h). Suggested guard shape for the
Frameworks owner: `#elif defined(__arm64__)` branch beside the x86
ones — spelling to be taken from Apple CF source, not guessed here.
Also flag: Frameworks/CoreFoundation/Makefile picks
CFUnicodeData-B.mapping (big-endian) for any non-x86_64 CpuArch;
arm64 is little-endian (needs the -L mapping) — same owner.

## Verification

- Host: wA3-build-arm64.sh PASS (36 per-check lines, .host.txt);
  mkimage --verify OK (disk 2 partitions, esp 52 files, hfs 3115);
  hdiutil read-only attach list + `file` arch checks above.
- Guest: fleet/test-requests/A3b.md → BULKTEST round 1 (cycle125,
  2026-12-11 11:54): image build+verify PASS (manifest confirms
  IOKit/fsck_hfs/newfs_hfs/SystemVersion.plist/hosts staged), R1/R2/R3
  PASS unchanged on A1c build9 kernel; R4/R5 FAIL and R7–R9 FAIL are
  kernel-gated (serial stops after [A1c] lines + "Boot version: ",
  before IOKit/storage — no "Still waiting for root device"), R6
  NOT-YET (kernelcache absent). No A3b fix resulted; R7 retest when
  A1c reaches IOKit matching (see fleet/test-results/A3b.md).

## A3c addendum — arm64 CoreFoundation + CF-dependent relinks (2026-12-11)

Successor lane A3c (owner: Frameworks/CoreFoundation, IOKit framework +
fsck_hfs build glue, mkimage, this file). INFO_NEEDED above resolved.

### CoreFoundation arm64 build PASS

`Frameworks/CoreFoundation` scoped arm64 build (a3-scoped.sh pattern,
buildlock, -j2) PASS into sysroot-arm64 + ravynOS-arm64.sdk; x86_64
sysroot/SDK CF verified still x86_64 afterwards. Fixes (all guarded;
x86_64 paths byte-identical):

1. `CFInternal.h`: `#elif defined(__arm64__)` HALT branch beside the
   x86 ones (`brk #1` + `kill(getpid(),9)` + `__builtin_unreachable()`).
   Evidence: upstream apple-oss-distributions/CF `CFInternal.h` is
   identical x86-only (no arm64 spelling published there); host probe
   — clang `--target=aarch64-apple-darwin` `__builtin_trap()` emits
   `brk #0x1` (0xd4200020); in-tree precedent
   `Libraries/Libsystem/libsystem_pthread/pthread_asm.s:266` `brk #1`.
   `CFBase.c` `__HALT()` got the matching arm64 `brk #1` branch.
2. `Makefile`: `CpuArch` aarch64/arm64 now selects
   `CFUnicodeData-L.mapping` (little-endian) instead of `-B`.
   Verified byte-exact: `__UNICODE,__data` in the built binary equals
   the -L file (otool -s, word-swapped compare; -B mismatches).
3. `Makefile`: arm64 compiler-rt from `${RAVYN_SDKROOT}/usr/lib/
   libclang_rt.osx.a` (ICU precedent; objdir path is x86-only).
4. `Makefile`: arm64-guarded `CFLAGS += -D__DARWIN_ONLY_64_BIT_INO_T=1`.
   CF compiles with `-I Kernel/xnu/bsd` first; bsd `sys/cdefs.h`
   leaves it undefined for macOS, giving stat/fstat/readdir the
   `$INODE64` asm suffix (`bsd/sys/stat.h:560-595`). Arm64 libSystem
   exports only plain symbols (lane A3: no legacy inode variants), so
   the run2 link failed on `_stat$INODE64` etc. Same -D A3 used for
   objc4/dyld/libsystem_kernel.

Result binary: arm64, id
`/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation`,
compat 150.0.0 / current 1153.18.0, deps libSystem/libicucore/libobjc,
1127 exported text symbols, 291 `brk #0x1` sites (inlined HALT).

### IOKit / fsck_hfs relinked against real arm64 CF

- `Kernel/IOKitUser/Makefile`: arm64 drops `-undefined,warning` for
  `-undefined,dynamic_lookup` (x86_64 unchanged). A strict link was
  tried first and fails on 35 pre-existing undefineds identical on
  x86_64 (x86_64 IOKit: 514 undef): 28 IOKit-internal HID symbols with
  no definition anywhere in IOKitUser, 4 CF-private SPI symbols
  (`__CFRunLoopSetOptionsReason`, `__CFXPC*` ×3) exported by neither
  CF build, `_xpc_dictionary_get_remote_connection`. Not fixable by
  link glue; recorded here as the pre-existing gap.
- `BSD/sbin` fsck_hfs/newfs_hfs relinked (executables already default
  to dynamic_lookup). Dep lines now record CF current 1153.18.0.
- Verified with host llvm-nm: IOKit references 197 public CF symbols
  (`_CF*`/`_kCF*`), fsck_hfs 64, newfs_hfs 65 — unresolved count 0
  against arm64 CF exports for all three.

### Image + checks

- `mkimage --arch arm64 --format real --verify` PASS (out/arm64-A3c/):
  VERIFY OK hfs=3187 files, esp=52; manifest + read-only hdiutil mount
  confirm arm64 CoreFoundation.framework staged with IOKit/fsck_hfs.
- `tools/tests/wA3-build-arm64.sh` extended (CF arch sysroot+SDK,
  install name, IOKit→CF dep, LE unicode-data byte compare, per-binary
  CF symbol resolution, x86_64 CF untouched): 45 PASS, host output in
  `tools/tests/wA3-build-arm64.host.txt`.
- Guest retest filed: fleet/test-requests/A3c.md (image retest only;
  R4+ remain gated on A1c's kernel).

## A3d addendum — arm64 userland boot-readiness audit (2026-12-11)

Successor lane A3d (owner: userland build glue, Frameworks/, Libraries/
arm64 staging, mkimage, tools/tests/ checker, this file). Goal: the
launchd -> getty -> login -> sh path is loadable the moment A1d's kernel
mounts root. All host-side; no boots (bulk lane). Checker:
`tools/tests/wA3d-bootpath-arm64.py` (+ `.host.txt` beside it).

### Checker semantics (dyld-faithful)

Mach-O load commands are parsed directly (LC_LOAD_DYLIB/WEAK/REEXPORT/
UPWARD + LC_RPATH with @rpath/@loader_path/@executable_path expansion);
symbols come from `llvm-objdump --macho --bind/--lazy-bind/--weak-bind/
--exports-trie` (the dyld view — symtabs miss re-exported imports such
as `_memcpy` via libsystem_platform, and dead symtab undefineds with no
bind op are ghosts dyld never resolves, e.g. launchctl's 425). Rules:
unresolved *eager* bind = FAIL (load-time); unresolved *lazy* bind =
FAIL unless the identical (file, symbol) is lazily unresolved in the
reference root (reported WARN, counted as parity-lazy, never hidden);
weak binds = WARN; wrong-arch/missing dylib = FAIL; install-name
mismatch = WARN. Boot set: launchd, launchctl, getty, login, sh, zsh,
false, fsck, fsck_hfs, newfs_hfs, mount, mount_hfs, dmesg, reboot,
shutdown, halt, poweroff, path_helper, ravyn-loadagents (script;
`#! /bin/sh` checked), dyld, every LaunchDaemons/Agents plist program,
and any /etc/rc* Mach-O (none either arch — launchd is PID 1).

### Result: arm64 closure clean (59 files, 0 missing)

- arm64 sysroot: PASS — 0 FAIL, 0 unresolved non-parity binds, 59-file
  closure all arm64, parity-lazy=35 (below). x86_64 sysroot (same
  checker, arm64 as ref): only FAIL is `sbin/newfs_hfs` present in the
  arm64 ref and absent in x86 (pre-existing x86 gap, A3b PROG-bug
  lineage; staging it needs an x86 build, out of scope). Image root
  (out/arm64-A3d/a3d.hfs.img mounted RO): PASS, same counts.
- dyld: every boot executable carries LC_LOAD_DYLINKER=/usr/lib/dyld +
  LC_MAIN; /usr/lib/dyld itself is MH_DYLINKER with
  LC_ID_DYLINKER=/usr/lib/dyld, LC_UNIXTHREAD entry, zero loads. The
  kernel path is read from `Kernel/xnu/bsd/kern/mach_loader.c:2668`
  (DEFAULT_DYLD_PATH; non-DEBUG builds strcmp the LC_LOAD_DYLINKER
  string), so checker and kernel cannot silently drift.

### Real bug found+fixed: arm64 launchctl dropped its IOKit load

Pre-fix arm64 `bin/launchctl` had no IOKit LC_LOAD, recorded CF
current 4201.0.0 (staged CF is 1153.18.0), and left 5 public IOKit
symbols (`_IOKitWaitQuiet`, `_IOObjectRelease`,
`_IORegistryEntryCreateCFProperty`, `_IORegistryEntryFromPath`,
`_kIOMasterPortDefault`) lazily unresolved — dyld would fail on first
use; launchctl is on the login path (`usr/libexec/ravyn-loadagents`
calls `/bin/launchctl asuser ...` from /etc/profile). Root cause in
the BSD scoped log: `ld: ignoring file .../ravynOS-arm64.sdk/.../
IOKit.framework/IOKit, building for macOS-arm64 but attempting to link
with file built for macOS-x86_64` — the Dec-10 build predated A3c's
arm64 IOKit relink; it was the only such warning in the whole BSD log.
Fix: no source change — deleted launchctl objects and relinked
(`a3-scoped.sh BSD/bin/launchctl`, buildlock, exit 0). Now records CF
1153.18.0 + IOKit load, matching x86_64 (645 vs 646 symtab undefs).
wA3 extended with launchctl arch + IOKit/CF dep checks: 49 PASS.

### Parity-lazy 35 (pre-existing both arches, not an arm64 gap)

IOKit.framework itself lazily binds 35 symbols exported by neither
arch's IOKit/CF: 28 IOHID-event/service privates, `__CFXPC*` x3,
`___CFRunLoopSetOptionsReason`, `_IOCreatePlugInInterfaceForService`,
`_IODestroyPlugInInterface`, `_xpc_dictionary_get_remote_connection`
class (A3c addendum). All lazy (zero eager), byte-identical sets on
x86_64, and x86 launchctl runs in-guest today — boot paths never call
them. Defining them needs IOKitUser/HID sources that do not exist
in-tree (A3c); stubbing would invent behaviour. Filed as the standing
parity debt; checker WARNs them with exact count.

### /etc + plists: consistent; ttys/pwd.db/PAM absent by design

- LaunchDaemons: only com.apple.getty.plist, byte-identical both
  arches (program /usr/libexec/getty std.115200 `-`, console fds);
  private/etc/{gettytab,paths} byte-identical.
- master.passwd/passwd/group/shells/profile/zprofile/zshrc/hosts are
  absent in both sysroots and staged by mkimage stage_minimal_root
  from BSD/etc (tools/mkimage.sh:406) — verified present in the image
  mount; root shell /bin/zsh present. /bin/csh is listed in shells but
  absent in both roots (WARN; only chpass/ftpd would use it).
- /etc/ttys, /etc/pwd.db, /etc/pam.d/login: absent in BOTH roots
  (checker PASS-note). No reader exists on the ravyn boot path:
  getty is launched by the launchd plist with `-` (fds already open),
  not init/ttys; libsystem_info's file module reads master.passwd
  directly (`file_module.c` `_fsi_get_user`); login.c's header states
  "no utmp/utmpx accounting, no PAM, no Kerberos" and authenticates via
  getpwnam+crypt (BSD/usr.bin/login/login.c). The host Mac's ttys/pam.d
  files are therefore not staged — inventing them would not match the
  working x86 reference. If a future reader appears, the checker FAILs
  (present-in-ref/absent-here) until both arches stage it.

### Image

`mkimage --arch arm64 --format real --verify` PASS (out/arm64-A3d/):
VERIFY OK hfs=3187, esp=52; manifest + RO mount confirm launchctl
(IOKit load retained, per checker), master.passwd, getty plist.
Guest retest filed: fleet/test-requests/A3d.md (image-only until A1d
reaches root mount; R8/R9 then expected to pass unchanged).
