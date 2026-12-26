#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Contributor name: Siddharth Upadhyay
Contributor email: siddharthu333@gmail.com
Year: 2026

Validate cost-window-drag@2x evidence from at least three full gate logs.
Requires both minimum frames (>=110 for 120 moves) and pixels/frame <= 2.3M.
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

MIN_FRAMES = 110
MAX_PIXELS_PER_FRAME = 2_300_000
PATTERN = re.compile(
    r"CHECK cost-window-drag@2x: (\w+) moves=(\d+) frames=(\d+) "
    r"pixels_per_frame=(\d+) full_repaints=(\d+)"
)


def main(paths: list[str]) -> int:
    if len(paths) < 3:
        print("need at least three gate logs", file=sys.stderr)
        return 2
    failures = 0
    for index, raw in enumerate(paths, 1):
        path = Path(raw)
        if not path.is_file():
            print(f"missing log: {path}", file=sys.stderr)
            return 2
        match = None
        for line in path.read_text(errors="replace").splitlines():
            found = PATTERN.search(line)
            if found:
                match = found
        if not match:
            print(f"missing cost-window-drag@2x check in {path}", file=sys.stderr)
            failures += 1
            continue
        status, moves, frames, pixels, full = match.groups()
        frames_i, pixels_i, full_i = int(frames), int(pixels), int(full)
        ok = (
            status == "PASS"
            and frames_i >= MIN_FRAMES
            and pixels_i <= MAX_PIXELS_PER_FRAME
            and full_i == 0
        )
        failures += not ok
        print(
            f"EVIDENCE cost-window-drag@2x run={index} moves={moves} frames={frames_i} "
            f"min_frames={MIN_FRAMES} pixels_per_frame={pixels_i} "
            f"max_pixels_per_frame={MAX_PIXELS_PER_FRAME} full_repaints={full_i} "
            f"{'PASS' if ok else 'FAIL'} log={path}"
        )
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
