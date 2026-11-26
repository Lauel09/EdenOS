# Progress
Live status only (≤600 words). History: `Docs/PROGRESS-archive.md`; rules and
gate index: `Docs/DarwinBoot.md`.

## Goal
Build XNU + Apple-faithful userland on the macOS host and boot ravynOS: multi-user
boot to a login, then graphics.

## Status (2026-11-26, after sprint 9 merge)
- **Build:** merged `bmake -j6 world` PASS; `run-tests.sh` ALL PASSED. Post-world
  helpers in `coord/s9/merge-build.sh` (adds `A3-build-cg.sh`,
  `C2-build.sh libarchive`).
- **Boot:** qcow2 + snapshot default; savevm checkpoints. Floor PASS, phase
  21 s to `BSD root:`, 27 s to `login:`. Boot stages `/usr/share/{locale,i18n}`
  and 61 BSD-licensed Apple man pages.
- **GUI:** M5-3 Cocoa app PASS. NSColorSpace (sRGB, gamma22, P3, Adobe, device)
  and `colorUsingColorSpace:` match host to 1e-4. Real libxkbcommon keymaps:
  11/11 host key tuples, dead keys. Cursor probe crash fixed.
- **SkyLight:** clean-room from `Docs/specs/` (hy4+REA specs, separate
  implementer): 73 probe lines host-identical; exports 152 -> 157; missing
  2052 -> 1944.
- **Libraries:** CommonCrypto clean-room, 71/223 `_CC*` (CFB/OFB/CTR, DES/3DES,
  CAST, Blowfish, GCM, CMAC, key wrap, KDFs). libarchive now uses it (no shims).
  libcache clean-room. Export gap 4456 -> 4200.
- **Locale:** Apple Libc category loading + DARWIN collation: 21/21 fields,
  strcoll/strxfrm host-identical.

## Sprint 9 (merged 2026-11-26)
D0-D7 merged, no conflicts, 52/55 gates first pass; merge fixes made all PASS:
D7 absolute SRCS broke `world` (`.PATH` now); clean-room `CC_MD5`/`CC_SHA1`
chunked + long-tail padding bugs (xar sumcheck; new `X4-digest-fuzz.sh`,
18000 cases vs host); D2 probe enum clash. `coord/s9-MERGED`.

## Open defects / decisions (priority order)
1. RE requests D7-1..4 unanswered (responsibility SPIs, private XPC, cache
   hash): `coord/s9/RE-REQUESTS.md`. RE lane idled after 42 min.
2. CommonCrypto: RSA/EC/DH/BigNum/CKG (152 exports) out of scope so far.
3. Right Alt/Ctrl: guest i8042 sends raw E0 codes (no level-3 / Control).
4. mandoc UTF-8 typography; `man.sh` sysctl path; guest `md5 -q` SIGSEGV.
5. SkyLight rows blocked without an initialized WS connection; `SLPS*` tier.
6. hfs.py symlink modes 0777 vs Apple 0755.

## Gotchas (each cost hours)
- Kernel-only rebuild: `bmake -f tools/kbuild-safe.mk kseq`.
- Never run `bmake world`/`Libraries`/`Kernel` in a worktree (rebuilds LLVM).
- bmake does not rebuild on header or CFLAGS changes: delete the component's
  objects (objc4 after `NSObject.h`, hfs after flags).
- Build products in a **source** dir (e.g. from a helper run in the main
  tree) are found via `.PATH` and break `world` links: delete them.
- Gate scripts must work from both the main tree and `wt/<ID>/ravynos`.
- Phase timing: boots on an idle host run under `taskpolicy -b` (E-cores,
  ~6x slower on the M4); timed boots must use `--fast`.
- A library staged into `SYSROOT_DIR` by two components: last writer wins
  (CoreText vs Apple libiconv/liblzma, s8). Check `otool -L` versions.
- Never parallel-gate while another gate writes into the sysroot: the image
  stamp changes and drops savevm snapshots (C7 checkpoint). Probes go to
  `/usr/local/bin`, never Apple paths.
- Fuzz clean-room crypto against the host with chunked input; vectors miss it.
- zsh does not word-split `$var`: use `eval` or a sh script for command lists.
- Boot: `tools/xnu-boot.sh [--boot-args -s] --serial-input F --out out/X`;
  `tools/tests/Y4-regfloor.sh` runs the regression floor.

## Next steps
1. RE lane: serve RE-REQUESTS in a loop until the cap, then D7-1..4.
2. CommonCrypto asymmetric (RSA/EC) clean-room, gated against host.
3. i8042 extended scancodes; WS-connected SkyLight probes.

## Pointers
`Docs/DarwinBoot.md` · `Docs/ErrorReporting.md` ·
`Docs/archive/DarwinBoot-log.md` · `Docs/PROGRESS-archive.md` (sprint 4-7 detail).
