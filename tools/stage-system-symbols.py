#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""
stage-system-symbols.py (v2) -- EdenOS Harmony Vector Symbol Pipeline.

Packs ~500+ canonical SF Symbol mappings backed by:
  - Upstream @phosphor-icons/core@2.1.1 (MIT) across all 6 native weights:
    thin, light, regular, bold, fill, duotone
  - Upstream lucide-static@1.91.0 (ISC) fallbacks for macOS-specific symbols
  - Original EdenOS HarmonyIcons (MPL-2.0): Eden Leaf emblem + 7 first-party
    app icons (Atlas, Beacon, Pulse, Settings, Console, Disk Utility, Installer)
    in both Harmony Modern and Harmony Classic styles + Folder/Document/Volume

Outputs a single mmap-friendly, per-entry zlib-compressed binary archive:
  /System/Library/CoreServices/CoreGlyphs.bundle/Contents/Resources/HarmonySymbols.pack
plus SymbolMap.plist and Info.plist into sysroot-arm64 and/or sysroot-amd64.

Usage:
    /usr/bin/python3 tools/stage-system-symbols.py [--arch arm64|amd64|both]
"""

from __future__ import annotations

import argparse
import hashlib
import os
import plistlib
import re
import shutil
import struct
import subprocess
import sys
import tarfile
import urllib.error
import urllib.request
import zlib
from pathlib import Path
from typing import Dict, List, Set, Tuple

HSYM_MAGIC = 0x4D595348  # 'HSYM'
HSYM_VERSION = 1

PHOSPHOR_TARBALL_NAME = "phosphor-core-2.1.1.tgz"
PHOSPHOR_TARBALL_URL = "https://registry.npmjs.org/@phosphor-icons/core/-/core-2.1.1.tgz"
PHOSPHOR_TARBALL_SHA256 = "313332be6190b724da24107addd781799b48bf76b13963f24501112ffe1baadd"

LUCIDE_TARBALL_NAME = "lucide-static-1.91.0.tgz"
LUCIDE_TARBALL_URL = "https://registry.npmjs.org/lucide-static/-/lucide-static-1.91.0.tgz"
LUCIDE_TARBALL_SHA256 = "98e0b4bf2995f4fcf356442c6dc6e66980c4d5d45f71a2635d01be1a0b327b5d"

PHOSPHOR_WEIGHTS = ("thin", "light", "regular", "bold", "fill", "duotone")

# ---------------------------------------------------------------------------
# Curated SF Symbol -> (source, icon_name, default_weight)
# source:
#   "phosphor" : @phosphor-icons/core@2.1.1 (all 6 weights packed)
#   "lucide"   : lucide-static@1.91.0 (ISC fallback)
#   "eden"     : Resources/HarmonyIcons/<icon_name>.svg (MPL-2.0)
# ---------------------------------------------------------------------------
PHOSPHOR_SYMBOLS: Dict[str, Tuple[str, str]] = {
    # --- 1. Menu Bar, System Status & Connectivity ---
    "wifi": ("wifi-high", "regular"),
    "wifi.slash": ("wifi-slash", "regular"),
    "wifi.exclamationmark": ("wifi-x", "regular"),
    "wifi.router": ("wifi-high", "regular"),
    "antenna.radiowaves.left.and.right": ("broadcast", "regular"),
    "dot.radiowaves.left.and.right": ("broadcast", "regular"),
    "network": ("globe", "regular"),
    "globe": ("globe", "regular"),
    "globe.americas": ("globe-hemisphere-west", "regular"),
    "globe.europe.africa": ("globe-hemisphere-east", "regular"),
    "globe.asia.australia": ("globe-hemisphere-east", "regular"),
    "bluetooth": ("bluetooth", "regular"),
    "airplayaudio": ("airplay", "regular"),
    "airplayvideo": ("airplay", "regular"),
    "speaker": ("speaker-none", "regular"),
    "speaker.fill": ("speaker-none", "fill"),
    "speaker.slash": ("speaker-slash", "regular"),
    "speaker.slash.fill": ("speaker-slash", "fill"),
    "speaker.wave.1": ("speaker-low", "regular"),
    "speaker.wave.1.fill": ("speaker-low", "fill"),
    "speaker.wave.2": ("speaker-high", "regular"),
    "speaker.wave.2.fill": ("speaker-high", "fill"),
    "speaker.wave.3": ("speaker-high", "regular"),
    "speaker.wave.3.fill": ("speaker-high", "fill"),
    "battery.0": ("battery-empty", "regular"),
    "battery.25": ("battery-low", "regular"),
    "battery.50": ("battery-medium", "regular"),
    "battery.75": ("battery-high", "regular"),
    "battery.100": ("battery-full", "regular"),
    "battery.100.bolt": ("battery-charging", "regular"),
    "bolt": ("lightning", "regular"),
    "bolt.fill": ("lightning", "fill"),
    "bolt.slash": ("lightning-slash", "regular"),
    "bolt.circle": ("lightning", "duotone"),
    "bolt.circle.fill": ("lightning", "fill"),
    "clock": ("clock", "regular"),
    "clock.fill": ("clock", "fill"),
    "clock.arrow.circlepath": ("clock-counter-clockwise", "regular"),
    "alarm": ("alarm", "regular"),
    "alarm.fill": ("alarm", "fill"),
    "timer": ("timer", "regular"),
    "stopwatch": ("timer", "regular"),
    "hourglass": ("hourglass", "regular"),
    "hourglass.tophalf.filled": ("hourglass-high", "regular"),
    "hourglass.bottomhalf.filled": ("hourglass-low", "regular"),
    "sun.max": ("sun", "regular"),
    "sun.max.fill": ("sun", "fill"),
    "sun.min": ("sun-dim", "regular"),
    "sun.min.fill": ("sun-dim", "fill"),
    "sunrise": ("sun-horizon", "regular"),
    "sunset": ("sun-horizon", "regular"),
    "moon": ("moon", "regular"),
    "moon.fill": ("moon", "fill"),
    "moon.stars": ("moon-stars", "regular"),
    "moon.stars.fill": ("moon-stars", "fill"),
    "zzz": ("moon-stars", "regular"),
    "cloud": ("cloud", "regular"),
    "cloud.fill": ("cloud", "fill"),
    "cloud.rain": ("cloud-rain", "regular"),
    "cloud.bolt": ("cloud-lightning", "regular"),
    "cloud.snow": ("cloud-snow", "regular"),
    "cloud.sun": ("cloud-sun", "regular"),
    "cloud.moon": ("cloud-moon", "regular"),
    "wind": ("wind", "regular"),
    "snowflake": ("snowflake", "regular"),
    "drop": ("drop", "regular"),
    "drop.fill": ("drop", "fill"),
    "flame": ("flame", "regular"),
    "flame.fill": ("flame", "fill"),
    "bell": ("bell", "regular"),
    "bell.fill": ("bell", "fill"),
    "bell.slash": ("bell-slash", "regular"),
    "bell.slash.fill": ("bell-slash", "fill"),
    "bell.badge": ("bell-ringing", "regular"),
    "bell.badge.fill": ("bell-ringing", "fill"),
    "magnifyingglass": ("magnifying-glass", "regular"),
    "magnifyingglass.circle": ("magnifying-glass", "duotone"),
    "magnifyingglass.circle.fill": ("magnifying-glass", "fill"),
    "plus.magnifyingglass": ("magnifying-glass-plus", "regular"),
    "minus.magnifyingglass": ("magnifying-glass-minus", "regular"),
    "power": ("power", "regular"),
    "restart": ("arrow-clockwise", "regular"),
    "sleep": ("moon", "regular"),

    # --- 2. Settings, Hardware, Security & Privacy ---
    "gear": ("gear", "regular"),
    "gear.fill": ("gear", "fill"),
    "gearshape": ("gear", "regular"),
    "gearshape.fill": ("gear", "fill"),
    "gearshape.2": ("gear-six", "regular"),
    "gearshape.2.fill": ("gear-six", "fill"),
    "slider.horizontal.3": ("sliders-horizontal", "regular"),
    "slider.vertical.3": ("sliders", "regular"),
    "switch.2": ("toggle-right", "regular"),
    "paintbrush": ("paint-brush", "regular"),
    "paintbrush.fill": ("paint-brush", "fill"),
    "paintpalette": ("palette", "regular"),
    "paintpalette.fill": ("palette", "fill"),
    "eyedropper": ("eyedropper", "regular"),
    "swatchpalette": ("swatches", "regular"),
    "sparkles": ("sparkle", "regular"),
    "wand.and.stars": ("magic-wand", "regular"),
    "display": ("monitor", "regular"),
    "display.2": ("monitor", "duotone"),
    "desktopcomputer": ("desktop", "regular"),
    "laptopcomputer": ("laptop", "regular"),
    "ipad": ("device-tablet", "regular"),
    "iphone": ("device-mobile", "regular"),
    "applewatch": ("watch", "regular"),
    "tv": ("television", "regular"),
    "keyboard": ("keyboard", "regular"),
    "computermouse": ("mouse", "regular"),
    "computermouse.fill": ("mouse", "fill"),
    "gamecontroller": ("game-controller", "regular"),
    "gamecontroller.fill": ("game-controller", "fill"),
    "headphones": ("headphones", "regular"),
    "mic": ("microphone", "regular"),
    "mic.fill": ("microphone", "fill"),
    "mic.slash": ("microphone-slash", "regular"),
    "mic.slash.fill": ("microphone-slash", "fill"),
    "camera": ("camera", "regular"),
    "camera.fill": ("camera", "fill"),
    "video": ("video-camera", "regular"),
    "video.fill": ("video-camera", "fill"),
    "video.slash": ("video-camera-slash", "regular"),
    "printer": ("printer", "regular"),
    "printer.fill": ("printer", "fill"),
    "scanner": ("scan", "regular"),
    "cpu": ("cpu", "regular"),
    "cpu.fill": ("cpu", "fill"),
    "memorychip": ("memory", "regular"),
    "memorychip.fill": ("memory", "fill"),
    "thermometer": ("thermometer", "regular"),
    "thermometer.medium": ("thermometer-simple", "regular"),
    "thermometer.sun": ("thermometer-hot", "regular"),
    "thermometer.snowflake": ("thermometer-cold", "regular"),
    "gauge": ("gauge", "regular"),
    "gauge.medium": ("gauge", "regular"),
    "gauge.high": ("speedometer", "regular"),
    "speedometer": ("speedometer", "regular"),
    "waveform.path.ecg": ("pulse", "regular"),
    "waveform": ("waveform", "regular"),
    "chart.bar": ("chart-bar", "regular"),
    "chart.bar.fill": ("chart-bar", "fill"),
    "chart.line.uptrend.xyaxis": ("chart-line-up", "regular"),
    "chart.pie": ("chart-pie", "regular"),
    "chart.pie.fill": ("chart-pie", "fill"),
    "lock": ("lock", "regular"),
    "lock.fill": ("lock", "fill"),
    "lock.open": ("lock-open", "regular"),
    "lock.open.fill": ("lock-open", "fill"),
    "lock.shield": ("shield-check", "regular"),
    "lock.shield.fill": ("shield-check", "fill"),
    "key": ("key", "regular"),
    "key.fill": ("key", "fill"),
    "key.horizontal": ("key", "regular"),
    "key.horizontal.fill": ("key", "fill"),
    "shield": ("shield", "regular"),
    "shield.fill": ("shield", "fill"),
    "shield.lefthalf.filled": ("shield", "duotone"),
    "shield.slash": ("shield-slash", "regular"),
    "checkmark.shield": ("shield-check", "regular"),
    "checkmark.shield.fill": ("shield-check", "fill"),
    "exclamationmark.shield": ("shield-warning", "regular"),
    "exclamationmark.shield.fill": ("shield-warning", "fill"),
    "hand.raised": ("hand-palm", "regular"),
    "hand.raised.fill": ("hand-palm", "fill"),
    "hand.point.up.left": ("cursor", "regular"),
    "hand.point.up.left.fill": ("cursor", "fill"),
    "touchid": ("fingerprint", "regular"),
    "faceid": ("smiley", "regular"),
    "person": ("user", "regular"),
    "person.fill": ("user", "fill"),
    "person.circle": ("user-circle", "regular"),
    "person.circle.fill": ("user-circle", "fill"),
    "person.crop.circle": ("user-circle", "regular"),
    "person.crop.circle.fill": ("user-circle", "fill"),
    "person.crop.square": ("user-square", "regular"),
    "person.2": ("users", "regular"),
    "person.2.fill": ("users", "fill"),
    "person.3": ("users-three", "regular"),
    "person.3.fill": ("users-three", "fill"),
    "person.badge.plus": ("user-plus", "regular"),
    "person.badge.minus": ("user-minus", "regular"),
    "person.badge.key": ("user-gear", "regular"),
    "accessibility": ("wheelchair", "regular"),
    "figure.stand": ("person", "regular"),

    # --- 3. Window Chrome, Navigation, Arrows & Controls ---
    "xmark": ("x", "regular"),
    "xmark.circle": ("x-circle", "regular"),
    "xmark.circle.fill": ("x-circle", "fill"),
    "xmark.square": ("x-square", "regular"),
    "xmark.square.fill": ("x-square", "fill"),
    "xmark.octagon": ("prohibit", "regular"),
    "xmark.octagon.fill": ("prohibit", "fill"),
    "plus": ("plus", "regular"),
    "plus.circle": ("plus-circle", "regular"),
    "plus.circle.fill": ("plus-circle", "fill"),
    "plus.square": ("plus-square", "regular"),
    "plus.square.fill": ("plus-square", "fill"),
    "minus": ("minus", "regular"),
    "minus.circle": ("minus-circle", "regular"),
    "minus.circle.fill": ("minus-circle", "fill"),
    "minus.square": ("minus-square", "regular"),
    "minus.square.fill": ("minus-square", "fill"),
    "checkmark": ("check", "regular"),
    "checkmark.circle": ("check-circle", "regular"),
    "checkmark.circle.fill": ("check-circle", "fill"),
    "checkmark.square": ("check-square", "regular"),
    "checkmark.square.fill": ("check-square", "fill"),
    "chevron.left": ("caret-left", "regular"),
    "chevron.right": ("caret-right", "regular"),
    "chevron.up": ("caret-up", "regular"),
    "chevron.down": ("caret-down", "regular"),
    "chevron.up.chevron.down": ("caret-up-down", "regular"),
    "chevron.left.2": ("caret-double-left", "regular"),
    "chevron.right.2": ("caret-double-right", "regular"),
    "chevron.up.circle": ("caret-circle-up", "regular"),
    "chevron.down.circle": ("caret-circle-down", "regular"),
    "chevron.left.circle": ("caret-circle-left", "regular"),
    "chevron.right.circle": ("caret-circle-right", "regular"),
    "arrow.left": ("arrow-left", "regular"),
    "arrow.right": ("arrow-right", "regular"),
    "arrow.up": ("arrow-up", "regular"),
    "arrow.down": ("arrow-down", "regular"),
    "arrow.up.left": ("arrow-up-left", "regular"),
    "arrow.up.right": ("arrow-up-right", "regular"),
    "arrow.down.left": ("arrow-down-left", "regular"),
    "arrow.down.right": ("arrow-down-right", "regular"),
    "arrow.left.circle": ("arrow-circle-left", "regular"),
    "arrow.left.circle.fill": ("arrow-circle-left", "fill"),
    "arrow.right.circle": ("arrow-circle-right", "regular"),
    "arrow.right.circle.fill": ("arrow-circle-right", "fill"),
    "arrow.up.circle": ("arrow-circle-up", "regular"),
    "arrow.up.circle.fill": ("arrow-circle-up", "fill"),
    "arrow.down.circle": ("arrow-circle-down", "regular"),
    "arrow.down.circle.fill": ("arrow-circle-down", "fill"),
    "arrow.clockwise": ("arrow-clockwise", "regular"),
    "arrow.counterclockwise": ("arrow-counter-clockwise", "regular"),
    "arrow.2.squarepath": ("arrows-clockwise", "regular"),
    "arrow.triangle.2.circlepath": ("arrows-clockwise", "regular"),
    "arrow.up.arrow.down": ("arrows-down-up", "regular"),
    "arrow.left.arrow.right": ("arrows-left-right", "regular"),
    "arrow.uturn.left": ("arrow-u-up-left", "regular"),
    "arrow.uturn.right": ("arrow-u-up-right", "regular"),
    "arrow.uturn.backward": ("arrow-u-up-left", "regular"),
    "arrow.uturn.forward": ("arrow-u-up-right", "regular"),
    "arrow.turn.down.left": ("arrow-elbow-down-left", "regular"),
    "arrow.turn.down.right": ("arrow-elbow-down-right", "regular"),
    "arrow.up.right.square": ("arrow-square-out", "regular"),
    "arrow.down.to.line": ("arrow-line-down", "regular"),
    "arrow.up.to.line": ("arrow-line-up", "regular"),
    "arrow.left.to.line": ("arrow-line-left", "regular"),
    "arrow.right.to.line": ("arrow-line-right", "regular"),
    "arrow.up.left.and.arrow.down.right": ("arrows-out-simple", "regular"),
    "arrow.down.right.and.arrow.up.left": ("arrows-in-simple", "regular"),
    "ellipsis": ("dots-three", "regular"),
    "ellipsis.circle": ("dots-three-circle", "regular"),
    "ellipsis.circle.fill": ("dots-three-circle", "fill"),
    "ellipsis.vertical": ("dots-three-vertical", "regular"),
    "line.3.horizontal": ("list", "regular"),
    "line.3.horizontal.decrease": ("funnel-simple", "regular"),
    "line.3.horizontal.decrease.circle": ("funnel", "regular"),
    "sidebar.left": ("sidebar", "regular"),
    "sidebar.right": ("sidebar-simple", "regular"),
    "rectangle.split.3x1": ("columns", "regular"),
    "rectangle.split.2x1": ("columns", "regular"),
    "rectangle.split.1x2": ("rows", "regular"),
    "square.split.2x1": ("columns", "regular"),
    "square.split.1x2": ("rows", "regular"),
    "square.grid.2x2": ("squares-four", "regular"),
    "square.grid.2x2.fill": ("squares-four", "fill"),
    "square.grid.3x3": ("grid-nine", "regular"),
    "rectangle.grid.1x2": ("rows", "regular"),
    "list.bullet": ("list-bullets", "regular"),
    "list.number": ("list-numbers", "regular"),
    "list.dash": ("list-dashes", "regular"),
    "list.star": ("list-star", "regular"),
    "checklist": ("list-checks", "regular"),
    "info": ("info", "regular"),
    "info.circle": ("info", "regular"),
    "info.circle.fill": ("info", "fill"),
    "questionmark": ("question", "regular"),
    "questionmark.circle": ("question", "regular"),
    "questionmark.circle.fill": ("question", "fill"),
    "questionmark.square.dashed": ("question", "duotone"),
    "exclamationmark": ("warning", "regular"),
    "exclamationmark.circle": ("warning-circle", "regular"),
    "exclamationmark.circle.fill": ("warning-circle", "fill"),
    "exclamationmark.triangle": ("warning", "regular"),
    "exclamationmark.triangle.fill": ("warning", "fill"),
    "exclamationmark.octagon": ("warning-octagon", "regular"),
    "exclamationmark.octagon.fill": ("warning-octagon", "fill"),
    "nosign": ("prohibit", "regular"),

    # --- 4. Files, Atlas, Storage, Dock & Clipboard ---
    "house": ("house", "regular"),
    "house.fill": ("house", "fill"),
    "building.2": ("buildings", "regular"),
    "folder": ("folder", "regular"),
    "folder.fill": ("folder", "fill"),
    "folder.badge.plus": ("folder-plus", "regular"),
    "folder.badge.minus": ("folder-minus", "regular"),
    "folder.badge.person.crop": ("folder-user", "regular"),
    "folder.badge.gearshape": ("folder-simple", "regular"),
    "folder.open": ("folder-open", "regular"),
    "doc": ("file", "regular"),
    "doc.fill": ("file", "fill"),
    "doc.text": ("file-text", "regular"),
    "doc.text.fill": ("file-text", "fill"),
    "doc.plaintext": ("file-text", "regular"),
    "doc.richtext": ("file-doc", "regular"),
    "doc.badge.plus": ("file-plus", "regular"),
    "doc.badge.minus": ("file-minus", "regular"),
    "doc.badge.arrow.up": ("file-arrow-up", "regular"),
    "doc.badge.gearshape": ("file-code", "regular"),
    "doc.text.magnifyingglass": ("file-magnifying-glass", "regular"),
    "doc.zipper": ("file-zip", "regular"),
    "doc.on.doc": ("copy", "regular"),
    "doc.on.doc.fill": ("copy", "fill"),
    "doc.on.clipboard": ("clipboard-text", "regular"),
    "clipboard": ("clipboard", "regular"),
    "clipboard.fill": ("clipboard", "fill"),
    "scissors": ("scissors", "regular"),
    "trash": ("trash", "regular"),
    "trash.fill": ("trash", "fill"),
    "trash.slash": ("trash-simple", "regular"),
    "archivebox": ("archive", "regular"),
    "archivebox.fill": ("archive", "fill"),
    "tray": ("tray", "regular"),
    "tray.fill": ("tray", "fill"),
    "tray.full": ("tray", "duotone"),
    "tray.and.arrow.down": ("tray-arrow-down", "regular"),
    "tray.and.arrow.up": ("tray-arrow-up", "regular"),
    "externaldrive": ("hard-drive", "regular"),
    "externaldrive.fill": ("hard-drive", "fill"),
    "internaldrive": ("hard-drives", "regular"),
    "internaldrive.fill": ("hard-drives", "fill"),
    "opticaldisc": ("disc", "regular"),
    "opticaldisc.fill": ("disc", "fill"),
    "opticaldiscdrive": ("disc", "regular"),
    "sdcard": ("sim-card", "regular"),
    "cylinder": ("database", "regular"),
    "cylinder.split.1x2": ("database", "duotone"),
    "server.rack": ("hard-drives", "regular"),
    "icloud": ("cloud", "regular"),
    "icloud.fill": ("cloud", "fill"),
    "icloud.and.arrow.down": ("cloud-arrow-down", "regular"),
    "icloud.and.arrow.up": ("cloud-arrow-up", "regular"),
    "icloud.slash": ("cloud-slash", "regular"),
    "checkmark.icloud": ("cloud-check", "regular"),
    "square.and.arrow.up": ("export", "regular"),
    "square.and.arrow.down": ("download-simple", "regular"),
    "arrow.down.doc": ("file-arrow-down", "regular"),
    "arrow.up.doc": ("file-arrow-up", "regular"),
    "shippingbox": ("package", "regular"),
    "shippingbox.fill": ("package", "fill"),
    "tag": ("tag", "regular"),
    "tag.fill": ("tag", "fill"),
    "tags": ("tag-chevron", "regular"),
    "paperclip": ("paperclip", "regular"),
    "link": ("link", "regular"),
    "link.circle": ("link-simple", "regular"),
    "pin": ("push-pin", "regular"),
    "pin.fill": ("push-pin", "fill"),
    "pin.slash": ("push-pin-slash", "regular"),
    "flag": ("flag", "regular"),
    "flag.fill": ("flag", "fill"),
    "bookmark": ("bookmark-simple", "regular"),
    "bookmark.fill": ("bookmark-simple", "fill"),
    "book": ("book", "regular"),
    "book.fill": ("book", "fill"),
    "book.closed": ("book-bookmark", "regular"),
    "books.vertical": ("books", "regular"),
    "newspaper": ("newspaper", "regular"),
    "safari": ("compass", "regular"),
    "compass.drawing": ("compass", "regular"),
    "map": ("map-trifold", "regular"),
    "map.fill": ("map-trifold", "fill"),
    "mappin": ("map-pin", "regular"),
    "mappin.and.ellipse": ("map-pin", "duotone"),
    "location": ("navigation-arrow", "regular"),
    "location.fill": ("navigation-arrow", "fill"),
    "app": ("app-window", "regular"),
    "app.fill": ("app-window", "fill"),
    "app.badge": ("app-window", "duotone"),
    "macwindow": ("browser", "regular"),
    "macwindow.badge.plus": ("browsers", "regular"),
    "dock.rectangle": ("app-window", "regular"),
    "menubar.rectangle": ("layout", "regular"),
    "squares.below.rectangle": ("stack", "regular"),
    "square.stack.3d.up": ("stack", "regular"),
    "square.stack.3d.up.fill": ("stack", "fill"),

    # --- 5. Text Editing, Code, Dev & Productivity (CotEditor/Alacritty/MacVim/Skim) ---
    "terminal": ("terminal", "regular"),
    "terminal.fill": ("terminal-window", "fill"),
    "chevron.left.forwardslash.chevron.right": ("code", "regular"),
    "curlybraces": ("brackets-curly", "regular"),
    "curlybraces.square": ("code-block", "regular"),
    "hammer": ("hammer", "regular"),
    "hammer.fill": ("hammer", "fill"),
    "wrench": ("wrench", "regular"),
    "wrench.fill": ("wrench", "fill"),
    "wrench.and.screwdriver": ("wrench", "duotone"),
    "wrench.and.screwdriver.fill": ("wrench", "fill"),
    "screwdriver": ("screwdriver", "regular"),
    "ant": ("bug", "regular"),
    "ant.fill": ("bug", "fill"),
    "ladybug": ("bug-beetle", "regular"),
    "cube": ("cube", "regular"),
    "cube.fill": ("cube", "fill"),
    "cube.transparent": ("cube-transparent", "regular"),
    "puzzlepiece": ("puzzle-piece", "regular"),
    "puzzlepiece.extension": ("puzzle-piece", "regular"),
    "puzzlepiece.fill": ("puzzle-piece", "fill"),
    "function": ("function", "regular"),
    "number": ("hash", "regular"),
    "percent": ("percent", "regular"),
    "at": ("at", "regular"),
    "bold": ("text-b", "regular"),
    "italic": ("text-italic", "regular"),
    "underline": ("text-underline", "regular"),
    "strikethrough": ("text-strikethrough", "regular"),
    "textformat": ("text-aa", "regular"),
    "textformat.size": ("text-aa", "regular"),
    "textformat.abc": ("text-t", "regular"),
    "text.alignleft": ("text-align-left", "regular"),
    "text.aligncenter": ("text-align-center", "regular"),
    "text.alignright": ("text-align-right", "regular"),
    "text.justify": ("text-align-justify", "regular"),
    "increase.indent": ("text-indent", "regular"),
    "decrease.indent": ("text-outdent", "regular"),
    "character.cursor.ibeam": ("cursor-text", "regular"),
    "pencil": ("pencil-simple", "regular"),
    "pencil.circle": ("pencil-circle", "regular"),
    "pencil.line": ("pencil-simple-line", "regular"),
    "pencil.and.outline": ("note-pencil", "regular"),
    "square.and.pencil": ("note-pencil", "regular"),
    "highlighter": ("highlighter", "regular"),
    "eraser": ("eraser", "regular"),
    "note": ("note", "regular"),
    "note.text": ("notepad", "regular"),
    "calendar": ("calendar", "regular"),
    "calendar.badge.plus": ("calendar-plus", "regular"),
    "calendar.badge.clock": ("calendar-check", "regular"),
    "envelope": ("envelope", "regular"),
    "envelope.fill": ("envelope", "fill"),
    "envelope.open": ("envelope-open", "regular"),
    "paperplane": ("paper-plane-tilt", "regular"),
    "paperplane.fill": ("paper-plane-tilt", "fill"),
    "bubble.left": ("chat-circle", "regular"),
    "bubble.left.fill": ("chat-circle", "fill"),
    "bubble.left.and.bubble.right": ("chats-circle", "regular"),
    "quote.bubble": ("quotes", "regular"),
    "phone": ("phone", "regular"),
    "phone.fill": ("phone", "fill"),
    "crop": ("crop", "regular"),
    "rotate.left": ("arrow-counter-clockwise", "regular"),
    "rotate.right": ("arrow-clockwise", "regular"),
    "flip.horizontal": ("flip-horizontal", "regular"),
    "photo": ("image", "regular"),
    "photo.fill": ("image", "fill"),
    "photo.on.rectangle": ("images", "regular"),
    "film": ("film-strip", "regular"),
    "music.note": ("music-note", "regular"),
    "music.note.list": ("playlist", "regular"),
    "pianokeys": ("piano-keys", "regular"),
    "qrcode": ("qr-code", "regular"),
    "barcode": ("barcode", "regular"),
    "ruler": ("ruler", "regular"),
    "selection.pin.in.out": ("selection", "regular"),
    "lasso": ("lasso", "regular"),
    "circle.lefthalf.filled": ("circle-half", "regular"),
    "circle.righthalf.filled": ("circle-half-tilt", "regular"),
    "eye": ("eye", "regular"),
    "eye.fill": ("eye", "fill"),
    "eye.slash": ("eye-slash", "regular"),
    "eye.slash.fill": ("eye-slash", "fill"),
    "glasses": ("eyeglasses", "regular"),
    "binoculars": ("binoculars", "regular"),

    # --- 6. Media Controls, Ratings & Shapes ---
    "play": ("play", "regular"),
    "play.fill": ("play", "fill"),
    "play.circle": ("play-circle", "regular"),
    "play.circle.fill": ("play-circle", "fill"),
    "pause": ("pause", "regular"),
    "pause.fill": ("pause", "fill"),
    "pause.circle": ("pause-circle", "regular"),
    "pause.circle.fill": ("pause-circle", "fill"),
    "stop": ("stop", "regular"),
    "stop.fill": ("stop", "fill"),
    "stop.circle": ("stop-circle", "regular"),
    "stop.circle.fill": ("stop-circle", "fill"),
    "record.circle": ("record", "regular"),
    "backward": ("rewind", "regular"),
    "backward.fill": ("rewind", "fill"),
    "forward": ("fast-forward", "regular"),
    "forward.fill": ("fast-forward", "fill"),
    "backward.end": ("skip-back", "regular"),
    "backward.end.fill": ("skip-back", "fill"),
    "forward.end": ("skip-forward", "regular"),
    "forward.end.fill": ("skip-forward", "fill"),
    "shuffle": ("shuffle", "regular"),
    "repeat": ("repeat", "regular"),
    "repeat.1": ("repeat-once", "regular"),
    "gobackward.15": ("rewind", "regular"),
    "goforward.15": ("fast-forward", "regular"),
    "captions.bubble": ("closed-captioning", "regular"),
    "star": ("star", "regular"),
    "star.fill": ("star", "fill"),
    "star.leadinghalf.filled": ("star-half", "regular"),
    "heart": ("heart", "regular"),
    "heart.fill": ("heart", "fill"),
    "heart.slash": ("heart-break", "regular"),
    "hand.thumbsup": ("thumbs-up", "regular"),
    "hand.thumbsup.fill": ("thumbs-up", "fill"),
    "hand.thumbsdown": ("thumbs-down", "regular"),
    "hand.thumbsdown.fill": ("thumbs-down", "fill"),
    "crown": ("crown", "regular"),
    "crown.fill": ("crown", "fill"),
    "trophy": ("trophy", "regular"),
    "medal": ("medal", "regular"),
    "rosette": ("seal-check", "regular"),
    "gift": ("gift", "regular"),
    "cart": ("shopping-cart", "regular"),
    "cart.fill": ("shopping-cart", "fill"),
    "bag": ("shopping-bag", "regular"),
    "bag.fill": ("shopping-bag", "fill"),
    "creditcard": ("credit-card", "regular"),
    "creditcard.fill": ("credit-card", "fill"),
    "banknote": ("money", "regular"),
    "briefcase": ("briefcase", "regular"),
    "briefcase.fill": ("briefcase", "fill"),
    "graduationcap": ("graduation-cap", "regular"),
    "lightbulb": ("lightbulb", "regular"),
    "lightbulb.fill": ("lightbulb", "fill"),
    "leaf": ("leaf", "regular"),
    "leaf.fill": ("leaf", "fill"),
    "tree": ("tree", "regular"),
    "pawprint": ("paw-print", "regular"),
    "airplane": ("airplane", "regular"),
    "car": ("car", "regular"),
    "bicycle": ("bicycle", "regular"),
    "tram": ("train", "regular"),
    "ferry": ("boat", "regular"),
    "fuelpump": ("gas-pump", "regular"),
    "cup.and.saucer": ("coffee", "regular"),
    "fork.knife": ("fork-knife", "regular"),
    "bed.double": ("bed", "regular"),
    "circle": ("circle", "regular"),
    "circle.fill": ("circle", "fill"),
    "circle.dashed": ("circle-dashed", "regular"),
    "square": ("square", "regular"),
    "square.fill": ("square", "fill"),
    "square.dashed": ("selection", "regular"),
    "triangle": ("triangle", "regular"),
    "triangle.fill": ("triangle", "fill"),
    "diamond": ("diamond", "regular"),
    "diamond.fill": ("diamond", "fill"),
    "hexagon": ("hexagon", "regular"),
    "hexagon.fill": ("hexagon", "fill"),
    "octagon": ("octagon", "regular"),
    "capsule": ("pill", "regular"),
    "oval": ("circle", "regular"),
    "rectangle": ("rectangle", "regular"),
    "rectangle.fill": ("rectangle", "fill"),
    "rectangle.roundedtop": ("rectangle", "regular"),
    "scope": ("crosshair", "regular"),
    "target": ("target", "regular"),
    "atom": ("atom", "regular"),
    "infinity": ("infinity", "regular"),
    "divide": ("divide", "regular"),
    "multiply": ("x", "regular"),
    "equal": ("equals", "regular"),
    "sum": ("sigma", "regular"),
    "angle": ("angle", "regular"),
    "tablecells": ("table", "regular"),
    "square.and.line.vertical.and.square": ("split-horizontal", "regular"),
    "rectangle.on.rectangle": ("browsers", "regular"),
    "rectangle.portrait": ("file", "regular"),
    "doc.viewfinder": ("scan", "regular"),
    "viewfinder": ("corners-out", "regular"),
    "arrow.up.left.and.down.right.magnifyingglass": ("magnifying-glass-plus", "regular"),
    "pip": ("picture-in-picture", "regular"),
    "pip.enter": ("picture-in-picture", "regular"),
    "pip.exit": ("picture-in-picture", "regular"),
    "rectangle.compress.vertical": ("arrows-in-line-vertical", "regular"),
    "rectangle.expand.vertical": ("arrows-out-line-vertical", "regular"),
    "arrow.up.and.down.and.arrow.left.and.right": ("arrows-out-cardinal", "regular"),
    "move.3d": ("arrows-out-cardinal", "regular"),
    "dial.min": ("gauge", "regular"),
    "dial.max": ("gauge", "fill"),
    "slider.horizontal.below.rectangle": ("sliders-horizontal", "regular"),
    "tuningfork": ("sliders", "regular"),
    "metronome": ("metronome", "regular"),
    "waveform.circle": ("waveform", "duotone"),
    "hifispeaker": ("speaker-hifi", "regular"),
    "radio": ("radio", "regular"),
    "tv.and.hifispeaker.fill": ("television", "fill"),
    "cable.connector": ("plug", "regular"),
    "powerplug": ("plug", "regular"),
    "powerplug.fill": ("plug", "fill"),
    "batteryblock": ("battery-charging-vertical", "regular"),
    "flashlight.on.fill": ("flashlight", "fill"),
    "flashlight.off.fill": ("flashlight", "regular"),
    "camera.filters": ("aperture", "regular"),
    "aperture": ("aperture", "regular"),
    "gyroscope": ("compass", "regular"),
    "level": ("ruler", "regular"),
    "barometer": ("gauge", "regular"),
    "humidity": ("drop-half", "regular"),
    "aqi.medium": ("wind", "regular"),
    "umbrella": ("umbrella", "regular"),
    "tornado": ("tornado", "regular"),
    "rainbow": ("rainbow", "regular"),
    "moon.haze": ("cloud-moon", "regular"),
    "sun.haze": ("sun-horizon", "regular"),
    "thermometer.high": ("thermometer-hot", "regular"),
    "thermometer.low": ("thermometer-cold", "regular"),
    "heart.text.square": ("heartbeat", "regular"),
    "cross": ("first-aid", "regular"),
    "cross.case": ("first-aid-kit", "regular"),
    "pills": ("pill", "regular"),
    "bandage": ("bandaids", "regular"),
    "stethoscope": ("stethoscope", "regular"),
    "syringe": ("syringe", "regular"),
    "brain": ("brain", "regular"),
    "ear": ("ear", "regular"),
    "mouth": ("smiley", "regular"),
    "lungs": ("heartbeat", "regular"),
    "figure.walk": ("person-simple-walk", "regular"),
    "figure.run": ("person-simple-run", "regular"),
    "sportscourt": ("trophy", "regular"),
    "dumbbell": ("barbell", "regular"),
    "tennisball": ("tennis-ball", "regular"),
    "basketball": ("basketball", "regular"),
    "soccerball": ("soccer-ball", "regular"),
    "football": ("football", "regular"),
    "baseball": ("baseball", "regular"),
    "theatermasks": ("mask-happy", "regular"),
    "ticket": ("ticket", "regular"),
    "die.face.5": ("dice-five", "regular"),
    "paintbucket": ("paint-bucket", "regular"),
    "scribble": ("scribble-loop", "regular"),
    "lasso.and.sparkles": ("magic-wand", "regular"),
    "flowchart": ("flow-arrow", "regular"),
    "point.topleft.down.curvedto.point.bottomright.up": ("bezier-curve", "regular"),
    "perspective": ("cube-focus", "regular"),
    "skew": ("parallelogram", "regular"),
    "mosaic": ("squares-four", "regular"),
    "checkerboard.rectangle": ("checkerboard", "regular"),
    "dot.squareshape.split.2x2": ("grid-four", "regular"),
    "rectangle.3.group": ("cards", "regular"),
    "square.on.square": ("copy-simple", "regular"),
    "plus.square.on.square": ("copy", "regular"),
    "rectangle.stack": ("stack-simple", "regular"),
    "rectangle.stack.fill": ("stack-simple", "fill"),
    "tray.2": ("tray", "regular"),
    "externaldrive.connected.to.line.below": ("hard-drives", "regular"),
    "network.badge.shield.half.filled": ("shield-check", "duotone"),
    "lock.doc": ("file-lock", "regular"),
    "doc.badge.ellipsis": ("file-dashed", "regular"),
    "folder.badge.questionmark": ("folder-dashed", "regular"),
    "arrow.triangle.branch": ("git-branch", "regular"),
    "arrow.triangle.merge": ("git-merge", "regular"),
    "arrow.triangle.pull": ("git-pull-request", "regular"),
    "point.3.connected.trianglepath.dotted": ("git-commit", "regular"),
    "tuningfork.circle": ("git-fork", "regular"),
    "square.and.arrow.up.circle": ("share-network", "regular"),
    "person.wave.2": ("broadcast", "regular"),
    "megaphone": ("megaphone", "regular"),
    "megaphone.fill": ("megaphone", "fill"),
    "horn": ("megaphone-simple", "regular"),
    "lifepreserver": ("lifebuoy", "regular"),
    "binoculars.fill": ("binoculars", "fill"),
    "compass": ("compass", "regular"),
    "signpost.right": ("signpost", "regular"),
    "globe.desk": ("globe-stand", "regular"),
    "hourglass.circle": ("hourglass-medium", "regular"),
    "calendar.circle": ("calendar-blank", "regular"),
    "clock.badge.checkmark": ("clock-countdown", "regular"),
    "stopwatch.fill": ("timer", "fill"),
    "bell.and.waves.left.and.right": ("bell-ringing", "regular"),
    "envelope.badge": ("envelope-simple", "regular"),
    "tray.circle": ("tray", "duotone"),
    "paperplane.circle": ("paper-plane-right", "regular"),
    "bubble.right": ("chat", "regular"),
    "bubble.right.fill": ("chat", "fill"),
    "text.bubble": ("chat-text", "regular"),
    "exclamationmark.bubble": ("chat-centered-dots", "regular"),
    "checkmark.bubble": ("chat-circle-text", "regular"),
    "phone.arrow.up.right": ("phone-outgoing", "regular"),
    "phone.arrow.down.left": ("phone-incoming", "regular"),
    "phone.down": ("phone-disconnect", "regular"),
    "video.badge.plus": ("video-camera", "duotone"),
    "music.mic": ("microphone-stage", "regular"),
    "guitars": ("guitar", "regular"),
    "beats.headphones": ("headphones", "fill"),
    "airpods": ("headphones", "regular"),
    "hifispeaker.2": ("speaker-hifi", "duotone"),
    "photo.stack": ("images-square", "regular"),
    "camera.viewfinder": ("camera-plus", "regular"),
    "livephoto": ("aperture", "duotone"),
    "slowmo": ("spinner", "regular"),
    "timelapse": ("clock-clockwise", "regular"),
    "burst": ("stack", "duotone"),
    "pano": ("panorama", "regular"),
    "aspectratio": ("frame-corners", "regular"),
    "crop.rotate": ("crop", "duotone"),
    "dial": ("gauge", "duotone"),
    "wand.and.rays": ("magic-wand", "duotone"),
    "sparkle": ("sparkle", "fill"),
    "moon.circle": ("moon", "duotone"),
    "sun.max.circle": ("sun", "duotone"),
    "star.circle": ("star", "duotone"),
    "heart.circle": ("heart", "duotone"),
    "flag.circle": ("flag", "duotone"),
    "bookmark.circle": ("bookmark-simple", "duotone"),
    "tag.circle": ("tag", "duotone"),
    "folder.circle": ("folder", "duotone"),
    "doc.circle": ("file", "duotone"),
    "trash.circle": ("trash", "duotone"),
    "paperclip.circle": ("paperclip", "duotone"),
    "pin.circle": ("push-pin", "duotone"),
    "lock.circle": ("lock", "duotone"),
    "gearshape.circle": ("gear", "duotone"),
    "house.circle": ("house", "duotone"),
    "bell.circle": ("bell", "duotone"),
    "envelope.circle": ("envelope", "duotone"),
    "phone.circle": ("phone", "duotone"),
    "camera.circle": ("camera", "duotone"),
    "mic.circle": ("microphone", "duotone"),
    "play.square": ("play", "duotone"),
    "pause.rectangle": ("pause", "duotone"),
    "stop.square": ("stop", "duotone"),
    "bolt.square": ("lightning", "duotone"),
    "flame.circle": ("flame", "duotone"),
    "leaf.circle": ("leaf", "duotone"),
}

# ---------------------------------------------------------------------------
# Secondary Lucide (ISC) fallbacks for macOS-specific symbols absent/distinct
# in Phosphor (~40 curated symbols).
# ---------------------------------------------------------------------------
LUCIDE_FALLBACK_SYMBOLS: Dict[str, str] = {
    "command": "command",
    "command.circle": "command",
    "command.square": "command",
    "option": "option",
    "alt": "option",
    "control": "chevron-up",
    "shift": "arrow-big-up",
    "shift.fill": "arrow-big-up",
    "capslock": "arrow-big-up-dash",
    "delete.left": "delete",
    "delete.left.fill": "delete",
    "delete.right": "delete",
    "return": "corner-down-left",
    "escape": "circle-x",
    "eject": "eject",
    "eject.fill": "eject",
    "eject.circle": "eject",
    "sidebar.leading": "panel-left-close",
    "sidebar.trailing": "panel-right-close",
    "sidebar.squares.left": "panel-left-open",
    "sidebar.squares.right": "panel-right-open",
    "rectangle.bottomthird.inset.filled": "panel-bottom",
    "rectangle.topthird.inset.filled": "panel-top",
    "dock.arrow.down.rectangle": "panel-bottom-close",
    "dock.arrow.up.rectangle": "panel-bottom-open",
    "macwindow.on.rectangle": "app-window-mac",
    "cursorarrow": "mouse-pointer",
    "cursorarrow.click": "mouse-pointer-click",
    "cursorarrow.rays": "mouse-pointer-2",
    "usb": "usb",
    "cable.coaxial": "cable",
    "hdmi": "hdmi-port",
    "ethernet": "ethernet-port",
    "server.rack.2": "server",
    "terminal.prompt": "square-terminal",
    "filemenu.and.cursorarrow": "square-menu",
    "menubar.dock.rectangle": "layout-panel-top",
    "character.textbox": "text-cursor-input",
    "text.redaction": "rectangle-ellipsis",
    "line.horizontal.3.decrease.circle": "list-filter",
    "arrow.up.down.circle": "arrow-up-down",
}

# ---------------------------------------------------------------------------
# Original EdenOS Harmony Icons (MPL-2.0)
# ---------------------------------------------------------------------------
EDEN_SYMBOL_SPECS: Dict[str, str] = {
    "eden.leaf": "eden-leaf",
    "apple.logo": "eden-leaf",  # Clean EdenOS brand replacement for legacy callers
}

EDEN_APP_ICONS = (
    "atlas",
    "beacon",
    "pulse",
    "settings",
    "terminal",
    "console",
    "disk-utility",
    "system-information",
    "installer",
    "eden-leaf",
)

EDEN_GENERIC_ICONS = (
    "folder",
    "document",
    "volume",
)

SYMBOL_ALIASES: Dict[str, str] = {
    "speaker.3.fill": "speaker.wave.3.fill",
    "speaker.2.fill": "speaker.wave.2.fill",
    "speaker.1.fill": "speaker.wave.1.fill",
    "battery.100percent": "battery.100",
    "battery.50percent": "battery.50",
    "battery.25percent": "battery.25",
    "magnifyingglass.fill": "magnifyingglass",
    "arrow.clockwise.circle": "arrow.clockwise",
    "doc.text.fill.viewfinder": "doc.text",
    "finder": "safari",
}


def fnv1a64(s: str) -> int:
    h = 0xCBF29CE484222325
    for b in s.encode("utf-8"):
        h ^= b
        h = (h * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def minify_svg(svg: str, is_duotone: bool = False, is_lucide: bool = False) -> bytes:
    # Remove XML comments and prolog
    svg = re.sub(r"<!--.*?-->", "", svg, flags=re.DOTALL)
    svg = re.sub(r"<\?xml[^>]*\?>", "", svg)
    # Collapse whitespace between tags and trim
    svg = re.sub(r">\s+<", "><", svg.strip())
    svg = re.sub(r"\s{2,}", " ", svg)
    if is_duotone:
        # Enable native PlutoSVG CSS variable palette resolution for duotone secondary layer:
        # replace opacity="0.2" with fill="var(--secondary, currentColor)" so runtime can tint
        # monochrome (0.25 alpha), hierarchical (0.35 alpha), or palette (exact 2nd color)!
        svg = re.sub(
            r'\bopacity="0\.2"',
            'fill="var(--secondary, currentColor)"',
            svg,
        )
    if is_lucide:
        # Ensure Lucide stroked icons use currentColor cleanly with slight optical inset
        svg = re.sub(r'viewBox="0 0 24 24"', 'viewBox="-2 -2 28 28"', svg)
        if 'stroke="currentColor"' not in svg:
            svg = svg.replace("<svg ", '<svg stroke="currentColor" ', 1)
    return svg.encode("utf-8")


def _sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def _fetch_verified_tarball(url: str, dest: Path, expected_sha256: str) -> Path:
    dest.parent.mkdir(parents=True, exist_ok=True)
    if dest.is_file():
        got = _sha256_file(dest)
        if got != expected_sha256:
            raise RuntimeError(
                f"SHA-256 mismatch for cached tarball {dest}: got {got}, expected {expected_sha256}"
            )
        return dest

    tmp = dest.parent / f".{dest.name}.tmp.{os.getpid()}"
    try:
        try:
            req = urllib.request.Request(url, headers={"User-Agent": "EdenOS-stage-system-symbols/2"})
            with urllib.request.urlopen(req, timeout=60) as resp, open(tmp, "wb") as out:
                shutil.copyfileobj(resp, out)
        except (urllib.error.URLError, OSError):
            subprocess.run(
                ["curl", "-fsSL", "--retry", "3", "-o", str(tmp), url],
                check=True,
            )
        got = _sha256_file(tmp)
        if got != expected_sha256:
            raise RuntimeError(
                f"SHA-256 mismatch downloading {url}: got {got}, expected {expected_sha256}"
            )
        os.replace(tmp, dest)
    except Exception:
        if tmp.exists():
            tmp.unlink(missing_ok=True)
        raise
    return dest


def _extract_tarball_atomic(tarball: Path, dest: Path) -> None:
    dest.parent.mkdir(parents=True, exist_ok=True)
    tmp_dir = dest.parent / f".{dest.name}.tmp.{os.getpid()}"
    if tmp_dir.exists():
        shutil.rmtree(tmp_dir)
    tmp_dir.mkdir(parents=True, exist_ok=True)
    try:
        with tarfile.open(tarball, "r:gz") as tf:
            tf.extractall(path=tmp_dir)
        if dest.exists():
            shutil.rmtree(tmp_dir)
        else:
            os.replace(tmp_dir, dest)
    except Exception:
        if tmp_dir.exists():
            shutil.rmtree(tmp_dir, ignore_errors=True)
        raise


def ensure_phosphor_dir(build_dir: Path) -> Path:
    dest = build_dir / "third_party" / "phosphor-core-2.1.1"
    assets = dest / "package" / "assets"
    if assets.is_dir():
        return assets
    tarball = _fetch_verified_tarball(
        PHOSPHOR_TARBALL_URL,
        build_dir / "third_party" / "tarballs" / PHOSPHOR_TARBALL_NAME,
        PHOSPHOR_TARBALL_SHA256,
    )
    _extract_tarball_atomic(tarball, dest)
    if not assets.is_dir():
        raise FileNotFoundError(f"Phosphor assets missing after extraction: {assets}")
    return assets


def ensure_lucide_dir(build_dir: Path) -> Path:
    dest = build_dir / "third_party" / "lucide-icons" / "lucide-static-1.91.0"
    icons = dest / "package" / "icons"
    if icons.is_dir():
        return icons
    tarball = _fetch_verified_tarball(
        LUCIDE_TARBALL_URL,
        build_dir / "third_party" / "tarballs" / LUCIDE_TARBALL_NAME,
        LUCIDE_TARBALL_SHA256,
    )
    _extract_tarball_atomic(tarball, dest)
    if not icons.is_dir():
        raise FileNotFoundError(f"Lucide icons missing after extraction: {icons}")
    return icons


def build_pack(root: Path, build_dir: Path) -> Tuple[bytes, dict, dict]:
    phosphor_assets = ensure_phosphor_dir(build_dir)
    lucide_icons = ensure_lucide_dir(build_dir)
    harmony_icons = root / "Resources" / "HarmonyIcons"

    # Collect unique pack entries: key -> raw minified svg bytes
    entries: Dict[str, bytes] = {}
    symbols_plist: Dict[str, dict] = {}

    # 1. Phosphor symbols (all 6 weights packed per unique phosphor icon)
    unique_phosphor: Set[str] = set()
    missing_phosphor: List[str] = []
    for sf_name, (p_icon, def_weight) in sorted(PHOSPHOR_SYMBOLS.items()):
        reg_path = phosphor_assets / "regular" / f"{p_icon}.svg"
        if not reg_path.is_file():
            missing_phosphor.append(f"{sf_name} -> {p_icon}")
            continue
        unique_phosphor.add(p_icon)
        symbols_plist[sf_name] = {
            "Source": "phosphor",
            "AssetID": p_icon,
            "DefaultWeight": def_weight,
        }

    if missing_phosphor:
        raise RuntimeError(
            f"Missing {len(missing_phosphor)} Phosphor icons: " + ", ".join(missing_phosphor[:15])
        )

    for p_icon in sorted(unique_phosphor):
        for w in PHOSPHOR_WEIGHTS:
            fname = f"{p_icon}.svg" if w == "regular" else f"{p_icon}-{w}.svg"
            p = phosphor_assets / w / fname
            if not p.is_file():
                raise FileNotFoundError(f"Missing Phosphor weight {w}: {p}")
            key = f"p:{p_icon}:{w}"
            entries[key] = minify_svg(p.read_text(encoding="utf-8"), is_duotone=(w == "duotone"))

    # 2. Lucide fallbacks
    unique_lucide: Set[str] = set()
    missing_lucide: List[str] = []
    for sf_name, l_icon in sorted(LUCIDE_FALLBACK_SYMBOLS.items()):
        lp = lucide_icons / f"{l_icon}.svg"
        if not lp.is_file():
            missing_lucide.append(f"{sf_name} -> {l_icon}")
            continue
        unique_lucide.add(l_icon)
        symbols_plist[sf_name] = {
            "Source": "lucide",
            "AssetID": l_icon,
            "DefaultWeight": "regular",
        }

    if missing_lucide:
        raise RuntimeError(
            f"Missing {len(missing_lucide)} Lucide icons: " + ", ".join(missing_lucide[:15])
        )

    for l_icon in sorted(unique_lucide):
        lp = lucide_icons / f"{l_icon}.svg"
        entries[f"l:{l_icon}"] = minify_svg(lp.read_text(encoding="utf-8"), is_lucide=True)

    # 3. EdenOS symbols + Modern/Classic app icons + generic icons
    for sf_name, e_icon in sorted(EDEN_SYMBOL_SPECS.items()):
        ep = harmony_icons / f"{e_icon}.svg"
        if not ep.is_file():
            raise FileNotFoundError(f"Missing Eden symbol SVG: {ep}")
        entries[f"e:{e_icon}"] = minify_svg(ep.read_text(encoding="utf-8"))
        symbols_plist[sf_name] = {
            "Source": "eden",
            "AssetID": e_icon,
            "DefaultWeight": "regular",
        }

    app_icons_plist: Dict[str, dict] = {}
    for app_id in EDEN_APP_ICONS:
        for style in ("modern", "classic"):
            ap = harmony_icons / style / f"{app_id}.svg"
            if not ap.is_file():
                raise FileNotFoundError(f"Missing Eden app icon SVG: {ap}")
            entries[f"app:{style}:{app_id}"] = minify_svg(ap.read_text(encoding="utf-8"))
        app_icons_plist[app_id] = {
            "Modern": f"app:modern:{app_id}",
            "Classic": f"app:classic:{app_id}",
        }

    for gen_id in EDEN_GENERIC_ICONS:
        gp = harmony_icons / f"{gen_id}.svg"
        if gp.is_file():
            entries[f"gen:{gen_id}"] = minify_svg(gp.read_text(encoding="utf-8"))

    # Compress all entries and build sorted binary HSYM archive
    # Index record (32 bytes):
    #   uint64_t hash, uint32_t name_off, uint32_t name_len,
    #   uint32_t data_off, uint32_t comp_size, uint32_t raw_size, uint32_t flags
    sorted_items = sorted(entries.items(), key=lambda kv: (fnv1a64(kv[0]), kv[0]))

    str_buf = bytearray()
    data_buf = bytearray()
    records = []

    raw_total = 0
    for key, raw_bytes in sorted_items:
        raw_total += len(raw_bytes)
        comp = zlib.compress(raw_bytes, level=9)
        h = fnv1a64(key)
        name_off = len(str_buf)
        kb = key.encode("utf-8")
        str_buf.extend(kb + b"\x00")
        data_off = len(data_buf)
        data_buf.extend(comp)
        records.append((h, name_off, len(kb), data_off, len(comp), len(raw_bytes), 1))

    header_size = 32
    index_size = len(records) * 32
    str_off = header_size + index_size
    data_base = str_off + len(str_buf)

    index_buf = bytearray()
    for h, name_off, name_len, data_off, comp_size, raw_size, flags in records:
        index_buf.extend(
            struct.pack(
                "<QIIIIII",
                h,
                name_off,
                name_len,
                data_base + data_off,
                comp_size,
                raw_size,
                flags,
            )
        )

    header = struct.pack(
        "<IIIIIIII",
        HSYM_MAGIC,
        HSYM_VERSION,
        len(records),
        header_size,
        str_off,
        len(str_buf),
        data_base,
        len(data_buf),
    )

    pack_bytes = header + bytes(index_buf) + bytes(str_buf) + bytes(data_buf)

    smap = {
        "Version": 2,
        "Format": "HarmonySymbols.pack",
        "Weights": list(PHOSPHOR_WEIGHTS),
        "Symbols": symbols_plist,
        "Aliases": SYMBOL_ALIASES,
        "HarmonyAppIcons": app_icons_plist,
    }
    stats = {
        "sf_symbols": len(symbols_plist),
        "aliases": len(SYMBOL_ALIASES),
        "phosphor_unique": len(unique_phosphor),
        "lucide_unique": len(unique_lucide),
        "eden_app_icons": len(EDEN_APP_ICONS),
        "pack_entries": len(records),
        "raw_bytes": raw_total,
        "pack_bytes": len(pack_bytes),
    }
    return pack_bytes, smap, stats


def stage_coreglyphs(sysroot: Path, pack_bytes: bytes, smap: dict, build_dir: Path) -> None:
    bundle = sysroot / "System/Library/CoreServices/CoreGlyphs.bundle"
    res = bundle / "Contents/Resources"
    # Clean legacy static PNG glyphs directory so sysroot stays lean
    legacy_glyphs = res / "glyphs"
    if legacy_glyphs.exists():
        shutil.rmtree(legacy_glyphs)
    res.mkdir(parents=True, exist_ok=True)

    info_plist = {
        "CFBundleDevelopmentRegion": "en",
        "CFBundleIdentifier": "com.apple.CoreGlyphs",
        "CFBundleName": "CoreGlyphs",
        "CFBundlePackageType": "BNDL",
        "CFBundleShortVersionString": "2.0",
        "CFBundleVersion": "2",
        "EdenHarmonySymbolPack": "HarmonySymbols.pack",
    }
    with open(bundle / "Contents/Info.plist", "wb") as f:
        plistlib.dump(info_plist, f, fmt=plistlib.FMT_XML)
    with open(res / "SymbolMap.plist", "wb") as f:
        plistlib.dump(smap, f, fmt=plistlib.FMT_BINARY)
    (res / "HarmonySymbols.pack").write_bytes(pack_bytes)

    # Preserve upstream MIT & ISC licenses in bundle
    p_lic = build_dir / "third_party/phosphor-core-2.1.1/package/LICENSE"
    l_lic = build_dir / "third_party/lucide-icons/lucide-static-1.91.0/package/LICENSE"
    if p_lic.is_file():
        shutil.copy2(p_lic, res / "LICENSE-Phosphor-MIT.txt")
    if l_lic.is_file():
        shutil.copy2(l_lic, res / "LICENSE-Lucide-ISC.txt")


def main() -> int:
    ap = argparse.ArgumentParser(description="Build & stage EdenOS HarmonySymbols.pack")
    ap.add_argument("--arch", choices=("arm64", "amd64", "both"), default="both")
    args = ap.parse_args()

    root = Path(__file__).resolve().parent.parent
    build_dir = Path(os.environ["EDEN_BUILD_DIR"]) if os.environ.get("EDEN_BUILD_DIR") else (root.parent / "build")

    pack_bytes, smap, stats = build_pack(root, build_dir)
    if stats["pack_bytes"] >= 1024 * 1024:
        raise RuntimeError(
            f"HarmonySymbols.pack exceeded 1 MB cap: {stats['pack_bytes']} bytes"
        )
    if stats["sf_symbols"] < 450:
        raise RuntimeError(
            f"Expected >= 450 mapped SF Symbols, got {stats['sf_symbols']}"
        )

    arches = ("arm64", "amd64") if args.arch == "both" else (args.arch,)
    for arch in arches:
        sysroot = build_dir / f"sysroot-{arch}"
        stage_coreglyphs(sysroot, pack_bytes, smap, build_dir)
        print(
            f"CoreGlyphs [{arch}]: staged HarmonySymbols.pack ({stats['pack_bytes']} bytes, "
            f"{stats['sf_symbols']} SF symbols, {stats['phosphor_unique']} Phosphor x 6 weights, "
            f"{stats['lucide_unique']} Lucide fallbacks, {stats['eden_app_icons']} Eden app icons x 2 styles, "
            f"{stats['pack_entries']} SVG entries)"
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())
