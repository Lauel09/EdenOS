# App Scoreboard

Ten unmodified upstream Mac apps on `arm64`, pinned in `tools/tests/desktop-e2e/apps.json`. **Score: 2 / 10** (an app counts when Launch, Job and Soak all pass on the same `main` commit).

| # | App | Its main job | Load gaps | Launch | Job | Soak |
|---:|---|---|---|---|---|---|
| 1 | `alacritty` 0.17.0 | run a shell command and scroll its output | 0 / 0 | PASS (`P0-LIVE-22`: live `arm64@2x` Light+Dark auto-launch & Dock reopen, `HB-L6-alacritty-gate.sh` PASS, 0 crashes) | PASS (`P0-LIVE-22`: `ls -l /usr/bin` + `Shift+PageUp` scrollback verified live on `arm64@2x` Light+Dark, 0 crashes) | PASS (`QA-DESKTOP-43`: 14m40s + 2m40s 4-app soak, 0 crashes) |
| 2 | `hex-fiend` 2.18.1 | open a binary file, edit bytes, save, reopen | 0 / 0 | PASS (`APP-HEXFIEND-SOAK`: `SCORE hex-fiend gaps=0/0 launch=PASS job=PASS soak=PASS ips=none`; `pid=51`, `diff=0.1646`, `click_alive=True`, `crashes=0`; evidence `../build/evidence/app-score-hex-fiend/{score.log,result.json,01-desktop.png,02-launch.png}`) | PASS (`APP-HEXFIEND-SOAK`: bytes modified `16B -> 18B` + reopened, `0` crashes/ips; evidence `../build/evidence/app-score-hex-fiend/{score.log,04-job-reopen.png}`) | PASS (`APP-HEXFIEND-SOAK`: 600s clean soak on `main`, flat RSS `77344 -> 77408 KB`, `0` crashes/panics/ips; evidence `../build/evidence/app-score-hex-fiend/{score.log,result.json,05-soak-end.png}`) |
| 3 | `macvim` 9.2.1252 | open a text file, edit, save, reopen | 0 / 0 | PASS (`APP-MACVIM-4`: GUI window visible & active on `arm64` HVF, menu bar + buffer + status line rendered, 0 exceptions/crashes) | FAIL (`APP-MACVIM-8` / `P1-LIVE-55`: `app_score_driver.py` fixed to launch `Contents/MacOS/Vim -g -f` matching host macOS; file window `VIM` opens, but `Frameworks/AppKit/NSApplication.m:2492-2499` calls `applicationShouldOpenUntitledFile:` without setting `NSAppleEventManager.currentAppleEvent` to `aevt`/`oapp`, so MacVim ignores `-MMNoWindow yes` and spawns an extra `[No Name] - VIM1` window on top (`:wq` -> `E32`); host-verified reproducer at `tools/tests/apitests/appkit/app_macvim8_oapp_event_test.m`) | FAIL (`P1-LIVE-55`: second launch shows a cut-off update dialog, then `SIGABRT` in `QA-DESKTOP-44`) |
| 4 | `sublime-text` 4215 | open a folder, edit and save a file | 0 / 0 | FAIL (`APP-SUBLIME-TEXT-8`: `APP-SUBLIME-TEXT-6` `NSWorkspace URLForApplicationWithBundleIdentifier:` (`20/20` parity) & `APP-SUBLIME-TEXT-7` `NSAlert beginSheetModalForWindow:completionHandler:` (`19/19` parity) both verified in tree awaiting non-sandbox `HB-GUI-interact-gate.sh` to commit; unmodified `sublime_text` 4215 now creates main window `wid=257`, displays alert sheet `wid=258`, spawns `plugin_host-3.14`, and stays alive `ST_ALIVE=1` with `0` `.ips` crashes; next rendering gap: `-[NSWindow colorSpace]` unimplemented -> `O2Image failed to init with colorSpace=(null)`) | ? | ? |
| 5 | `transmission` 4.1.5 | add a torrent file and transfer from a local peer | 0 / 0 | FAIL (`APP-TRANSMISSION-4`: `APP-TRANSMISSION-3` fixed `launch_activate_socket()` + `mDNSResponder` socket adoption + `NSDictionary` NULL-buffer guard; `tr_sessionInit` now completes, `/var/run/mDNSResponder` inode preserved, `Security` init passes, main `wid=265` created; then hits `NSInvalidArgumentException: -establishConnection only defined for abstract class` from empty `NSNibAXRelationshipConnector` inheriting `Frameworks/AppKit/nib.subproj/NSNibConnector.m:78` -> `SIGABRT` during `loadNibNamed:`) | ? | ? |
| 6 | `vlc` 3.0.24 | play a local H.264/AAC file with picture and sound | 1 / 13 (0 system; Breakpad Inspector only) | FAIL (`APP-VLC-2` WIP in `Frameworks/AppKit/` passed `17/17` host+`arm64` parity + `--build-only` GUI-interact, awaiting commit; `APP-VLC-5` landed `AudioToolbox` `AudioChannelLayout`/`ChannelMap`/`Latency`/`kHALOutputParam_Volume` (`15/15` parity PASS), `APP-VLC-6` landed `OpenGL` default Legacy CGL profile `0x1000` + `CGLTexImageIOSurface2D` implicit ctx bind + `VideoToolbox` `CFArray` pixfmt negotiation & color attachments (`14/14` parity PASS, live `--intf dummy --vout caopengllayer --aout auhal` `RC=0`, `0` crashes), and `APP-VLC-7` verified live `auhal` audio delivery (`11/11` parity + live unmodified `VLC 3.0.24` H.264+AAC MP4 `--aout auhal` `VLC_RC=0`, `65190` non-zero post-mix frames in `coreaudiod`, `0` xruns/crashes, `../build/evidence/app-vlc-7-playback-arm64.log`); GUI still hits `APP-VLC-3`: `macosx interface error: Loading the macosx interface failed` + `-[NSMutableArray_concrete defaultType]` in `NSApplication -finishLaunching`) | ? | ? |
| 7 | `firefox` 162.0.1 | load an HTTPS page, follow a link, type in a form | 0 / 28 | ? | ? | ? |
| 8 | `vscodium` 1.143.17232 | open a folder, edit, save, use the integrated terminal | 0 / 57 | ? | ? | ? |
| 9 | `iterm2` 3.7.10 | run a shell in two tabs and copy/paste between them | 0 / 36 | ? | ? | ? |
| 10 | `coteditor` 7.2.1 | open, highlight, edit and save a source file | 0 / 326 | ? | ? | ? |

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
