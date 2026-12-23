# App Scoreboard

Ten unmodified upstream Mac apps on `arm64`, pinned in `tools/tests/desktop-e2e/apps.json`. **Score: 1 / 10** (an app counts when Launch, Job, Soak and Render all pass on the same `main` commit).

| # | App | Its main job | Load gaps | Launch | Job | Soak | Render |
|---:|---|---|---|---|---|---|---|
| 1 | `alacritty` 0.17.0 | run a shell command and scroll its output | 0 / 0 | PASS (`P0-LIVE-22`: live `arm64@2x` Light+Dark auto-launch & Dock reopen, `HB-L6-alacritty-gate.sh` PASS, 0 crashes) | PASS (`P0-LIVE-22`: `ls -l /usr/bin` + `Shift+PageUp` scrollback verified live on `arm64@2x` Light+Dark, 0 crashes) | PASS (`QA-DESKTOP-43`: 14m40s + 2m40s 4-app soak, 0 crashes) | PASS (`SCORE alacritty gaps=0/0 launch=PASS job=PASS soak=PASS render=PASS ips=none`, 600 s soak, 4 screenshots; `../build/evidence/app-score-alacritty/`) |
| 2 | `hex-fiend` 2.18.1 | open a binary file, edit bytes, save, reopen | 0 / 0 | PASS (`APP-HEXFIEND-SOAK`: `SCORE hex-fiend gaps=0/0 launch=PASS job=PASS soak=PASS ips=none`; `pid=51`, `diff=0.1646`, `click_alive=True`, `crashes=0`; evidence `../build/evidence/app-score-hex-fiend/{score.log,result.json,01-desktop.png,02-launch.png}`) | PASS (`APP-HEXFIEND-SOAK`: bytes modified `16B -> 18B` + reopened, `0` crashes/ips; evidence `../build/evidence/app-score-hex-fiend/{score.log,04-job-reopen.png}`) | PASS (`APP-HEXFIEND-SOAK`: 600s clean soak on `main`, flat RSS `77344 -> 77408 KB`, `0` crashes/panics/ips; evidence `../build/evidence/app-score-hex-fiend/{score.log,result.json,05-soak-end.png}`) | FAIL (`P2-LIVE-65`: title over the zoom button, blank pop-up; `../build/evidence/app-score-hex-fiend-render-1223/`) |
| 3 | `macvim` 9.2.1252 | open a text file, edit, save, reopen | 0 / 0 | FAIL (`P1-LIVE-64`, `P1-LIVE-65`: window opens and takes a click, but text is drawn in the wrong font with broken spacing and the status line is cut off; evidence `../build/evidence/user-report-1223-macvim/{user-macvim.png,score-02-launch.png}`) | FAIL (`P1-LIVE-64`, `P1-LIVE-65`: edit, `:wq` and reopen work and the file is correct, but the reopened text is drawn wrongly; evidence `../build/evidence/user-report-1223-macvim/score-04-job-reopen.png`) | PASS (`APP-MACVIM-SOAK`: 600s clean soak on `main` `df970c638`, `pid=80`, bounded RSS `52304 -> 67216 KB` (+14.6 MiB), `0` panics/crashes/ips; evidence `../build/evidence/app-score-macvim/{score.log,result.json,05-soak-end.png}`) | FAIL (`P1-LIVE-64`, `P1-LIVE-65`: wrong font, last line cut off; `../build/evidence/user-report-1223-macvim/`) |
| 4 | `sublime-text` 4215 | open a folder, edit and save a file | 0 / 0 | FAIL (`APP-SUBLIME-TEXT-9`: `APP-SUBLIME-TEXT-8` landed in `4de0ee1bd` (`30/30` host+`arm64` parity PASS, `0` `O2Image colorSpace=(null)` errors, `--soak-s 0` `LAUNCH=PASS` `pid=47 diff=0.4960 click_alive=True crashes=0`, `../build/evidence/app-sublime-text-8-live-arm64.log`); awaiting 600s soak + `JOB` fix) | FAIL (`APP-SUBLIME-TEXT-9`: `Sublime Text window not visible` — uncaught `NSException` / `SIGABRT(6)` in `Foundation+0x15f538 -> 0x3769c -> 0x3770c -> 0x37a00` after `W10PANEL` alert) | ? | ? |
| 5 | `transmission` 4.1.5 | add a torrent file and transfer from a local peer | 0 / 0 | FAIL (`APP-TRANSMISSION-4`: `APP-TRANSMISSION-3` fixed `launch_activate_socket()` + `mDNSResponder` socket adoption + `NSDictionary` NULL-buffer guard; `tr_sessionInit` now completes, `/var/run/mDNSResponder` inode preserved, `Security` init passes, main `wid=265` created; then hits `NSInvalidArgumentException: -establishConnection only defined for abstract class` from empty `NSNibAXRelationshipConnector` inheriting `Frameworks/AppKit/nib.subproj/NSNibConnector.m:78` -> `SIGABRT` during `loadNibNamed:`) | ? | ? | ? |
| 6 | `vlc` 3.0.24 | play a local H.264/AAC file with picture and sound | 1 / 13 (0 system; Breakpad Inspector only) | FAIL (`APP-VLC-2` WIP in `Frameworks/AppKit/` passed `17/17` host+`arm64` parity + `--build-only` GUI-interact, awaiting commit; `APP-VLC-5` landed `AudioToolbox` (`15/15` parity PASS); `APP-VLC-6` landed `OpenGL` Legacy CGL + `VideoToolbox` pixfmt (`14/14` parity PASS); `APP-VLC-7` verified live `auhal` audio (`65190` non-zero frames, `0` crashes); `APP-VLC-8` landed `OpenGL/gl_dispatch.c` Legacy GL 2.1 trampolines + verified live unmodified `VLC 3.0.24` moving H.264/AAC playback (`10/10` parity + 7 non-blank advancing PNG frames `diff_ratio=0.245182`, `VLC_RC=0`, `0` crashes, `../build/evidence/app-vlc-8-video-frames-arm64.log`); GUI still hits `APP-VLC-3`: `macosx interface error: Loading the macosx interface failed` + `-[NSMutableArray_concrete defaultType]` in `NSApplication -finishLaunching`) | ? | ? | ? |
| 7 | `firefox` 162.0.1 | load an HTTPS page, follow a link, type in a form | 0 / 28 | ? | ? | ? | ? |
| 8 | `vscodium` 1.143.17232 | open a folder, edit, save, use the integrated terminal | 0 / 57 | ? | ? | ? | ? |
| 9 | `iterm2` 3.7.10 | run a shell in two tabs and copy/paste between them | 0 / 36 | ? | ? | ? | ? |
| 10 | `coteditor` 7.2.1 | open, highlight, edit and save a source file | 0 / 264 | ? | ? | ? | ? |

