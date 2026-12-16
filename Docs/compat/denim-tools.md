# Denim host tools

- tools/image/disk and tools/image/hfs are strict Denim packages (migrated from protolang .pk, D9, 2026-12-16). No shell wrappers: MBR/FAT/HFS parsing and writing live in src/*.den.
- Both package.toml files set `[checks] unproved = "error"`; `denim check` proves every check (disk 522, hfs 674) with 0 left to runtime, and `denim fmt --check` is clean.
- Fast parity probe: tools/tests/D9-probe.sh. It builds both tools, packs a real ESP+HFS MBR disk, and compares denim vs python on verify output (text and json), CLI usage/error text, and byte-identical build images. Its gate is CPU time < 2s (wall time is printed but not gated: the shared host can be loaded). Python's argparse group title `optional arguments:` (before 3.10) is normalized to `options:`.
- Known deliberate divergence: python leaks a traceback for uncaught verifier errors; denim prints the one-line `<tool>: <message>` form with the same rc. The exhaustive harnesses compare the error line.
- Exhaustive CLI/edge parity: tools/tests/test_disk_proto.py and tools/tests/test_hfs_proto.py, run with `PROTO=denim` (they only need `PROTO build <pkg> -o <bin>`). test_disk_proto.py and test_hfs_proto.py both pass on the host python3.15 (disk 10 tests, hfs 16 tests).
- Callers: tools/mkimage.sh builds them with `EDEN_DISK=denim` / `EDEN_HFS=denim` (`proto` is accepted as an alias); defaults stay python/native. A real-format mkimage run with both denim backends writes a disk that `disk verify` reports identically to python (`VERIFY OK: disk(2 partitions, esp=5 files, hfs=6 files)`). package.lock is the Denim-generated lock (`denim update`).

## xcrun / xcode-select (D12, 2026-12-16)

- tools/clt/xcrun and tools/clt/xcode-select are strict Denim packages too: `denim check` proves xcrun 58 checks and xcode_select 31, 0 left to runtime; `denim fmt --check` is clean.
- xcrun resolves an SDK by its SDKSettings `CanonicalName` (exact, e.g. `macosx15.0`), a bare platform name (`macosx`) to the unversioned `MacOSX.sdk` (or the first matching SDK), and the default SDK only from the `MacOSX` platform (a newer iPhoneOS SDK is never picked). `SDKROOT` may be a name or a path; `--sdk` also accepts a path.
- xcrun toolchains resolve by directory name or `CFBundleIdentifier` in `$DEVELOPER_DIR/Toolchains` then `/Library/Developer/Toolchains`. `-f` accepts absolute tool paths, `-v` keys the cache as Apple does (`tool|sdk|toolchain-arg|devdir|`), and executed tools get `SDKROOT` plus `MANPATH` (sdk:dev:toolchain share/man).
- xcode-select installs from `XCODE_SELECT_CLT_URL` (archive or directory), verifies `XCODE_SELECT_CLT_SHA256` when set, stages and renames atomically (no partial installs), is idempotent for an installed version, and reads the version from `SDKSettings.json`, `SDKSettings.plist` or `Info.plist`. `--list` / `--switch-version` manage `CommandLineTools-<version>` installs; `--switch-version latest` picks the highest.
- Fast probe: tools/tests/D12-probe.sh (host/guest modes, 38 checks, identical host runs, golden tools/tests/D12-host.txt); host gate is CPU time < 2s (about 1.0s). Guest mode passed under BULKTEST3 (req r1, 38/38, D12-GATE-OK); the guest perl segfaults, so the probe uses date(1) for wall timing (r2 re-verifies).

