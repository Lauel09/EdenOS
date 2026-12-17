# Userland CLI compatibility notes (macOS)

- Probe: tools/tests/B126-probe.sh <group> [gen|check], groups pboard, defaults,
  archive, file, vmstat; host golden tools/tests/B126-<group>-golden.txt.
- pbcopy/pbpaste: speak /usr/libexec/pboard (com.apple.pasteboard.1); -pboard
  accepts arbitrary pasteboard names; unknown options are ignored like Apple's.
- defaults: CFPreferences-backed; host help text, rc 255 for no/unknown command,
  rc 0 for help; "Domain X does not exist" when a domain has no keys.
- Diagnostics normalization: Apple prefixes messages with a timestamp and
  defaults[pid:tid]; the probe drops that line, so only the message is pinned.
- vm_stat: line layout is label + right-aligned value to column 48 (probed as
  %-30s%17llu.); page size comes from host_page_size.
- ditto: -c packs the source's contents (zip with -k, pax otherwise); -x
  extracts with libarchive; plain copy merges a directory into an existing
  destination directory like Apple ditto.
- Known gaps: defaults read with no domain (Apple dumps every domain) is not
  implemented; ditto -c without -k writes zip, Apple writes cpio.

## B129 - CORPUS-CLI-100

- Harness `tools/tests/corpus-cli-100/`: 100 unmodified arm64 CLIs, one non-trivial case each: 91 host-copied (`/bin`, `/usr/bin`, `/sbin/md5`, Homebrew `xz lzma unxz`) and 9 run from their Homebrew Cellar paths (`rg git python3 node zstd fd bat openssl sqlite3`).
- Host golden `corpus.host.txt` pinned by two identical host runs; the guest compares in-guest with `compare.py` and the gate writes `tools/tests/CORPUS-CLI-100-PASS` only on `pass=100 diff=0 missing=0`.
- Homebrew binaries run from their real Cellar paths; `hb-closure.py` stages the non-system dylib closure at literal install-name paths.
- `python3` runs from a stored (`zip -0`) stdlib zip on `PYTHONPATH` plus `PYTHONHOME`; only `lib-dynload` extensions are staged as files.
- Workloads: pipes, regex, JSON, SQLite transactions, subshells, signal trap, compression/archive roundtrips, git history.
