# App Scoreboard

Ten unmodified upstream Mac apps on `arm64`, pinned in `tools/tests/desktop-e2e/apps.json`. **Score: 1 / 10** (an app counts when Launch, Job and Soak all pass on the same `main` commit).

| # | App | Its main job | Load gaps | Launch | Job | Soak |
|---:|---|---|---|---|---|---|
| 1 | `alacritty` 0.17.0 | run a shell command and scroll its output | 0 / 0 | PASS (`P0-LIVE-22`: live `arm64@2x` Light+Dark auto-launch & Dock reopen, `HB-L6-alacritty-gate.sh` PASS, 0 crashes) | PASS (`P0-LIVE-22`: `ls -l /usr/bin` + `Shift+PageUp` scrollback verified live on `arm64@2x` Light+Dark, 0 crashes) | ? |
| 2 | `hex-fiend` 2.18.1 | open a binary file, edit bytes, save, reopen | 0 / 3 | PASS (`47731108e`: window visible & responds to click, 0 crashes) | PASS (`P1-LIVE-54`: initial open & reopen render line numbers, hex bytes, and ASCII immediately in Light/Dark; `deadbeef` + `Cmd+S` + `Cmd+Q` + `xxd` verify PASS; `15/15` host + `arm64` HVF parity) | PASS (`47731108e`: `QA-DESKTOP-41` 196.6s 4-app soak, 0 crashes) |
| 3 | `macvim` 9.2.1252 | open a text file, edit, save, reopen | 0 / 0 | PASS (`APP-MACVIM-4`: GUI window visible & active on `arm64` HVF, menu bar + buffer + status line rendered, 0 exceptions/crashes) | FAIL (`APP-MACVIM-7`: `Foundation` DO `NSMachPort` `CFMachPort` source landed in `APP-MACVIM-6` `11/11` parity PASS & live `MacVim` opens files via `:e`, but dirtying the buffer for `:wq` hits an uncaught `AppKit` `NSException`/`SIGABRT` in `-[NSAppearance performAsCurrentDrawingAppearance:]` <- `-[NSView displayRectIgnoringOpacity:]`) | FAIL (`APP-MACVIM-7`) |
| 4 | `sublime-text` 4215 | open a folder, edit and save a file | 0 / 5 | ? | ? | ? |
| 5 | `transmission` 4.1.5 | add a torrent file and transfer from a local peer | 0 / 15 | ? | ? | ? |
| 6 | `vlc` 3.0.24 | play a local H.264/AAC file with picture and sound | 1 / 27 | ? | ? | ? |
| 7 | `firefox` 162.0.1 | load an HTTPS page, follow a link, type in a form | 0 / 28 | ? | ? | ? |
| 8 | `vscodium` 1.143.17232 | open a folder, edit, save, use the integrated terminal | 4 / 60 | ? | ? | ? |
| 9 | `iterm2` 3.7.10 | run a shell in two tabs and copy/paste between them | 5 / 403 | ? | ? | ? |
| 10 | `coteditor` 7.2.1 | open, highlight, edit and save a source file | 7 / 1506 | ? | ? | ? |

`?` = not measured on current `main`; `FAIL (ticket)`; `PASS (commit)`. Earlier app gates do not count here.

- **Load gaps:** `missing libraries / missing symbols` from the static audit of every binary in the bundle. Zero means it should bind, not that it works; a gap in an optional plug-in may not block launch.
- **Launch:** its own window is visible and responds to a click.
- **Job:** the job above, driven by real input and checked by its result (file contents, page text), not by a log line.
- **Soak:** 10 minutes in use with no crash, hang or runaway memory.

```sh
/usr/bin/python3 tools/tests/desktop-e2e/app_scoreboard.py fetch
/usr/bin/python3 tools/tests/desktop-e2e/app_scoreboard.py audit --app <id>   # details: ../build/app-corpus/audit-arm64/<id>.json
```

Frameworks absent from the `arm64` sysroot (audit of 2026-12-23) that 2+ apps link, for the Foundations lane: **none** (`Accessibility`, `AuthenticationServices`, `Vision`, and `StoreKit` all landed).

Rules: never patch or re-sign an app, never add app-specific workarounds to system code, and check how the same app behaves on macOS before calling a difference a bug. The Director updates a cell only with the evidence `AGENTS.md` requires; a step that regresses goes back to `FAIL`.
