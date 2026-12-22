# App Scoreboard

Ten unmodified upstream Mac apps on `arm64`, pinned in `tools/tests/desktop-e2e/apps.json`. **Score: 0 / 10** (an app counts when Launch, Job and Soak all pass on the same `main` commit).

| # | App | Its main job | Load gaps | Launch | Job | Soak |
|---:|---|---|---|---|---|---|
| 1 | `alacritty` 0.17.0 | run a shell command and scroll its output | 0 / 0 | PASS (`289c2737d`) | FAIL (`APP-ALACRITTY-1`: Shift+PageUp scroll diff=0) | PASS (`289c2737d`) |
| 2 | `hex-fiend` 2.18.1 | open a binary file, edit bytes, save, reopen | 0 / 12 | PASS (`289c2737d`) | FAIL (`APP-HEXFIEND-1`: bytes unchanged after edit+Cmd+S) | PASS (`289c2737d`) |
| 3 | `macvim` 9.2.1252 | open a text file, edit, save, reopen | 1 / 10 | PASS (`289c2737d`) | FAIL (`APP-MACVIM-1`: edit+:wq did not write token) | PASS (`289c2737d`) |
| 4 | `sublime-text` 4215 | open a folder, edit and save a file | 1 / 17 | ? | ? | ? |
| 5 | `transmission` 4.1.5 | add a torrent file and transfer from a local peer | 3 / 33 | ? | ? | ? |
| 6 | `vlc` 3.0.24 | play a local H.264/AAC file with picture and sound | 5 / 111 | ? | ? | ? |
| 7 | `firefox` 162.0.1 | load an HTTPS page, follow a link, type in a form | 11 / 263 | ? | ? | ? |
| 8 | `vscodium` 1.143.17232 | open a folder, edit, save, use the integrated terminal | 28 / 587 | ? | ? | ? |
| 9 | `iterm2` 3.7.10 | run a shell in two tabs and copy/paste between them | 18 / 1123 | ? | ? | ? |
| 10 | `coteditor` 7.2.1 | open, highlight, edit and save a source file | 14 / 2622 | ? | ? | ? |

`?` = not measured on current `main`; `FAIL (ticket)`; `PASS (commit)`. Earlier app gates do not count here.

- **Load gaps:** `missing libraries / missing symbols` from the static audit of every binary in the bundle. Zero means it should bind, not that it works; a gap in an optional plug-in may not block launch.
- **Launch:** its own window is visible and responds to a click.
- **Job:** the job above, driven by real input and checked by its result (file contents, page text), not by a log line.
- **Soak:** 10 minutes in use with no crash, hang or runaway memory.

```sh
/usr/bin/python3 tools/tests/desktop-e2e/app_scoreboard.py fetch
/usr/bin/python3 tools/tests/desktop-e2e/app_scoreboard.py audit --app <id>   # details: ../build/app-corpus/audit-arm64/<id>.json
```

Frameworks absent from the `arm64` sysroot (audit of 2026-12-22) that 3+ apps link, for the Foundations lane: `QuickLookUI` (coteditor, iterm2, transmission, vscodium); `Accessibility` (coteditor, firefox, vscodium); `AudioUnit` (firefox, vlc, vscodium); `CoreImage` (iterm2, vlc, vscodium); `CoreLocation` (firefox, iterm2, vscodium); `LocalAuthentication` (firefox, iterm2, vscodium); `OpenDirectory` (iterm2, sublime-text, vscodium); `Quartz` (iterm2, transmission, vscodium).

Rules: never patch or re-sign an app, never add app-specific workarounds to system code, and check how the same app behaves on macOS before calling a difference a bug. The Director updates a cell only with the evidence `AGENTS.md` requires; a step that regresses goes back to `FAIL`.
