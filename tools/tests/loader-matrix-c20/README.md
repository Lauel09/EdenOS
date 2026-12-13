<!-- SPDX-License-Identifier: MPL-2.0 -->
# loader-matrix-c20 (CANON Phase 1)
- build.sh [outdir]: host clang builds lcprobe for minos 11,12,13,14,15,26,27 (SDK26 numbering jumps 15 to 26) x chained/classic, one flat-namespace exe, rpath libs, signed/tampered/brokensig/unsigned variants of varbase exe and libdlvar dylib (via ../codesign-parity/makevariants.py), textfile.
- run.sh [dir]: header block (LC_BUILD_VERSION, chained flag, classic/chained lib values, weak+dup, dyld minos/sdk SPI) for every exe; full block (sysctls, forked mmap/mprotect matrix, forked dlopen matrix) on m13-chained; flat exe header.
- Host output: lcprobe.host.txt beside this file. Guest output must match per line; classified variants enumerated in Docs/compat/C20.md.
- Caveat: mmap fresh cases must run before any exec/F_ADDFILESIGS of the same vnode; lcprobe order guarantees this (fresh cases first, no variant execs).
