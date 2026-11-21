# Z9 / M5 scoreboard, sprint 5 (merged fork/darwin-dev tree, 3642157d9e)

Every binary is compiled on the macOS **host** with Apple clang 17 and
`/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk`, `-arch x86_64
-mmacos-version-min=10.15`, and copied into the guest **unchanged**. Host output
is captured by `Y9-build.sh` / `Z9-build-tools.sh` and diffed byte-for-byte by
the gates. Regenerate this table with `sh tools/tests/Z9-scoreboard.sh`.

| Test | Result | Evidence (out dir, private tree) | Change since sprint 4 |
|------|--------|----------------------------------|------------------------|
| M5-1 plain C CLI | PASS | `out/Y9-m5-cli-5` | unchanged (PASS) |
| M5-2 CF/Foundation (runtime class lookup) | PASS | `out/Y9-m5-cli-5` | unchanged (PASS) |
| M5-3 unmodified host-built Cocoa `.app` | BLOCKED | `out/Y9-m5-app-4` | unchanged (BLOCKED) |
| M5-4 third-party lua 5.4.6 | PASS | `out/Y9-m5-cli-5` | unchanged (PASS) |
| M5-6 sqlite3 shell 3.46.0 (new) | PASS | `out/Z9-tools-4` | new in sprint 5 |
| M5-7 jq 1.7.1 (new) | PASS | `out/Z9-tools-4` | new in sprint 5 |
| M5-8 GNU bc 1.07.1 (new) | PASS | `out/Z9-tools-4` | new in sprint 5 |

Sprint-4 baseline: `tools/tests/Y9-s4-baseline.txt` (Y9 handoff 3a550d71aa).

## Notes on this run
- First scoreboard attempt (`out/Z9-m5-run1.log`) mis-scored all CLI items FAIL
  because `Y9-build.sh` guarded lua on a stale `Y9-lua-src/Makefile`, so lua
  was never built/staged, and `Y9-m5.sh` derived every item result from one
  aggregate return code. Both are Z9-owned tooling bugs and were fixed; gates
  now record per-item results (`.y9-cli-status`, `.y9-app-status`).
- One CLI boot (`out/Y9-m5-cli-2`) was a QEMU firmware flake: `serial.log`
  empty, "BOOT FAILED: stalled after nothing", no shell prompt in 600 s.
  `Y9-m5.sh` now retries such flakes once; the retry passed.
- Sprint-5 item 4 PASS: three real open-source CLI tools (sqlite3 shell, jq,
  GNU bc) built from official, SHA-256-pinned unmodified sources on the host
  for x86_64 and staged unchanged. One boot (`out/Z9-tools-4`) produced output
  byte-identical to the host for all three (`Z9-tools-gate.sh`: M5-6/7/8 PASS).
  The sqlite3 CLI and bc take their first filename as a database/program
  argument, so their fixed scripts are fed on stdin on both host and guest.
- Sprint-5 item 2/3: the diagnostic `Z9-probe.m` boot (`out/Z9-probe-1`) found
  both `NSDraggingManager` and `NSDisplay` classes present in the guest with
  Apple-faithful method type encodings; only their method bodies are
  unimplemented (`NSDisplay.m:110`, `NSDraggingManager.m:19`). Precise request
  is in `coord/logs/Z9-CROSSLANE.txt`. The unmodified app itself remains
  BLOCKED at the same SIGSEGV.
- M5-3's first failure is unchanged: `*** Unknown color catalog System`
  (intermittent), then `-[ draggingManager] unimplemented in
  Frameworks/AppKit/NSDisplay.m at 110` (from `NSWindow.m:332`), then SIGSEGV
  with CR2=RDI=0x500.
