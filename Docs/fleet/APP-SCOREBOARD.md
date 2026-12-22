# App Scoreboard

Ten unmodified upstream Mac apps on `arm64`, pinned in `tools/tests/desktop-e2e/apps.json`. **Score: 0 / 10** (an app counts when Launch, Job and Soak all pass on the same `main` commit).

| # | App | Its main job | Load gaps | Launch | Job | Soak |
|---:|---|---|---|---|---|---|
| 1 | `alacritty` 0.17.0 | run a shell command and scroll its output | ? | ? | ? | ? |
| 2 | `hex-fiend` 2.18.1 | open a binary file, edit bytes, save, reopen | ? | ? | ? | ? |
| 3 | `macvim` 9.2.1252 | open a text file, edit, save, reopen | ? | ? | ? | ? |
| 4 | `coteditor` 7.2.1 | open, highlight, edit and save a source file | ? | ? | ? | ? |
| 5 | `iterm2` 3.7.10 | run a shell in two tabs and copy/paste between them | ? | ? | ? | ? |
| 6 | `sublime-text` 4215 | open a folder, edit and save a file | ? | ? | ? | ? |
| 7 | `vlc` 3.0.24 | play a local H.264/AAC file with picture and sound | ? | ? | ? | ? |
| 8 | `transmission` 4.1.5 | add a torrent file and transfer from a local peer | ? | ? | ? | ? |
| 9 | `vscodium` 1.143.17232 | open a folder, edit, save, use the integrated terminal | ? | ? | ? | ? |
| 10 | `firefox` 162.0.1 | load an HTTPS page, follow a link, type in a form | ? | ? | ? | ? |

`?` = not measured on current `main`; `FAIL (ticket)`; `PASS (commit)`. Earlier app gates do not count here.

- **Load gaps:** `missing libraries / missing symbols` from the static audit of every binary in the bundle. Zero means it should bind, not that it works; a gap in an optional plug-in may not block launch.
- **Launch:** its own window is visible and responds to a click.
- **Job:** the job above, driven by real input and checked by its result (file contents, page text), not by a log line.
- **Soak:** 10 minutes in use with no crash, hang or runaway memory.

```sh
/usr/bin/python3 tools/tests/desktop-e2e/app_scoreboard.py fetch
/usr/bin/python3 tools/tests/desktop-e2e/app_scoreboard.py audit --app <id>   # details: ../build/app-corpus/audit-arm64/<id>.json
```

Rules: never patch or re-sign an app, never add app-specific workarounds to system code, and check how the same app behaves on macOS before calling a difference a bug. The Director updates a cell only with the evidence `AGENTS.md` requires; a step that regresses goes back to `FAIL`.
