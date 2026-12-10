# Post-D7 plan and risk register (compacted 2026-11-18)
Full original (resolved-item history, long tables): `Docs/archive/PostD7Plan-full.md`.
Milestone status lives in `Docs/DarwinBoot.md` (gate index) and `PROGRESS.md`.

## Milestones after D7
| # | Gate |
|---|---|
| D8 | commands over serial run; `ls /`; root rw; written file reads back — **passed** |
| D9a | ICU + CoreFoundation parse a plist in the guest — **passed** |
| D9b | Apple `launchctl` loads plist jobs; `init_pre_kevent()` shell route removed — **passed** |
| D10 | real entropy; `notifyd`/`syslogd` from plists survive — **passed** |
| D11 | XPC client/server through launchd over Mach — **passed** |
| D12 | Foundation builds, test tool runs in guest — **passed** |
| D13 | WindowServer draws through the GOP framebuffer, gets input — see D14/D16 |
| D14 | `/dev/fb` mappable (`d14fbtest`), draw via CoreGraphics (`d14drawtest`) — **passed on OK lines; process-exit hang open** |
| D15 | non-`-s` boot passes fsck/mount — **passed**; toll-free bridging (`CF_IS_OBJC` Apple predicate, `CF_OBJC_FUNCDISPATCHV` returning results) — **open** |
| D16 | AppKit loads in guest — **passed**; WindowServer draws + input — **open** |
Next stage proposed: multi-user boot to a login prompt (`PROGRESS.md` defect 1).

## Open policy conflicts (each needs a real replacement, not a fake success)
| Item | Needed |
|---|---|
| IOKit links `-flat_namespace -undefined,warning` (`Kernel/IOKitUser/Makefile:~291`) | two-level namespace + `-undefined error` |
| ~40 lazy IOKit imports (IOCreatePlugInInterface…, IOHID*, `_CFXPC*`, `_CC_SHA256_*`, `_CFURLResourceIsReachable`) | real implementations or remove call paths |
| libdyld lazy corecrypto (`_cc_clear`, `_ccdigest_*`, `_ccsha*_di`) | userland corecrypto before a shared cache |
| Empty stubs in `Libraries/Libsystem/stubs.c` (libtrace, libSC_info, cc_atfork, keymgr) | implement or justify |
| `-undefined dynamic_lookup` in launchd Makefile (`BSD/sbin/launchd/Makefile:42`) | remove once symaudit shows zero unresolved |
| liblaunch `launch_msg` over MIG (not Apple's socket transport) | revisit with XPC |
| CF toll-free bridging (see D15) | Apple's predicate + CF-private selectors on Foundation classes |
| CFNetwork (Security, Kerberos) headers only; GL has no implementation | build / implement |
| libm `ilogb(0)`: msun returns FreeBSD `FP_ILOGB0` | use macOS's values |

## Symbol audit
`python3 -I tools/symaudit.py "$(cd ../build/sysroot; pwd)" /sbin/launchd /bin/sh /usr/lib/dyld /bin/launchctl`
simulates dyld's bind closure and lists names no image supplies (lazy ones fail
only when called; today 155 lazy gaps). Known unresolved to fix: `_bootstrap_parent`
(`daemon()` path), `_xpc_strerror` (launchd job check-in errors), `_sallocx`
(use `malloc_size`), `___udivti3` (link clang builtins), `_au_*`/`_audit_quick_stop`
(libbsm), libdyld corecrypto. Goal: zero, then drop `dynamic_lookup`.

## Risk register
| Risk | Mitigation |
|---|---|
| Mixed OS eras (launchd 10.10-era on XNU 19.6) | treat launchd/libxpc as ours; mine PureDarwin/XPC, darling-libxpc |
| XPC minimal (`xpc_pipe_routine_reply` → `EPIPE`) | test before any daemon depends on it |
| Normal boot nearly empty (no configd; login path missing) | multi-user stage, smallest daemon set first |
| GUI is FreeBSD-bound (VT, kvm, login_cap, linux/input) | WindowServer shimmed (`WSCompat.h`); input needs `bsd/dev/evdev.c` |
| Driver gaps: no NIC kext, USB not built, PS/2 mouse missing | QEMU NIC driver; evdev + PS/2 mouse |
| Slow guest (TCG on arm64, no shared cache; not measured) | `-accel tcg,thread=multi`; x86 KVM runner for CI |
| Clean clones may not build (untracked files under `Developer/ravynOS.sdk`) | classify, commit or generate; prove on a clean clone |
| SDK header re-sync clobbers Libsystem headers | never `bmake Kernel`/edit `Developer/ravynOS.sdk` casually; recover with `bmake Libraries` |

## Prior art
PureDarwin/XPC (launchd 842.91.1 + libxpc skeleton), darling-libxpc, Apple darwin-dev
list on launchd moving into libxpc, QEMU multi-threaded TCG.
