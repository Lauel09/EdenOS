# W4 baseline: abidiff vs Apple SDK export lists

`tools/abidiff.py` compares every ravyn dylib's exported symbols (`nm -gU`,
matching `LC_ID_DYLIB`) against the x86_64-macos export list in the Apple SDK
`.tbd` with the same install name. Ground truth:
`/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk` (real path
`MacOSX26.0.sdk`). Framework version letters are normalized
(`Versions/A` == `Versions/C`) so ravyn binaries match Apple's `.tbd`s.

## Invocation

```sh
python3 -I tools/abidiff.py ../build/sysroot \
    --csv out/w4-abidiff.csv --details out/w4-abidiff-details.csv
```

## Baseline counts (sysroot cloned from `$RT/build`, 2026-11-19)

- SDK `.tbd` install names indexed: **5326** (including normalized aliases)
- ravyn dylibs discovered: **53**; matched to an SDK `.tbd`: **44**
- Aggregate across matched libs: **missing 47494, extra 8450, elsewhere 1601**

These absolute counts are dominated by Apple's modern SDK exporting APIs that
ravyn does not implement at all (Foundation 15255, System/libSystem.B 9342,
AppKit 7131, CoreGraphics 4783, QuartzCore 1677, OpenGL 1438, IOKit 1096,
CoreText 981, CoreData 816). They are the baseline, not a gate: the regression
check (backlog item 6) requires only that the **missing count not increase**.

Libraries with small, tractable gaps (candidates for backlog items 2–3):

| SDK tbd | sdk exports | ravyn exports | missing | extra | elsewhere |
|---|---|---|---|---|---|
| libcommonCrypto | 245 | 1 | 245 | 1 | 1 |
| libcompiler_rt | 148 | 0 | 148 | 0 | 0 |
| libmacho | 90 | 72 | 18 | 0 | 0 |
| libquarantine | 78 | 7 | 71 | 0 | 0 |
| libremovefile | 14 | 12 | 2 | 0 | 0 |
| libsystem_c | 1350 | 1338 | 60 | 48 | 2 |
| libsystem_coreservices | 18 | 4 | 14 | 0 | 0 |
| libsystem_darwin | 75 | 65 | 12 | 2 | 2 |
| libsystem_dnssd | 61 | 49 | 27 | 15 | 0 |
| libsystem_info | 431 | 549 | 6 | 124 | 0 |
| libsystem_kernel | 1562 | 1211 | 376 | 25 | 1 |
| libsystem_m | 846 | 381 | 530 | 65 | 0 |
| libsystem_malloc | 118 | 99 | 35 | 16 | 0 |
| libsystem_platform | 191 | 187 | 45 | 41 | 0 |
| libsystem_pthread | 209 | 188 | 23 | 2 | 0 |
| libsystem_sandbox | 162 | 4 | 158 | 0 | 0 |
| libsystem_trace | 195 | 50 | 179 | 34 | 1 |
| libdispatch | 358 | 323 | 75 | 40 | 0 |
| libdyld | 208 | 206 | 95 | 93 | 35 |
| libxpc | 805 | 277 | 666 | 138 | 0 |

## symaudit baseline (boot closure)

Current `tools/symaudit.py` over the staged boot roots:

- images: 108
- MISSING LIBS: `/usr/lib/libp2missing.dylib` (intentional crashp2dyld gate)
- LOAD-TIME UNRESOLVED (non-weak): 0
- LAZY UNRESOLVED (warning): **139** (weak-unresolved 0)

Unique lazy-undefined symbols (by group):

- GL/CGL + `CGSOrderedWindowNumbers` (allowed by name, per W4.md context):
  QuartzCore 39, AppKit 12, CoreGraphics 5 — 56 occurrences.
- CommonCrypto `CC_SHA256_{Init,Update,Final}` — 2 images (IOKit, launchctl).
- IOKit HID/plugin APIs (`IOHIDEvent*`, `IOCreatePlugInInterfaceForService`,
  `IODestroyPlugInInterface`) — 2 images (IOKit, launchctl).
- libdyld → libSystem CoreCrypto: `_cc_clear`, `_ccdigest_init`,
  `_ccdigest_update`, `_ccsha1_di`, `_ccsha256_di`, `_ccsha384_di` — 6.
- `_p2_missing_dylib_symbol` — 1 (intentional crashp2dyld gate).

Note: sysroot `System.framework` tbd install name is `/usr/lib/libSystem.B.dylib`;
abidiff matches it to `libSystem.B.tbd`'s re-export closure via the normalized
install name.
