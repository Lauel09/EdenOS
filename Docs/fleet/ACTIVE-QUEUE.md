# EdenOS Active Queue

Updated: 2026-12-22. **Director & workers: read this file + `APP-SCOREBOARD.md` + `HARD-BLOCKERS.md` + `SUBSYSTEM-MAP.md` instead of `ROADMAP-ARCHIVE.md`.**

**Goal: unmodified Mac apps that work.** Progress is the score in [APP-SCOREBOARD.md](APP-SCOREBOARD.md), not the number of closed framework tickets. An API is built when a real app or an open bug needs it, not because a spec lists it.

## Fleet configuration
| Slots | Lane | Takes work from |
|---|---|---|
| #2, #3, #4 | **Apps** | `P0-LIVE-*` first, then the next failing step of an app in `APP-SCOREBOARD.md` |
| #7 | **Desktop bugs** | open `P1/P2-LIVE-*` in `HARD-BLOCKERS.md` (batch 3+ P2s); an app failure when none are open |
| #9 | **Foundations** | work below that several scoreboard apps need |
| #6 | Research | **Frozen** (specs already in `Docs/research/`) |
| #8 | Desktop QA | one read-only run per 10 completed build tasks; one `amd64` boot per week |

Slices stay ~200-600 LOC, 2-6 files, one gate, disjoint directories.

## Priority order
| Pri | Ticket | Scope | Exit |
|---:|---|---|---|
| **0** | **`P0-LIVE-21`** | Networking on desktop boot (`HARD-BLOCKERS.md`) | DHCP lease, DNS and HTTPS from unmodified `curl` on a cold boot |
| **1** | **`APP-0`** | Live scorer `tools/tests/desktop-e2e/app-score.sh <id> --arch arm64`: stage one corpus app, boot, launch it, do its job, soak 10 min, print `SCORE <id> launch= job= soak=`. Reuse `app_scoreboard.py`, `qmp_driver.py`, `png_verify.py`. Also fix `HB-P7-real-apps-compat-gate.sh`: its zero-gap check reads `missing_symbols_by_dylib`/`arch_mismatches`, but the auditor writes `missing_symbols_by_framework`/`arch_mismatch_dylibs`, so it cannot fail | Scores for Alacritty, Hex Fiend and MacVim |
| **2** | **`APP-<id>`** | Next failing step of each app, in scoreboard order: load gaps, launch, job, soak | That step passes and is registered in `regress-manifest.txt` |
| **3** | **`P1/P2-LIVE-*`** | Open desktop bugs | Live repro no longer reproduces |
| **4** | Foundations | Only gaps shared by 2+ scoreboard apps, cited by app and symbol or behavior. Finish `P8-*` slices already in flight, then stop extending them | The cited apps advance a step |

## Paused (do not dispatch)
- New first-party apps, including `P8-WEB-4` `Applications/Browser`; Pulse and Beacon get bug fixes only.
- `P8-FND-*`, `P8-CG-*`, `P8-WEB-*` slices that no scoreboard app or open bug needs.
- Track B (`P8-DEV-*`), Track C (`P8-HW-*`, `P8-PERIPH-*`, `P8-KERN-*`), `P8-DAEMON-*`, `P8-ABI-*`, `P8-RT-*`, new research.

## Landed epics
`P8-FONT-3..4`, `P8-SUI-4`, `P8-APPKIT-1..4`, `P8-WEB-2..3`, `P8-FND-1..3`, `P8-CG-2`. Landed means the slices are merged, not that the framework is complete. Open defect against `P8-WEB-2b`: its last recorded `amd64` gate (2026-12-22 18:25) failed with SIGBUS in `p8_web_2b_wpe_smoke`, with no later `amd64` pass found; recheck on the weekly `amd64` boot.

*Historical specs: [ROADMAP-ARCHIVE.md](ROADMAP-ARCHIVE.md); open only the line range a ticket cites.*
