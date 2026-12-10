# Licenses

ravynOS has **no single project license**. The tree is a mosaic of
Apple, FreeBSD, and third-party components, each under its own terms.
This file is the index; the per-component `_PROVENANCE` files and
per-file license headers govern where they differ. Keep every notice
when redistributing any part of this tree.

| Component | License (SPDX) | Evidence |
|---|---|---|
| Kernel/XNU, `Kernel/Extensions/*`, libkmod | APSL-2.0 (some APSL-1.1) | `Kernel/_PROVENANCE`; `@APPLE_OSREFERENCE_LICENSE_HEADER` in sources |
| Libraries: Libsystem, libdispatch, dyld, libpthread, CommonCrypto, libplatform, libmalloc, libnotify, Libinfo | APSL-2.0 | `Libraries/_PROVENANCE` |
| ICU (`Libraries/ICU`) | Unicode-3.0 | `Libraries/_PROVENANCE`, `Libraries/ICU/LICENSE` |
| libxml2, zlib, libiconv (BSD variants), OpenBSM | MIT / Zlib / BSD-2/3-Clause (per file) | `Libraries/<name>/LICENSE` |
| Developer toolchain: cctools, ld64, mig | APSL-2.0 | `Developer/Default.xctoolchain/_PROVENANCE` |
| Vendored LLVM/clang/lld (swiftlang llvm-project) | Apache-2.0 **WITH LLVM-exception** | `Developer/Default.xctoolchain/_PROVENANCE` |
| tapi | NCSA | `Developer/Default.xctoolchain/_PROVENANCE` |
| dtrace_ctf | APSL-1.1 / CDDL-1.0 / LGPL-2.0 (per file) | `Developer/Default.xctoolchain/_PROVENANCE` |
| unifdef, xar | BSD-2-Clause / BSD-3-Clause | `Developer/Default.xctoolchain/_PROVENANCE` |
| ravynOS.sdk headers (copyfile, CarbonHeaders, availability.h) | APSL-2.0 / Apache-2.0 | `Developer/ravynOS.sdk/_PROVENANCE` |
| ISO loader / image assembly (`ISO/`) | BSD-3-Clause | `ISO/LICENSE` |
| BSD userland & libraries (`BSD/`) | BSD-2-Clause (FreeBSD lineage, per-file headers govern) | `SPDX-License-Identifier` comments in sources |
| `GNU/bin/bash` (+ readline) | GPL-3.0 | `GNU/bin/bash/COPYING` |
| `GNU/bin/dmidecode` | GPL-2.0 | `GNU/bin/dmidecode/LICENSE` |
| `contrib/libarchive` | BSD-2-Clause | `contrib/libarchive/COPYING` |
| `contrib/mandoc` | ISC-style (see file) | `contrib/mandoc/LICENSE` |
| `Frameworks/Foundation`, `Frameworks/CoreFoundation.old`, `Frameworks/CoreServices` | Copyright-notice lists; per-file headers govern | `<dir>/LICENSE.txt` |
| Ravyn-original code (e.g. `tools/`, `Kernel/ravynkern/`, new work) | As stated in each file; unmarked files are all-rights-reserved by their authors | File headers |

## What this means for redistribution and rebranding

- A modified or renamed distribution of this tree remains under the
  per-component terms above. Renaming the product does not relicense
  anyone else’s code, and no downstream recipient may apply a single
  license (GPLv3 included) to the whole tree: the APSL components in
  particular are not GPL-compatible and may not be relicensed by
  downstream redistributors at all.
- Permissive components (BSD, MIT, Zlib, NCSA, Apache-2.0-with-
  exception) may be included in works under other licenses, but their
  notices and conditions travel with the files.
- APSL components: keep the license header in every file; when
  distributing modifications, honor APSL’s source-availability terms.
- Your own new code: license it as you choose and say so in the file
  header. That choice governs only the files you authored.
- Rebranding checklist: change product-name strings, installer/volume
  names, and logos freely; do **not** rename Apple-compatibility paths
  (`/System/Library/…`, install names, Mach-O identifiers) — those are
  functional ABI, not branding. Do not use contributor names or marks
  to imply endorsement (BSD-3-Clause §3 for the ISO code; keep all
  other notices intact).
- `AGENTS.md` additionally forbids copying GPL-licensed code into this
  tree as a project rule, independent of the legal analysis above.

When adding an imported component, add its `_PROVENANCE` entry and a
row above in the same commit.
