#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Compare SCENE pixel dumps from the AppKit window probe.

Usage: scene_diff.py HOST.txt TARGET.txt
Each SCENE block contains rows of 8-hex-digit pixels; PATH and DISP lines are
compared line by line. Exit status is 1 when any pixel, scene, path or display
line differs.
"""
import sys


def parse_scene_dump(path):
    scenes = {}
    current = None
    paths = []
    displays = []
    notes = []
    with open(path, encoding="utf-8", errors="replace") as handle:
        for raw in handle:
            line = raw.rstrip("\n")
            if line.startswith("SCENE "):
                current = line.split()[1]
                scenes[current] = []
            elif line.startswith("PATH "):
                paths.append(line)
            elif line.startswith("DISP ") or line.startswith("EXCEPTION"):
                displays.append(line)
            elif line.startswith("MISSING"):
                notes.append(line)
            elif current is not None and line:
                row = [int(line[i : i + 8], 16) for i in range(0, len(line), 8)]
                scenes[current].append(row)
    return scenes, paths, displays, notes


def channel_delta(a, b):
    return max(abs(((a >> shift) & 0xFF) - ((b >> shift) & 0xFF)) for shift in (0, 8, 16, 24))


def main(argv):
    if len(argv) != 3:
        sys.exit("usage: scene_diff.py HOST.txt TARGET.txt")
    host_scenes, host_paths, host_displays, host_notes = parse_scene_dump(argv[1])
    target_scenes, target_paths, target_displays, target_notes = parse_scene_dump(argv[2])
    differences = []
    path_diffs = []
    for left, right in zip(host_paths, target_paths):
        if left != right:
            path_diffs.append((left, right))
    if len(host_paths) != len(target_paths):
        path_diffs.append((f"lines host {len(host_paths)}", f"target {len(target_paths)}"))
    display_diffs = []
    for left, right in zip(host_displays, target_displays):
        if left != right:
            display_diffs.append((left, right))
    if len(host_displays) != len(target_displays):
        display_diffs.append(
            (f"lines host {len(host_displays)}", f"target {len(target_displays)}")
        )
    print(f"path lines identical: {len(host_paths) - len(path_diffs)} of {len(host_paths)}")
    if host_displays or target_displays:
        print(
            f"display lines identical: {len(host_displays) - len(display_diffs)} of "
            f"{len(host_displays)}"
        )
    for left, right in (path_diffs + display_diffs)[:60]:
        print(f"  host   {left.strip()}")
        print(f"  target {right.strip()}")
    identical_scenes = 0
    bad_scenes = 0
    for name in sorted(host_scenes):
        total_pixels = sum(len(row) for row in host_scenes[name])
        if name not in target_scenes:
            print(f"{name}: missing in target")
            bad_scenes += 1
            continue
        differing = 0
        peak = 0
        first = None
        for y, (host_row, target_row) in enumerate(
            zip(host_scenes[name], target_scenes[name])
        ):
            for x, (host_px, target_px) in enumerate(zip(host_row, target_row)):
                if host_px != target_px:
                    differing += 1
                    peak = max(peak, channel_delta(host_px, target_px))
                    if first is None:
                        first = (x, y, f"{host_px:08x}", f"{target_px:08x}")
        detail = (
            f" first at ({first[0]},{first[1]}) host {first[2]} target {first[3]}"
            if first is not None
            else ""
        )
        print(
            f"{name:<16} {differing:5d} of {total_pixels} pixels differ, "
            f"max channel delta {peak:3d}{detail}"
        )
        if differing == 0:
            identical_scenes += 1
        else:
            bad_scenes += 1
    for name in sorted(set(target_scenes) - set(host_scenes)):
        print(f"{name}: unexpected in target")
        bad_scenes += 1
    for prefix, label, host_list, target_list in (
        ("!", "host", host_notes, target_notes),
    ):
        for note in host_list:
            print(f"{prefix} {label}: {note}")
    print(f"scenes identical: {identical_scenes} of {len(host_scenes)}")
    if host_notes or target_notes:
        print("notes differ" if host_notes != target_notes else "notes identical")
    failed = bool(path_diffs or display_diffs or bad_scenes or host_notes != target_notes)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
