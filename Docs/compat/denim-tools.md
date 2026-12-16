# Denim tools

- Denim (compiler/stdlib at ~/denim) is the language for EdenOS tools; every EdenOS package lives in this repo, never under ~/denim.
- Current packages: `tools/clt/xcode-select`, `tools/clt/xcrun`, `tools/symaudit` (migrated from protolang 2026-12-16).
- Every package is strict: `[checks] unproved = "error"` in its `package.toml`; no check may run at runtime.
- Every package is formatted: `denim fmt --check <pkg>/src`.
- Build one: `denim build <pkg> -o <bin>` (compiler: `denim` on PATH or ~/.local/bin/denim).
- `symaudit` host probe: `tools/tests/D5-probe.sh` (Denim vs `tools/symaudit.py` on real host Mach-O input, <2s warm).
- `symaudit` parity suite: `tools/tests/test_symaudit_denim.py` (fake otool/nm/dyld_info fixtures, 22 cases).
- `tools/xnu-boot.sh` builds and runs the Denim symaudit with `EDEN_SYMAUDIT=denim`; the default stays `python`.
- `symaudit` does not read `.tbd` stubs: a dependency resolves only to a real Mach-O file in the sysroot.
