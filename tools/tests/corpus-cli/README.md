# corpus-cli
- stage.sh: copies the 21 binaries in manifest.tsv (fat, unmodified bytes) into the output bin dir plus a sha256.txt; also makes hostlinks symlinks to the originals.
- Host expected output must run via hostlinks: macOS AMFI SIGKILLs copies of platform binaries outside their system paths (verified 2026-12-12 with /usr/bin/uname copies; symlinks to the originals run). Inside the ravynOS guest, cs_process_enforcement is off, so real copies are staged and run.
- run.sh: deterministic cases, same script on host and guest. Env CORPUS_BIN (bin dir), CORPUS_WORK (scratch dir, default /tmp/corpus-work).
- Host expected: tools/tests/corpus-cli/corpus.host.txt. Guest: compare case-by-case against it; known-variable fields are excluded by case design.
- xz comes from /opt/homebrew/bin/xz (pure arm64) because macOS 26 ships no /usr/bin/xz.
- compare.py: per-case differential (PASS/DIFF/MISSING + first differing line) for host vs guest corpus output; run: python3 tools/tests/corpus-cli/compare.py corpus.host.txt guest.txt
- compare.py normalizes PIDs in shell Killed/Done lines (guest crash noise) before per-case diff.
