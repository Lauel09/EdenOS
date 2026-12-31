# Terminal

A bare-minimum macOS terminal emulator in Objective-C:
AppKit + CoreGraphics only, zsh on a real PTY, no tabs, themes, profiles,
preferences, toolbars, or restore state. The project-internal types and
methods use the Vesper naming scheme (`VesperLedger`, `VesperOracle`,
`VesperConduit`, `VesperLoom`, `VesperStagehand`, `VesperPerch`).

## Build and run

```sh
./build.sh
open build/Terminal.app
```

Requires the Xcode Command Line Tools (`clang`, `codesign`). The app is ad-hoc
signed for local use.

## What it looks like

- White paper, black text, grey block cursor, light Aqua title bar
- 80×24 by default, Monaco 12 (classic Terminal “Basic”-style look)
- Title: `Documents — -zsh — 80×24`, with the leading name following the
  shell's working directory via OSC 7 (no document proxy icon)
- Snaps to whole character cells while resizing

## Features

- Real login zsh via `forkpty("/bin/zsh", argv0="-zsh")`; falls back to `/bin/sh`
- `TERM=xterm-256color`, 24-bit SGR, alternate screen (vim/less/top), scroll
  regions, scrollback (10,000 lines), soft-wrap reflow on resize
- UTF-8, wide CJK characters, emoji, combining marks (up to two per cell)
- Native key input with `NSTextInputClient` for input methods and dead keys
- Copy/paste (bracketed paste aware), drag selection, word/line click selection
- Font zoom with cell-accurate window resize
- Debug trace of raw PTY output: `MINIMAL_TERMINAL_TRACE=1`

## Controls

| Action | Key |
|---|---|
| Font bigger / smaller / reset | ⌘+ or ⌘= / ⌘- / ⌘0 |
| Clear buffer and history | ⌘K |
| Copy / Paste / Select All | ⌘C / ⌘V / ⌘A |
| Scroll history | wheel / Shift+PageUp, Shift+PageDown / ⌘↑, ⌘↓ |
| Select | drag; double-click word; triple-click line; Shift-click extend |

## Deliberately absent

Tabs, splits, multiple windows, profiles, settings, themes, font panel, find,
Inspector, Services, session restoration, mouse reporting to programs, links /
path actions, scripting, and the stock Terminal's per-profile key table.
