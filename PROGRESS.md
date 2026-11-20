# Progress
Live status only (≤600 words). History: `Docs/PROGRESS-archive.md`; rules and
gate index: `Docs/DarwinBoot.md`.

## Goal
Build XNU + Apple-faithful userland on the macOS host and boot ravynOS: multi-user
boot to a login, then graphics.

## Status (2026-11-20, after sprint 2 merge)
- **Build:** `bmake world` builds toolchain, XNU+kexts, Libsystem, dyld, ICU,
  CoreFoundation, Foundation, Onyx2D, CoreGraphics, OpenGL(stub), CoreText,
  CoreData, QuartzCore, AppKit, BSD userland. `bmake world` post-merge currently
  FAILS in `BSD/usr.bin/zsh` (SDK `grp.h`/`ssp` header re-sync); recovery is to
  restore the working SDK headers (see gotchas), then `bmake libraries`/zsh.
  Component rebuild scripts (`tools/tests/w1-build-*.sh`) work.
- **Boot:** single-user (`-s`) and multi-user getty/login to zsh both work;
  Apple `fsck_hfs` clean on real-image boots. `/dev/fb` 1280x800 maps; WS
  composites; draw proof (`drawshot`, `wsdrawshot`) PASS.
- **Graphics (sprint 2):** **first AppKit window is on screen** — a bundleless
  `NSWindow` connects, creates its surface and composites solid green
  (`w1-check-appkitwin.sh` PASS, out/W1-appkitwin-16). **Two-process stacking**
  proved: z-order on `orderFront:`, re-composite and exposed-area redraw on
  move (`w1-check-stack.sh` PASS, out/W1-stack-1). WS no longer fights the
  text console (no `TIOCSCTTY`/`CONS_MOUSECTL` lines).
- **Input (sprint 2):** real QMP keys/mouse reach evdev via per-vector IRQ1/12
  dispatch; `KEY_SPACE` fidelity fixed; AppKit keyCode carries `kVK_*`; QMP
  `root` login works (out/W2-consolegate-g4a). Cursor-to-app and the final
  console-gate key-duplication remain open.
- **Userland (sprint 2):** Apple-parity command suite enabled in `/bin`,
  `/usr/bin`; host/guest parity 28/28 PASS (out/W3-parity-final). `gzcat`
  POSIX semantics fixed. `cp`/`dd`/`mv`/`stty`/`sort` still blocked on Apple
  SDK API differences.
- **SkyLight (sprint 2):** `SkyLight.framework` with Apple install name, CoreGraphics
  upward re-export, CGS pack/connection/window core over the unchanged `rpc.h`;
  host/guest CGS probes match (25 + 15 lines). ABI gap tracked by `abidiff.py`.
- **Clean boot (sprint 2):** Apple root layout staged (`/private/var/vm`,
  launchd.db, /Users, /Applications); plist parsing now goes through
  `CFPropertyList`; clean-boot gate PASS (out/W5-cleanboot3). Swap EROFS remains
  (Apple SSV needs a writable Data volume).

## Open defects (priority order)
1. Titled-window text crashes AppKit (SIGSEGV after `setTitle:` modify RPC;
   W1 out/W1-appkitwin-{17,18,19}); empty-title windows draw frame + art fine.
2. `bmake world` zsh SDK-header re-sync failure; restore SDK headers before
   full rebuilds.
3. libinput udev device discovery (W2 gates 2/3); console key duplication.
4. Swap writable Data volume; `cp`/`dd`/`mv`/`stty`/`sort` ports; 133 lazy
   symaudit gaps.

## Gotchas (each cost hours)
- Kernel-only rebuild: `bmake -f tools/kbuild-safe.mk kseq`.
- Never run `bmake Kernel`/`darwin-gate.sh` casually, or edit
  `Developer/ravynOS.sdk`: `bmake world` re-syncs its headers over Libsystem's
  and breaks compiles (notably `grp.h`: `__size_t`/`__gid_t` undefined). Recovery:
  restore the known-good SDK headers from a pre-rebuild copy, then `bmake Libraries`.
- `SUBDIR=<dir>` as an env var leaks into child makes; link frameworks with
  `-F${SYSROOT_DIR}/System/Library/Frameworks` first; never `-undefined dynamic_lookup`.
- `--stop-on` must not match the echoed command line; check exit markers.
- Under 5-worker load pass `--secs 600+`; bootslots are shared (2 at a time).
- Cloned builds key objdirs by the original source path; `hfs_encodings.kext`
  fallback fixed in xnu-boot.sh (commit 3ba73e7cc9).

## Next steps
1. Fix titled-window text drawing; land WS read RPCs for SkyLight.
2. Debug libinput udev discovery; rerun W2 gates 2–4.
3. Restore SDK headers, land writable `/private/var`, re-run `bmake world`.

## Key commands
- Build: `bmake world` / kernel-only `bmake -f tools/kbuild-safe.mk kseq`
- Boot: `tools/xnu-boot.sh [--boot-args -s] --serial-input F --test-job P --out out/X`
- Gates: `tools/tests/w1-{check-appkitwin,check-stack,regfloor}.sh`,
  `w3-cmdparity.sh`, `w4-cgs-probe.sh`, `w5-cleanboot.sh`
- Audit: `python3 -I tools/symaudit.py ../build/sysroot ROOT...`

## Pointers
`Docs/DarwinBoot.md` · `Docs/ErrorReporting.md` · `Docs/PostD7Plan.md` ·
`Docs/archive/DarwinBoot-log.md` · `Docs/PROGRESS-archive.md` (sprint 2 detail).
