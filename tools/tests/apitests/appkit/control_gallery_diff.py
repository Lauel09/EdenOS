#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Compare control-gallery scene dumps from the macOS host and EdenOS guest.

Usage: control_gallery_diff.py HOST.txt TARGET.txt [--max-worst-channel N]

METRIC lines must match within --metric-tolerance (default 0, exact); REGION
lines report per-control differences and the SCENE pixel grid is compared per
RGBA channel. Pixel differences are printed for every region (worst channel,
differing pixels, mean delta) and fail when --max-worst-channel is exceeded or
when a region exceeds its line in --region-limits FILE
(name diff-pixels mean-delta worst-channel-delta).
"""
import argparse
import sys


def parse_dump(path):
    metrics = {}
    regions = {}
    scene = None
    with open(path, encoding="utf-8", errors="replace") as handle:
        for raw in handle:
            line = raw.rstrip("\n")
            if line.startswith("METRIC "):
                parts = line.split()
                if len(parts) >= 3:
                    metrics[parts[1]] = parts[2]
            elif line.startswith("REGION "):
                parts = line.split()
                if len(parts) == 6:
                    regions[parts[1]] = tuple(int(v) for v in parts[2:6])
            elif line.startswith("SCENE "):
                parts = line.split()
                if len(parts) >= 4:
                    width, height = int(parts[2]), int(parts[3])
                    scene = {"name": parts[1], "width": width, "height": height, "rows": [None] * height}
            elif line.startswith("ROW ") and scene is not None:
                parts = line.split()
                y = int(parts[1])
                row = [None] * scene["width"]
                for token in parts[2:]:
                    x_s, count_s, pixel_s = token.split(":")
                    x = int(x_s)
                    count = int(count_s)
                    pixel = int(pixel_s, 16)
                    for offset in range(count):
                        if 0 <= x + offset < len(row):
                            row[x + offset] = pixel
                if 0 <= y < len(scene["rows"]):
                    scene["rows"][y] = row
    return metrics, regions, scene


def unpack(pixel):
    return ((pixel >> 24) & 255, (pixel >> 16) & 255, (pixel >> 8) & 255, pixel & 255)


def compare_pixels(host_scene, target_scene):
    width = host_scene["width"]
    height = host_scene["height"]
    total = width * height
    differing = 0
    first = None
    channel_max = [0, 0, 0, 0]
    channel_sum = [0, 0, 0, 0]
    diff_map = bytearray(total)
    for y in range(height):
        host_row = host_scene["rows"][y]
        target_row = target_scene["rows"][y]
        if host_row is None or target_row is None:
            continue
        for x in range(width):
            hp = host_row[x]
            tp = target_row[x]
            if hp is None or tp is None:
                continue
            if hp != tp:
                differing += 1
                diff_map[y * width + x] = 1
                if first is None:
                    first = (x, y, hp, tp)
            hc = unpack(hp)
            tc = unpack(tp)
            for c in range(4):
                delta = abs(hc[c] - tc[c])
                if delta > channel_max[c]:
                    channel_max[c] = delta
                channel_sum[c] += delta
    mean_channels = [value / max(1, total) for value in channel_sum]
    worst_channel = max(range(4), key=lambda idx: channel_max[idx])
    return {
        "total": total,
        "differing": differing,
        "first": first,
        "channel_max": channel_max,
        "mean_channels": mean_channels,
        "worst_channel": worst_channel,
        "diff_map": diff_map,
    }


def region_stats(region, width, height, diff_map, host_scene, target_scene):
    x0, y0, rw, rh = region
    x0 = max(0, min(width, x0))
    y0 = max(0, min(height, y0))
    x1 = max(x0, min(width, x0 + rw))
    y1 = max(y0, min(height, y0 + rh))
    count = 0
    total = 0
    peak = 0
    peak_channel = 0
    channel_sum = 0
    for y in range(y0, y1):
        host_row = host_scene["rows"][y]
        target_row = target_scene["rows"][y]
        if host_row is None or target_row is None:
            continue
        for x in range(x0, x1):
            total += 1
            hp = host_row[x]
            tp = target_row[x]
            if hp is None or tp is None:
                continue
            if diff_map[y * width + x]:
                count += 1
            hc = unpack(hp)
            tc = unpack(tp)
            for c in range(4):
                delta = abs(hc[c] - tc[c])
                channel_sum += delta
                if delta > peak:
                    peak = delta
                    peak_channel = c
    mean = channel_sum / max(1, total * 4)
    return count, total, peak, peak_channel, mean


def main(argv):
    parser = argparse.ArgumentParser()
    parser.add_argument("host")
    parser.add_argument("target")
    parser.add_argument("--max-worst-channel", type=int, default=None)
    parser.add_argument("--max-diff-pixels", type=int, default=None)
    parser.add_argument("--metric-tolerance", type=float, default=0.0)
    parser.add_argument("--region-limits", default=None)
    args = parser.parse_args(argv)
    region_limits = {}
    if args.region_limits:
        with open(args.region_limits, encoding="utf-8") as limits_file:
            for raw in limits_file:
                line = raw.strip()
                if not line or line.startswith("#"):
                    continue
                parts = line.split()
                if len(parts) != 4:
                    sys.exit(f"bad region limit line: {line}")
                region_limits[parts[0]] = (int(parts[1]), float(parts[2]), int(parts[3]))

    host_metrics, host_regions, host_scene = parse_dump(args.host)
    target_metrics, target_regions, target_scene = parse_dump(args.target)

    failures = 0
    metric_names = sorted(set(host_metrics) | set(target_metrics))
    for name in metric_names:
        hv = host_metrics.get(name)
        tv = target_metrics.get(name)
        if hv == tv:
            print(f"METRIC {name}: {hv}")
            continue
        hn = tn = None
        try:
            hn, tn = float(hv), float(tv)
        except (TypeError, ValueError):
            pass
        if hn is not None and tn is not None and abs(hn - tn) <= args.metric_tolerance:
            print(f"METRIC {name}: host={hv} target={tv} delta={abs(hn - tn):.3f}")
        else:
            print(f"METRIC DIFF {name}: host={hv} target={tv}")
            failures += 1

    if host_scene is None or target_scene is None:
        print("SCENE missing")
        return 1
    if (host_scene["width"], host_scene["height"]) != (target_scene["width"], target_scene["height"]):
        print(
            "SCENE SIZE DIFF host=%dx%d target=%dx%d"
            % (host_scene["width"], host_scene["height"], target_scene["width"], target_scene["height"])
        )
        return 1

    result = compare_pixels(host_scene, target_scene)
    names = ("R", "G", "B", "A")
    worst = result["worst_channel"]
    print(
        "SCENE gallery %d of %d pixels differ; worst channel %s max %d; channel max R=%d G=%d B=%d A=%d; mean R=%.3f G=%.3f B=%.3f A=%.3f"
        % (
            result["differing"],
            result["total"],
            names[worst],
            result["channel_max"][worst],
            result["channel_max"][0],
            result["channel_max"][1],
            result["channel_max"][2],
            result["channel_max"][3],
            result["mean_channels"][0],
            result["mean_channels"][1],
            result["mean_channels"][2],
            result["mean_channels"][3],
        )
    )
    if result["first"] is not None:
        x, y, hp, tp = result["first"]
        print(f"SCENE first at ({x},{y}) host {hp:08x} target {tp:08x}")

    width = host_scene["width"]
    height = host_scene["height"]
    region_names = sorted(set(host_regions) | set(target_regions))
    if host_regions != target_regions:
        print("REGION MAP DIFF")
        failures += 1
    rows = []
    stats_by_name = {}
    for name in region_names:
        region = host_regions.get(name)
        if region is None:
            continue
        count, total, peak, peak_channel, mean = region_stats(
            region, width, height, result["diff_map"], host_scene, target_scene
        )
        rows.append((count, peak, mean, name, total, peak_channel))
        stats_by_name[name] = (count, total, peak, peak_channel, mean)
    for count, peak, mean, name, total, peak_channel in sorted(rows, reverse=True):
        suffix = ""
        if name in region_limits:
            max_count, max_mean, max_peak = region_limits[name]
            suffix = f" [limit diff<={max_count} mean<={max_mean:.3f} worst<={max_peak}]"
            if count > max_count:
                suffix += f" FAIL diff>{max_count}"
                failures += 1
            if mean > max_mean:
                suffix += f" FAIL mean>{max_mean:.3f}"
                failures += 1
            if peak > max_peak:
                suffix += f" FAIL worst>{max_peak}"
                failures += 1
        print(
            f"REGION {name:<14} {count:5d} of {total} pixels differ, worst {names[peak_channel]}={peak:3d}, mean={mean:.3f}{suffix}"
        )
    for name in sorted(region_limits):
        if name not in stats_by_name:
            print(f"REGION LIMIT FAIL {name}: region missing")
            failures += 1

    if args.max_worst_channel is not None and result["channel_max"][worst] > args.max_worst_channel:
        print(
            f"FAIL: worst channel {names[worst]} delta {result['channel_max'][worst]} exceeds {args.max_worst_channel}"
        )
        failures += 1
    if args.max_diff_pixels is not None and result["differing"] > args.max_diff_pixels:
        print(f"FAIL: differing pixels {result['differing']} exceeds {args.max_diff_pixels}")
        failures += 1
    print(f"CONTROL-GALLERY-DIFF FAILS={failures}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