`?` = not measured on current `main`; `FAIL (ticket)`; `PASS (commit)`. Earlier app gates do not count here.

- **Load gaps:** `missing libraries / missing symbols` from the static audit of every binary in the bundle. Zero means it should bind, not that it works; a gap in an optional plug-in may not block launch.
- **Launch:** its own window is visible and responds to a click.
- **Job:** the job above, driven by real input and checked by its result (file contents, page text), not by a log line.
- **Soak:** 10 minutes in use with no crash, hang or runaway memory.
- **Render:** every screenshot of that run is drawn correctly, judged by a separate reviewer that sees only the picture (`render_review.py`). `ERROR` and `?` are not a pass.

```sh
/usr/bin/python3 tools/tests/desktop-e2e/app_scoreboard.py fetch
/usr/bin/python3 tools/tests/desktop-e2e/app_scoreboard.py audit --app <id>   # details: ../build/app-corpus/audit-arm64/<id>.json
```

Frameworks absent from the `arm64` sysroot (audit of 2026-12-23) that 2+ apps link, for the Foundations lane: **none** (`Accessibility`, `AuthenticationServices`, `Vision`, and `StoreKit` all landed).

Rules: never patch or re-sign an app, never add app-specific workarounds to system code, and check how the same app behaves on macOS before calling a difference a bug. The Director updates a cell only with the evidence `AGENTS.md` requires; a step that regresses goes back to `FAIL`.
