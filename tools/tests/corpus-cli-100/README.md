# corpus-cli-100
- 100 unmodified arm64 macOS/Homebrew CLI binaries, one non-trivial case each; same `run.sh` on the macOS host and in the guest.
- `manifest.tsv`: `name<TAB>host path<TAB>bin|abs`. `bin` entries are copied into the corpus bin dir; `abs` entries run from their real install path and their non-system dylib closure is staged at the same absolute paths (`hb-closure.py`).
- `stage.sh <outdir>`: copies binaries (hostlinks for host runs), builds the Homebrew closure mirror, the python stdlib zip (`zip -0`, zipimport needs no zlib) plus `lib-dynload/math*.so`, and empty `python/home/lib/python3.15` dirs for `PYTHONHOME`.
- Host golden: `corpus.host.txt`, pinned by running `run.sh` twice on the host with `CORPUS_BIN=<out>/hostlinks` and identical output.
- Guest: `guest-run.sh` runs the corpus, dumps it base64 between `CORPUS-B64-BEGIN/END`, then compares in-guest against the golden with `compare.py` and prints `SUMMARY pass=100 diff=0 missing=0 total=100`.
- `reqgen.sh`: stages into `$SYSROOT` (default `../build/sysroot-B129`), writes the warm req block to `../fleet/test-requests/B129.md`, under the coord build lock.
- `gate.sh <guest.txt>`: host-side compare; writes `tools/tests/CORPUS-CLI-100-PASS` only on `pass=100 diff=0 missing=0`.
- Workloads: pipes, regex (`rg`, `grep`, `sed`, `awk`), JSON (`jq`, `python3`, `node`), SQLite transactions, subshells and signal traps (`bash`), compression roundtrips, archive roundtrips, git history.
