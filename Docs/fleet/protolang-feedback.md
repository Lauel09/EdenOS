# protolang feedback — kcgen (P1, updated by P2)

## Strict mode: ACHIEVED by P2 (supersedes P1 section below)

- `proto check tools/image/kcgen` with `unproved = "error"`: 1703 checks, 1703 proved, 0 runtime (out/P2/strict-17.log). Package.toml stays `error`.
- u64→int: guard `v <= u64(2147483647)` (or masked len `x & 2147483647`) then `int(v)` proves.
- Address math: `u64(w64(a) - w64(b))` never traps; differences instead of sums for range tests.
- Bounds: accessor asserts `off>=0, off<=b.len, n<=b.len-off`; caller guards in that order.
- Loops: `for cond` unprovable — use bounded `for _ in 0..N` tick + sat counter + explicit break guard, or direct range over a `with`-bound/cloned list in a small function.
- Facts are lost across calls and for nested field places (`a[i].f.len`): re-guard after calls; pass plain slices to helpers (`find_pair(nodes, kids, ...)`); clone/extract scalars before use.
- Large functions lose loop-range facts (prover caps): split into per-level helpers (rewrite_pc_relative → pc_fix_seg/pc_fix_sec) — then direct ranges prove.
- int→u64 of len: `u64(len & 2147483647)` proves (mask is the upper-bound fact). `u32(len)` does not.
- sat_add/sat_mul/sat_sub prove where plain +/- overflow; identical on valid input.

Historical (P1): strict was 496 errors; no per-function exemption exists; u64→int narrowing, w64 address math, dynamic bounds and loop measures were the blockers. All discharged by the patterns above.

## Other gaps (already ported around)

- `CONST_ARRAY[i].clone()` misparsed as type arguments; local binding hits move-out-of-temporary, so constants indexed per use.
- `pub fn` returning owned strings from a view param reported as borrowing the parameter; storing bytes in the parser struct avoids it.
- `std.fs` has no mkdir/tempdir, so ported tests stay a host Python harness.
- `()` is not a value, so `Result[Option[void], E]` cannot mean "skipped".
- No string `+` and no local `const`; porting cost only.
- `proto build -o <elsewhere>` still writes `<pkg>/out/`; mkimage deletes it.

## P3 (bootstub) additions

- Slice bounds from a helper's return (e.g. `eq_index`) are lost at the call site: extract via a small `substr_from(s, lo, hi)` that guards `lo>=0, hi>=lo, hi<=len` internally and returns `""` otherwise; slice then proves inside.
- `i + 2 < b.len` is unproved (overflow): use subtraction form `2 < b.len - i` after the entry guard `i < b.len`.
- Patch arithmetic: range-guard int params (e.g. `0..1000000`) before `pos + 1` / subtraction; convert negative deltas by sign branch (`u32(delta + 256)`, `u32(delta + 65536)`) — `u32(delta)` on a negative is unproved.
- UTF-8 decode shifts prove in `u32`, not in `int` (`int` shifts flagged overflow even from `u8` sources).
- Structs are borrowed by default: `mut out := a` fails ("cannot move out of borrowed parameter"); `a.clone()` works and is cheap enough.
- Plain `return x` / `return` instead of `return Ok(x)` / `return Ok()` (hints only, but noise-free).
- BLOCKER for stamp.py: `std.fs` exposes only read/write/list/open/create/dir; `DirEntry` is `{name, is_dir}` — no lstat (size/mtime_ns/mode), no readlink, and no sha256 module. stamp.py parity needs std metadata + hash (or M9 C interop calling stat/open/sha). Until then it stays Python. (tools/image/stamp.py:65-95)
- Python codec-error escapes: codepoint `<256` prints as `\xXX`, not `\u00XX` (matched in bootstub port).

## P4 (elf) additions

- Variable-step decode loops (UTF-8 walk): `for i < b.len` with `i += d.nb` is unproved (helper return range lost; overflow). Use tick loop `for _ in 0..b.len` + entry guard `i < 0 || i >= b.len { break }` + clamp step to 1..4 + `i = i.sat_add(step)`. Proved clean.
- `[..]u8.raw_str()` on a local borrows and cannot return; build digits via `strings.Builder.buf.push(...)` then `finish()`.
- Format specs: no `#` prefix, no `>` alignment (both errors). Write manual `hex_digits`/`hexalt` (0x + digits) and space-padding helpers. Shift-built digit reversal proves with direct index `buf[buf.len-1-ri]`; slice form `buf[.. ..]` does not.
- `switch fs.read(p)` matches fine: `case Err(fs.Error.NotFound(_))` / `PermissionDenied(_)` / `Io(_)`; `case Ok(v)` binds. For `Result[void, E]` write `case Ok()` (not `Ok(_)`).
- Parallel-array insertion sort loses the equal-length fact (`i < vas.len` unproved from `i < idx.len`). Sort indices only; re-extract the compared scalar from the source array each step with range guards.
- Short-option bundles: track `last_kind` of the previous char to detect `=` (a `j+1`/`j+2` form was unproved); compute the `=value` slice once via `eq_index` + the `eq < 2147483647` guard.
- Misc: `Some(x)` wrappers and plain returns are hints only; nested `case Some(Bound.Pos(m))` pattern matching works.
- Gaps hit by elf (worked around, divergences noted): `fs.Error` carries no errno — synthesize Python `[Errno N]` text from the variant (+ `fs.list` probe for EISDIR, path-length/component check for ENAMETOOLONG, EIO fallback); unwritable `--json` prints a one-line error instead of a Python traceback (rc 1 kept). Python `int(s, 0)` unicode whitespace/digits are not accepted (ASCII only); bound magnitudes saturate at u64 (Python ints are unbounded). Argparse help/error wrapping is fixed at 80 columns (COLUMNS-sensitive upstream).

## P5 (pe) additions

- Darwin ENAMETOOLONG is 63, not 36 (Linux): host probe `errno.ENAMETOOLONG` = 63 on macOS (also Darwin value). P4 elf port emits 36 (frozen; host-only divergence on overlong names there). pe port uses 63.
- Python `_unpack` bounds messages matter on truncated inputs: only the COFF-header unpack can actually run past EOF (later reads are pre-bounded by opt_size/len checks); fuzz caught this. Add the explicit `coff+20 > len` error with Python's exact wording.
- Everything else reused P4 patterns (tick loops, Builder.buf.push, manual hex, sat math, Bound for argparse int); strict proved 251/251 with no relaxations.
- Divergences (documented): --require-subsystem magnitudes saturate at u64 (Python ints unbounded, only affects absurd values in error text); argparse help wrapping fixed at 80 cols; Python int() unicode whitespace/digits rejected (ASCII only); exotic read/write errno falls back to EIO text.
