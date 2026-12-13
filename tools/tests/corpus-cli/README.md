# corpus-cli
- stage.sh: copies the binaries in manifest.tsv (fat, unmodified bytes) into the output bin dir plus a sha256.txt; also makes hostlinks symlinks to the originals. Default output out/corpus-cli.
- Host expected output must run via hostlinks: macOS AMFI SIGKILLs copies of platform binaries outside their system paths (verified 2026-12-12 with /usr/bin/uname copies; symlinks to the originals run). Inside the ravynOS guest cs_process_enforcement is off, so real copies are staged and run.
- run.sh: deterministic cases, same script on host and guest. Env CORPUS_BIN (bin dir), CORPUS_WORK (scratch dir, default /tmp/corpus-work). 100 binaries, 139 cases (2026-12-12, LC_ALL=C).
- Host expected: tools/tests/corpus-cli/corpus.host.txt. Guest: compare case-by-case against it; known-variable fields are excluded by case design.
- xz comes from /opt/homebrew/bin/xz (pure arm64) because macOS 26 ships no /usr/bin/xz.
- compare.py: per-case differential (PASS/DIFF/MISSING + first differing line) for host vs guest corpus output; run: python3 tools/tests/corpus-cli/compare.py corpus.host.txt guest.txt
- compare.py drops kernel-console noise (lines starting [kernel], CODE SIGNING:, Failed to send exception, Segmentation fault, Bus error, Illegal instruction) and normalizes PIDs in shell Killed/Done lines; the CASE-END rc still catches crashes.
- Guest run should write corpus output to a file (e.g. > /tmp/corpus.guest.txt 2>/dev/null) so serial kernel lines are not interleaved in the compared text.
- Known-blocked binaries, kept out of the manifest until their lane lands: plutil and the host /usr/bin/sw_vers copy (Foundation/CoreFoundation current_version 1677 vs 4302 required, missing Swift runtime, private CF SPI _CFCopySupplementalVersionDictionary). zsh needs /usr/lib/libpcre.0.dylib; sqlite3 needs /usr/lib/libedit.3.dylib; ls/zsh/sqlite3 need /usr/lib/libncurses.5.4.dylib; ls needs /usr/lib/libutil.dylib; wc needs /usr/lib/libxo.dylib.
