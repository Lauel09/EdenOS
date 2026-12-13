# tools/xnu

Auto-update pipeline for the XNU base. Design: Docs/kernel/K1.md.

- update.sh <tag>: shallow-fetch the Apple OSS tag, apply the patch stack, build arm64 out of tree; --file-req appends an R-ladder request, --rebase stops at a conflicting patch, --no-build stops after patching.
- base.txt: pinned tag and commit sha.
- patches/series: ordered patch-dir names; each dir holds NN-*.patch git-format diffs, one feature per dir.
- symalias.sh: host wrapper that feeds make_symbol_aliasing.sh an SDK containing availability.pl.
