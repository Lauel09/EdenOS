#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""
gen_lapack_aliases.py -- Generate Apple vecLib $NEWLAPACK / $NEWLAPACK$ILP64
Mach-O assembly alias tables and export lists for libBLAS.dylib & libLAPACK.dylib
from dual-pass OpenBLAS (LP64 + ILP64 with 64_ suffix).
"""

import argparse
import re
import subprocess
import sys

# Complex dot routines that use f2c hidden-pointer return ABI in Apple's
# $NEWLAPACK / $NEWLAPACK$ILP64 (blas_new.h). NEVER raw-alias these!
FORBIDDEN_RAW_ALIAS = {
    "cdotc",
    "zdotc",
    "cdotu",
    "zdotu",
}

# Standard Fortran BLAS Level 1/2/3 routines (base names without trailing '_').
# Everything else matching standard Fortran LAPACK naming goes into libLAPACK.
BLAS_FORTRAN_BASES = {
    # Level 1 real/double/complex/double-complex
    "sasum", "dasum", "scasum", "dzasum",
    "saxpy", "daxpy", "caxpy", "zaxpy",
    "scopy", "dcopy", "ccopy", "zcopy",
    "sdot", "ddot", "dsdot", "sdsdot",
    "snrm2", "dnrm2", "scnrm2", "dznrm2",
    "srot", "drot", "csrot", "zdrot",
    "srotg", "drotg", "crotg", "zrotg",
    "srotm", "drotm", "srotmg", "drotmg",
    "sscal", "dscal", "cscal", "zscal", "csscal", "zdscal",
    "sswap", "dswap", "cswap", "zswap",
    "isamax", "idamax", "icamax", "izamax",
    "isamin", "idamin", "icamin", "izamin",
    "ismax", "idmax", "ismin", "idmin",
    "saxpby", "daxpby", "caxpby", "zaxpby",
    "scabs1", "dcabs1",
    # Level 2
    "sgemv", "dgemv", "cgemv", "zgemv",
    "sgbmv", "dgbmv", "cgbmv", "zgbmv",
    "ssymv", "dsymv", "chemv", "zhemv",
    "ssbmv", "dsbmv", "chbmv", "zhbmv",
    "sspmv", "dspmv", "chpmv", "zhpmv",
    "strmv", "dtrmv", "ctrmv", "ztrmv",
    "stbmv", "dtbmv", "ctbmv", "ztbmv",
    "stpmv", "dtpmv", "ctpmv", "ztpmv",
    "strsv", "dtrsv", "ctrsv", "ztrsv",
    "stbsv", "dtbsv", "ctbsv", "ztbsv",
    "stpsv", "dtpsv", "ctpsv", "ztpsv",
    "sger", "dger", "cgeru", "zgeru", "cgerc", "zgerc",
    "ssyr", "dsyr", "cher", "zher",
    "sspr", "dspr", "chpr", "zhpr",
    "ssyr2", "dsyr2", "cher2", "zher2",
    "sspr2", "dspr2", "chpr2", "zhpr2",
    # Level 3
    "sgemm", "dgemm", "cgemm", "zgemm",
    "sgemmt", "dgemmt", "cgemmt", "zgemmt",
    "ssymm", "dsymm", "csymm", "zsymm",
    "chemm", "zhemm",
    "ssyrk", "dsyrk", "csyrk", "zsyrk",
    "cherk", "zherk",
    "ssyr2k", "dsyr2k", "csyr2k", "zsyr2k",
    "cher2k", "zher2k",
    "strmm", "dtrmm", "ctrmm", "ztrmm",
    "strsm", "dtrsm", "ctrsm", "ztrsm",
    "somatcopy", "domatcopy", "comatcopy", "zomatcopy",
    "simatcopy", "dimatcopy", "cimatcopy", "zimatcopy",
    "sgeadd", "dgeadd", "cgeadd", "zgeadd",
    # BLAS helpers
    "lsame", "xerbla",
}

# Explicit extra symbols implemented in apple_blas_shims.c (exported by libBLAS)
APPLE_BLAS_SHIM_EXPORTS = [
    # Safe f2c hidden-pointer complex dot shims
    "_cdotc$NEWLAPACK", "_cdotc_$NEWLAPACK",
    "_cdotc$NEWLAPACK$ILP64", "_cdotc_$NEWLAPACK$ILP64",
    "_zdotc$NEWLAPACK", "_zdotc_$NEWLAPACK",
    "_zdotc$NEWLAPACK$ILP64", "_zdotc_$NEWLAPACK$ILP64",
    "_cdotu$NEWLAPACK", "_cdotu_$NEWLAPACK",
    "_cdotu$NEWLAPACK$ILP64", "_cdotu_$NEWLAPACK$ILP64",
    "_zdotu$NEWLAPACK", "_zdotu_$NEWLAPACK",
    "_zdotu$NEWLAPACK$ILP64", "_zdotu_$NEWLAPACK$ILP64",
    "_cdotc_", "_cdotc", "_zdotc_", "_zdotc",
    "_cdotu_", "_cdotu", "_zdotu_", "_zdotu",
    # Apple BLAS extensions
    "_appleblas_sgeadd", "_appleblas_sgeadd$NEWLAPACK", "_appleblas_sgeadd$NEWLAPACK$ILP64",
    "_appleblas_dgeadd", "_appleblas_dgeadd$NEWLAPACK", "_appleblas_dgeadd$NEWLAPACK$ILP64",
    "_catlas_saxpby", "_catlas_saxpby$NEWLAPACK", "_catlas_saxpby$NEWLAPACK$ILP64",
    "_catlas_daxpby", "_catlas_daxpby$NEWLAPACK", "_catlas_daxpby$NEWLAPACK$ILP64",
    "_catlas_caxpby", "_catlas_caxpby$NEWLAPACK", "_catlas_caxpby$NEWLAPACK$ILP64",
    "_catlas_zaxpby", "_catlas_zaxpby$NEWLAPACK", "_catlas_zaxpby$NEWLAPACK$ILP64",
    "_catlas_sset", "_catlas_sset$NEWLAPACK", "_catlas_sset$NEWLAPACK$ILP64",
    "_catlas_dset", "_catlas_dset$NEWLAPACK", "_catlas_dset$NEWLAPACK$ILP64",
    "_catlas_cset", "_catlas_cset$NEWLAPACK", "_catlas_cset$NEWLAPACK$ILP64",
    "_catlas_zset", "_catlas_zset$NEWLAPACK", "_catlas_zset$NEWLAPACK$ILP64",
    "_BLASSetThreading", "_BLASGetThreading",
]

# Regex for standard Fortran LAPACK routine names (lowercase alnum ending in '_')
FORTRAN_LAPACK_RE = re.compile(r"^_([a-z][a-z0-9]{2,15})_$")

# Prefixes that belong to OpenBLAS internals, not public LAPACK API
INTERNAL_PREFIXES = (
    "blas_", "openblas_", "gotoblas", "cblas_", "lapacke_", "f2c_",
    "s_cmp", "s_copy", "s_cat", "r_cnjg", "d_cnjg", "r_imag", "d_imag",
    "r_sign", "d_sign", "i_dnnt", "i_nint", "pow_", "c_abs", "z_abs",
    "c_div", "z_div", "c_exp", "z_exp", "c_sqrt", "z_sqrt", "e_wsfe",
    "s_wsfe", "do_fio", "s_stop", "exit_",
)


def extract_defined_text_symbols(archive_path: str) -> set[str]:
    out = subprocess.check_output(
        ["nm", "-gU", archive_path], text=True, stderr=subprocess.DEVNULL
    )
    syms = set()
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3 and parts[1] == "T":
            syms.add(parts[2])
    return syms


def emit_thunk(lines: list[str], alias_sym: str, target_sym: str, jmp_op: str) -> None:
    lines.append(f'.globl "{alias_sym}"')
    lines.append(".p2align 2")
    lines.append(f'"{alias_sym}":')
    lines.append(f"    {jmp_op} {target_sym}")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--lp64", required=True, help="Path to libopenblas_lp64.a")
    ap.add_argument("--ilp64", required=True, help="Path to libopenblas_ilp64.a")
    ap.add_argument("--arch", required=True, choices=["arm64", "x86_64"])
    ap.add_argument("--mode", required=True, choices=["blas", "lapack"])
    ap.add_argument("--out-asm", required=True)
    ap.add_argument("--out-exports", required=True)
    args = ap.parse_args()

    lp64_syms = extract_defined_text_symbols(args.lp64)
    ilp64_syms = extract_defined_text_symbols(args.ilp64)
    jmp_op = "b" if args.arch == "arm64" else "jmp"

    asm_lines = [
        "/* Auto-generated by gen_lapack_aliases.py -- DO NOT EDIT */",
        ".text",
        "",
    ]
    exports: set[str] = set()
    emitted_aliases: set[str] = set()

    def add_alias(alias_sym: str, target_sym: str) -> None:
        if alias_sym in emitted_aliases:
            return
        emitted_aliases.add(alias_sym)
        emit_thunk(asm_lines, alias_sym, target_sym, jmp_op)
        exports.add(alias_sym)

    if args.mode == "blas":
        # 1. All CBLAS symbols (_cblas_*)
        cblas_lp64 = sorted(s for s in lp64_syms if s.startswith("_cblas_"))
        for sym in cblas_lp64:
            # Skip any internal openblas cblas helpers that aren't standard
            exports.add(sym)
            add_alias(f"{sym}$NEWLAPACK", sym)
            ilp_sym = f"{sym}64_"
            if ilp_sym in ilp64_syms:
                add_alias(f"{sym}$NEWLAPACK$ILP64", ilp_sym)

        # 2. All Fortran BLAS symbols (excluding complex dot routines!)
        for base in sorted(BLAS_FORTRAN_BASES):
            if base in FORBIDDEN_RAW_ALIAS:
                continue
            lp_sym = f"_{base}_"
            if lp_sym not in lp64_syms:
                continue
            exports.add(lp_sym)
            if f"_{base}" not in lp64_syms:
                add_alias(f"_{base}", lp_sym)
            add_alias(f"_{base}$NEWLAPACK", lp_sym)
            add_alias(f"_{base}_$NEWLAPACK", lp_sym)

            ilp_sym = f"_{base}_64_"
            if ilp_sym in ilp64_syms:
                add_alias(f"_{base}$NEWLAPACK$ILP64", ilp_sym)
                add_alias(f"_{base}_$NEWLAPACK$ILP64", ilp_sym)

        # 3. Apple BLAS shims & safe complex-dot wrappers (defined in apple_blas_shims.c)
        for sym in APPLE_BLAS_SHIM_EXPORTS:
            exports.add(sym)

    else:  # mode == "lapack"
        for sym in sorted(lp64_syms):
            m = FORTRAN_LAPACK_RE.match(sym)
            if not m:
                continue
            base = m.group(1)
            if base in BLAS_FORTRAN_BASES or base in FORBIDDEN_RAW_ALIAS:
                continue
            if any(base.startswith(p) for p in INTERNAL_PREFIXES):
                continue
            # Require matching ILP64 symbol (or known LAPACK prefix s/d/c/z/i/l)
            ilp_sym = f"_{base}_64_"
            if ilp_sym not in ilp64_syms:
                continue
            if base[0] not in ("s", "d", "c", "z", "i", "l"):
                continue

            exports.add(sym)
            if f"_{base}" not in lp64_syms:
                add_alias(f"_{base}", sym)
            add_alias(f"_{base}$NEWLAPACK", sym)
            add_alias(f"_{base}_$NEWLAPACK", sym)
            add_alias(f"_{base}$NEWLAPACK$ILP64", ilp_sym)
            add_alias(f"_{base}_$NEWLAPACK$ILP64", ilp_sym)

    with open(args.out_asm, "w") as f:
        f.write("\n".join(asm_lines) + "\n")

    with open(args.out_exports, "w") as f:
        for sym in sorted(exports):
            f.write(sym + "\n")

    print(
        f"[gen_lapack_aliases] mode={args.mode} arch={args.arch}: "
        f"{len(emitted_aliases)} aliases, {len(exports)} total exports"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
