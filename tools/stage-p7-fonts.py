#!/usr/bin/env python3
"""
Stage open-license P7 system fallback fonts into both arm64 and amd64 sysroots:
  - DejaVuSans.ttf / DejaVuSans-Bold.ttf (Bitstream Vera / Arev open license)
  - EdenColorEmoji.ttf (MIT / CC0 open-license OpenType COLR v0 + CPAL v0 vector color emoji)

Usage:
  python3 tools/stage-p7-fonts.py
"""
import math
import os
import shutil
import struct
import sys

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD_ROOT = os.path.normpath(os.path.join(REPO_ROOT, "..", "build"))
SYSROOTS = [
    os.path.join(BUILD_ROOT, "sysroot-arm64", "System", "Library", "Fonts"),
    os.path.join(BUILD_ROOT, "sysroot-amd64", "System", "Library", "Fonts"),
]
DEJAVU_SRC_DIR = os.path.normpath(
    os.path.join(
        REPO_ROOT,
        "..",
        "raven-planner",
        "plugins-dist",
        "ppt-engine",
        "raven_ppt",
        "services",
        "assets",
        "fonts",
    )
)


# ---------------------------------------------------------------------------
# Minimal, standards-compliant TrueType + COLR v0 / CPAL v0 builder
# ---------------------------------------------------------------------------
UPEM = 1000
ASCENT = 880
DESCENT = -120


def _rect_contour(x0, y0, x1, y1):
    # Clockwise winding for TrueType filled contour
    return [(x0, y0, 1), (x0, y1, 1), (x1, y1, 1), (x1, y0, 1)]


def _circle_contour(cx, cy, r, steps=16):
    pts = []
    for i in range(steps):
        ang = -2.0 * math.pi * i / steps  # clockwise
        pts.append((int(round(cx + r * math.cos(ang))), int(round(cy + r * math.sin(ang))), 1))
    return pts


def _star_contour(cx, cy, r_out, r_in, points=5):
    pts = []
    for i in range(points * 2):
        ang = math.pi / 2.0 - math.pi * i / points  # clockwise from top
        r = r_out if (i % 2 == 0) else r_in
        pts.append((int(round(cx + r * math.cos(ang))), int(round(cy + r * math.sin(ang))), 1))
    return pts


def _diamond_contour(cx, cy, rx, ry):
    return [(cx, cy + ry, 1), (cx + rx, cy, 1), (cx, cy - ry, 1), (cx - rx, cy, 1)]


def _triangle_contour(x0, y0, x1, y1, x2, y2):
    return [(x0, y0, 1), (x1, y1, 1), (x2, y2, 1)]


def _heart_contour(cx, cy, s):
    # Simple bold stylized heart polygon (clockwise)
    raw = [
        (0.0, -0.85),
        (-0.85, 0.05),
        (-0.85, 0.55),
        (-0.45, 0.85),
        (0.0, 0.45),
        (0.45, 0.85),
        (0.85, 0.55),
        (0.85, 0.05),
    ]
    return [(int(round(cx + x * s)), int(round(cy + y * s)), 1) for x, y in raw]


def _encode_simple_glyph(contours):
    """Encode list of contours (each a list of (x, y, on_curve)) into a TrueType glyf entry."""
    if not contours:
        return b"", (0, 0, 0, 0)
    all_pts = [p for c in contours for p in c]
    xs = [p[0] for p in all_pts]
    ys = [p[1] for p in all_pts]
    xmin, ymin, xmax, ymax = min(xs), min(ys), max(xs), max(ys)

    end_pts = []
    idx = -1
    for c in contours:
        idx += len(c)
        end_pts.append(idx)

    out = bytearray()
    out += struct.pack(">hhhhh", len(contours), xmin, ymin, xmax, ymax)
    for ep in end_pts:
        out += struct.pack(">H", ep)
    out += struct.pack(">H", 0)  # instructionLength = 0

    flags = bytearray()
    dx_bytes = bytearray()
    dy_bytes = bytearray()
    px, py = 0, 0
    for x, y, on_curve in all_pts:
        dx = x - px
        dy = y - py
        px, py = x, y
        f = 1 if on_curve else 0
        if dx == 0:
            f |= 0x10
        elif -255 <= dx <= 255:
            f |= 0x02 | (0x10 if dx > 0 else 0)
            dx_bytes.append(abs(dx))
        else:
            dx_bytes += struct.pack(">h", dx)
        if dy == 0:
            f |= 0x20
        elif -255 <= dy <= 255:
            f |= 0x04 | (0x20 if dy > 0 else 0)
            dy_bytes.append(abs(dy))
        else:
            dy_bytes += struct.pack(">h", dy)
        flags.append(f)

    out += flags + dx_bytes + dy_bytes
    while len(out) % 4 != 0:
        out.append(0)
    return bytes(out), (xmin, ymin, xmax, ymax)


def _pad4(b):
    rem = len(b) % 4
    return b + (b"\x00" * (4 - rem)) if rem else b


def _checksum(b):
    b = _pad4(b)
    vals = struct.unpack(f">{len(b)//4}I", b)
    return sum(vals) & 0xFFFFFFFF


def build_eden_color_emoji_ttf(out_path):
    # CPAL palette (B, G, R, A)
    palette = [
        (0x33, 0xCC, 0xFF, 0xFF),  # 0: Emoji Yellow (#FFCC33)
        (0x28, 0x22, 0x22, 0xFF),  # 1: Dark Charcoal (#222228)
        (0xFF, 0xFF, 0xFF, 0xFF),  # 2: White (#FFFFFF)
        (0x3B, 0x2E, 0xE8, 0xFF),  # 3: Coral Red (#E82E3B)
        (0x1E, 0x7A, 0xFF, 0xFF),  # 4: Flame Orange (#FF7A1E)
        (0x52, 0xC4, 0x28, 0xFF),  # 5: Emerald Green (#28C452)
        (0xF5, 0x8A, 0x28, 0xFF),  # 6: Sky Blue (#288AF5)
        (0xC8, 0x4E, 0x9C, 0xFF),  # 7: Violet Purple (#9C4EC8)
        (0xA8, 0xA2, 0x98, 0xFF),  # 8: Steel Silver (#98A2A8)
        (0x30, 0x68, 0x98, 0xFF),  # 9: Warm Brown (#986830)
        (0x90, 0xE6, 0xFF, 0xFF),  # 10: Light Gold (#FFE690)
        (0xE8, 0x92, 0x38, 0xFF),  # 11: Deep Blue (#3892E8)
    ]

    # Glyph list: each item is (contours, advance_width)
    glyphs = []

    def add_glyph(contours, adv=1000):
        gid = len(glyphs)
        glyphs.append((contours, adv))
        return gid

    # GID 0: .notdef
    add_glyph([_rect_contour(100, 0, 900, 800)], 1000)

    # Reusable layer shapes for COLR v0
    g_face_bg = add_glyph([_circle_contour(500, 420, 380, 20)])
    g_face_eyes = add_glyph([_circle_contour(365, 500, 46, 12), _circle_contour(635, 500, 46, 12)])
    g_face_smile = add_glyph([_rect_contour(340, 250, 660, 315)])
    g_face_grin = add_glyph([_rect_contour(320, 220, 680, 335)])
    g_face_blush = add_glyph([_circle_contour(260, 390, 52, 12), _circle_contour(740, 390, 52, 12)])
    g_face_shades = add_glyph([_rect_contour(240, 455, 470, 560), _rect_contour(530, 455, 760, 560), _rect_contour(465, 515, 535, 545)])
    g_face_tear = add_glyph([_circle_contour(700, 370, 52, 12)])

    g_heart_big = add_glyph([_heart_contour(500, 420, 420)])
    g_heart_hi = add_glyph([_circle_contour(360, 540, 75, 12)])

    g_star_big = add_glyph([_star_contour(500, 430, 410, 175, 5)])
    g_star_core = add_glyph([_star_contour(500, 430, 210, 95, 5)])

    g_flame_outer = add_glyph([_diamond_contour(500, 430, 310, 420)])
    g_flame_inner = add_glyph([_diamond_contour(500, 340, 170, 250)])

    g_rocket_body = add_glyph([_diamond_contour(500, 480, 220, 380)])
    g_rocket_fins = add_glyph([
        _triangle_contour(280, 200, 360, 380, 190, 160),
        _triangle_contour(720, 200, 810, 160, 640, 380),
    ])
    g_rocket_window = add_glyph([_circle_contour(500, 540, 85, 14)])
    g_rocket_exhaust = add_glyph([_triangle_contour(420, 140, 580, 140, 500, -40)])

    g_party_cone = add_glyph([_triangle_contour(160, 100, 360, 560, 620, 300)])
    g_party_bits = add_glyph([
        _circle_contour(620, 680, 60, 12),
        _circle_contour(780, 540, 55, 12),
        _circle_contour(470, 730, 50, 12),
    ])
    g_party_ribbon = add_glyph([_rect_contour(520, 520, 780, 600)])

    g_folder_back = add_glyph([_rect_contour(110, 140, 890, 720), _rect_contour(110, 680, 440, 800)])
    g_folder_front = add_glyph([_rect_contour(110, 140, 890, 610)])

    g_gear_outer = add_glyph([_star_contour(500, 420, 390, 290, 8)])
    g_gear_inner = add_glyph([_circle_contour(500, 420, 145, 16)])

    g_screen_frame = add_glyph([_rect_contour(110, 230, 890, 770), _rect_contour(420, 110, 580, 230), _rect_contour(310, 80, 690, 130)])
    g_screen_glass = add_glyph([_rect_contour(165, 290, 835, 715)])

    g_badge_sq = add_glyph([_rect_contour(120, 80, 880, 780)])
    g_check_mark = add_glyph([_rect_contour(260, 360, 460, 440), _rect_contour(410, 290, 740, 610)])
    g_cross_mark = add_glyph([_rect_contour(270, 390, 730, 470), _rect_contour(460, 200, 540, 660)])

    g_warn_tri = add_glyph([_triangle_contour(500, 810, 880, 100, 120, 100)])
    g_excl = add_glyph([_rect_contour(460, 340, 540, 620), _rect_contour(460, 190, 540, 270)])

    g_thumb = add_glyph([_rect_contour(220, 180, 740, 520), _rect_contour(430, 500, 580, 780)])
    g_cuff = add_glyph([_rect_contour(130, 170, 250, 520)])

    g_globe = add_glyph([_circle_contour(500, 420, 380, 20)])
    g_globe_land = add_glyph([_rect_contour(280, 430, 520, 650), _rect_contour(520, 200, 740, 460)])

    g_sun_rays = add_glyph([_star_contour(500, 420, 410, 260, 8)])
    g_sun_core = add_glyph([_circle_contour(500, 420, 240, 18)])

    # Map Unicode codepoint -> list of (layer_gid, palette_index)
    emoji_specs = {
        # Smileys
        0x1F600: [(g_face_bg, 0), (g_face_eyes, 1), (g_face_grin, 2)],      # 😀
        0x1F601: [(g_face_bg, 0), (g_face_eyes, 1), (g_face_grin, 2)],      # 😁
        0x1F602: [(g_face_bg, 0), (g_face_eyes, 1), (g_face_grin, 2), (g_face_tear, 6)],  # 😂
        0x1F603: [(g_face_bg, 0), (g_face_eyes, 1), (g_face_grin, 1)],      # 😃
        0x1F604: [(g_face_bg, 0), (g_face_eyes, 1), (g_face_grin, 2)],      # 😄
        0x1F609: [(g_face_bg, 0), (g_face_eyes, 1), (g_face_smile, 1)],     # 😉
        0x1F60A: [(g_face_bg, 0), (g_face_blush, 3), (g_face_eyes, 1), (g_face_smile, 1)],  # 😊
        0x1F60D: [(g_face_bg, 0), (g_face_blush, 3), (g_face_smile, 1)],    # 😍
        0x1F60E: [(g_face_bg, 0), (g_face_shades, 1), (g_face_smile, 1)],   # 😎
        0x1F642: [(g_face_bg, 0), (g_face_eyes, 1), (g_face_smile, 1)],     # 🙂
        0x1F929: [(g_face_bg, 0), (g_star_core, 3), (g_face_grin, 2)],      # 🤩
        0x1F973: [(g_face_bg, 0), (g_party_bits, 7), (g_face_eyes, 1)],     # 🥳
        # Hearts
        0x2764:  [(g_heart_big, 3), (g_heart_hi, 2)],                       # ❤
        0x1F9E1: [(g_heart_big, 4), (g_heart_hi, 10)],                      # 🧡
        0x1F49B: [(g_heart_big, 0), (g_heart_hi, 2)],                       # 💛
        0x1F49A: [(g_heart_big, 5), (g_heart_hi, 2)],                       # 💚
        0x1F499: [(g_heart_big, 6), (g_heart_hi, 2)],                       # 💙
        0x1F49C: [(g_heart_big, 7), (g_heart_hi, 2)],                       # 💜
        # Celebration / Fire / Stars / Tech / Objects
        0x1F680: [(g_rocket_exhaust, 4), (g_rocket_fins, 3), (g_rocket_body, 2), (g_rocket_window, 6)],  # 🚀
        0x1F389: [(g_party_cone, 0), (g_party_ribbon, 3), (g_party_bits, 6)],  # 🎉
        0x1F525: [(g_flame_outer, 4), (g_flame_inner, 0)],                  # 🔥
        0x2728:  [(g_star_big, 0), (g_star_core, 10)],                      # ✨
        0x2B50:  [(g_star_big, 0), (g_star_core, 10)],                      # ⭐
        0x1F31F: [(g_star_big, 0), (g_star_core, 2)],                       # 🌟
        0x1F44D: [(g_thumb, 0), (g_cuff, 6)],                               # 👍
        0x1F4C1: [(g_folder_back, 4), (g_folder_front, 0)],                 # 📁
        0x1F4C2: [(g_folder_back, 4), (g_folder_front, 10)],                # 📂
        0x2699:  [(g_gear_outer, 8), (g_gear_inner, 1)],                    # ⚙
        0x1F5A5: [(g_screen_frame, 8), (g_screen_glass, 6)],                # 🖥
        0x1F4BB: [(g_screen_frame, 8), (g_screen_glass, 11)],               # 💻
        0x2705:  [(g_badge_sq, 5), (g_check_mark, 2)],                      # ✅
        0x274C:  [(g_badge_sq, 3), (g_cross_mark, 2)],                      # ❌
        0x26A0:  [(g_warn_tri, 0), (g_excl, 1)],                            # ⚠
        0x2139:  [(g_badge_sq, 6), (g_excl, 2)],                            # ℹ
        0x1F30D: [(g_globe, 6), (g_globe_land, 5)],                         # 🌍
        0x1F30E: [(g_globe, 6), (g_globe_land, 5)],                         # 🌎
        0x1F30F: [(g_globe, 6), (g_globe_land, 5)],                         # 🌏
        0x2600:  [(g_sun_rays, 4), (g_sun_core, 0)],                        # ☀
        0x1F34E: [(g_face_bg, 3), (g_heart_hi, 5)],                         # 🍎
    }

    # Base glyphs for each emoji (fallback monochrome outline + COLR base glyph ID)
    cmap_map = {}
    colr_base_records = []  # (base_gid, first_layer_idx, num_layers)
    colr_layer_records = []  # (layer_gid, palette_idx)

    for cp in sorted(emoji_specs.keys()):
        layers = emoji_specs[cp]
        # Give each base glyph the silhouette of its first layer so non-color renderers still see a shape
        base_contours = glyphs[layers[0][0]][0]
        base_gid = add_glyph(base_contours, 1000)
        cmap_map[cp] = base_gid
        first_idx = len(colr_layer_records)
        for lgid, pidx in layers:
            colr_layer_records.append((lgid, pidx))
        colr_base_records.append((base_gid, first_idx, len(layers)))

    # Sort COLR base records by base_gid (required by OpenType spec)
    colr_base_records.sort(key=lambda r: r[0])

    # Build glyf + loca (format 1: 32-bit offsets)
    glyf_buf = bytearray()
    loca_offsets = []
    bboxes = []
    for contours, adv in glyphs:
        loca_offsets.append(len(glyf_buf))
        gbytes, bbox = _encode_simple_glyph(contours)
        glyf_buf += gbytes
        bboxes.append(bbox)
    loca_offsets.append(len(glyf_buf))
    loca_data = struct.pack(f">{len(loca_offsets)}I", *loca_offsets)
    glyf_data = bytes(glyf_buf)

    # hmtx
    hmtx_buf = bytearray()
    for (_, adv), bbox in zip(glyphs, bboxes):
        hmtx_buf += struct.pack(">Hh", adv, bbox[0])
    hmtx_data = bytes(hmtx_buf)

    # maxp v1.0
    max_pts = max((sum(len(c) for c in g[0]) for g in glyphs), default=4)
    max_contours = max((len(g[0]) for g in glyphs), default=1)
    maxp_data = struct.pack(
        ">IHHHHHHHHHHHHHH",
        0x00010000, len(glyphs), max_pts, max_contours,
        0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0
    )

    # hhea
    hhea_data = struct.pack(
        ">IhhhHhhhhhhhhhhhhH",
        0x00010000, ASCENT, DESCENT, 0, 1000,
        0, 0, 1000, 1, 0, 0, 0, 0, 0, 0, 0, 0, len(glyphs)
    )

    # head (checksumAdjustment patched later)
    head_data = bytearray(struct.pack(
        ">II II HH QQ hhhh HH hhh",
        0x00010000, 0x00010000,
        0, 0x5F0F3CF5,
        0x000B, UPEM,
        0, 0,
        0, DESCENT, 1000, ASCENT,
        0, 8, 2, 1, 0
    ))

    # OS/2 v4
    os2_data = struct.pack(
        ">HhHHHhhhhhhhhhhh10sIIII4sHHHhhhHHIIhhHHH",
        4, 1000, 400, 5, 0,
        650, 600, 0, 75, 650, 600, 0, 350, 50, 300, 0,
        b"\x00" * 10,
        0, 0, 0, 0,
        b"EDEN",
        0x0040, 0x0020, 0xFFFF,
        ASCENT, DESCENT, 0, ASCENT, -DESCENT,
        0, 0, 500, 720, 0, 0x0020, 1
    )

    # post v3.0
    post_data = struct.pack(">IihhIIIII", 0x00030000, 0, -100, 50, 0, 0, 0, 0, 0)

    # name table
    names = [
        (1, "Eden Color Emoji"),
        (2, "Regular"),
        (3, "Eden Color Emoji Regular 1.0"),
        (4, "Eden Color Emoji"),
        (5, "Version 1.0"),
        (6, "EdenColorEmoji"),
        (13, "MIT / CC0 Open License"),
    ]
    name_records = []
    str_storage = bytearray()
    for nid, text in names:
        enc = text.encode("utf-16-be")
        name_records.append((3, 1, 0x0409, nid, len(enc), len(str_storage)))
        str_storage += enc
    name_header = struct.pack(">HHH", 0, len(name_records), 6 + 12 * len(name_records))
    name_recs_bytes = b"".join(struct.pack(">HHHHHH", *r) for r in name_records)
    name_data = name_header + name_recs_bytes + bytes(str_storage)

    # cmap: format 12 (Platform 3, Encoding 10: Unicode full repertoire, handles both BMP and SMP!)
    groups = []
    for cp in sorted(cmap_map.keys()):
        gid = cmap_map[cp]
        if groups and cp == groups[-1][1] + 1 and gid == groups[-1][2] + (cp - groups[-1][0]):
            groups[-1] = (groups[-1][0], cp, groups[-1][2])
        else:
            groups.append((cp, cp, gid))
    fmt12 = bytearray(struct.pack(">HHIII", 12, 0, 16 + 12 * len(groups), 0, len(groups)))
    for s, e, g in groups:
        fmt12 += struct.pack(">III", s, e, g)
    cmap_data = struct.pack(">HH", 0, 1) + struct.pack(">HHI", 3, 10, 12) + bytes(fmt12)

    # CPAL v0: version(H), numPaletteEntries(H), numPalettes(H), numColorRecords(H),
    # colorRecordsArrayOffset(I), colorRecordIndices[1](H)
    cpal_data = struct.pack(">HHHHIH", 0, len(palette), 1, len(palette), 14, 0)
    for b, g, r, a in palette:
        cpal_data += struct.pack(">BBBB", b, g, r, a)

    # COLR v0: version(H=0), numBaseGlyphRecords(H), baseGlyphRecordsOffset(I),
    #          layerRecordsOffset(I), numLayerRecords(H)
    base_off = 14
    layer_off = base_off + 6 * len(colr_base_records)
    colr_buf = bytearray(struct.pack(">HHIIH", 0, len(colr_base_records), base_off, layer_off, len(colr_layer_records)))
    for bgid, first_l, num_l in colr_base_records:
        colr_buf += struct.pack(">HHH", bgid, first_l, num_l)
    for lgid, pidx in colr_layer_records:
        colr_buf += struct.pack(">HH", lgid, pidx)
    colr_data = bytes(colr_buf)

    tables = {
        "COLR": colr_data,
        "CPAL": cpal_data,
        "OS/2": os2_data,
        "cmap": cmap_data,
        "glyf": glyf_data,
        "head": bytes(head_data),
        "hhea": hhea_data,
        "hmtx": hmtx_data,
        "loca": loca_data,
        "maxp": maxp_data,
        "name": name_data,
        "post": post_data,
    }

    tags = sorted(tables.keys())
    nt = len(tags)
    entry_sel = int(math.floor(math.log2(nt)))
    search_range = (1 << entry_sel) * 16
    range_shift = nt * 16 - search_range

    offset = 12 + nt * 16
    directory = bytearray()
    body = bytearray()
    head_offset = 0
    for tag in tags:
        raw = tables[tag]
        if tag == "head":
            head_offset = offset
        cs = _checksum(raw)
        directory += struct.pack(">4sIII", tag.encode("ascii"), cs, offset, len(raw))
        padded = _pad4(raw)
        body += padded
        offset += len(padded)

    sfnt_header = struct.pack(">IHHHH", 0x00010000, nt, search_range, entry_sel, range_shift)
    full = bytearray(sfnt_header + directory + body)
    total_cs = _checksum(bytes(full))
    adj = (0xB1B0AFBA - total_cs) & 0xFFFFFFFF
    struct.pack_into(">I", full, head_offset + 8, adj)

    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(full)
    return len(emoji_specs), len(full)


def main():
    tmp_emoji = "/tmp/EdenColorEmoji.ttf"
    n_emoji, size_bytes = build_eden_color_emoji_ttf(tmp_emoji)
    print(f"Built EdenColorEmoji.ttf ({n_emoji} COLR/CPAL color emoji, {size_bytes} bytes)")

    staged_files = [("EdenColorEmoji.ttf", tmp_emoji)]
    for dv in ("DejaVuSans.ttf", "DejaVuSans-Bold.ttf"):
        src = os.path.join(DEJAVU_SRC_DIR, dv)
        if os.path.exists(src):
            staged_files.append((dv, src))
        else:
            print(f"WARNING: optional {src} not found", file=sys.stderr)

    for dest_dir in SYSROOTS:
        if not os.path.isdir(dest_dir):
            print(f"ERROR: sysroot fonts dir missing: {dest_dir}", file=sys.stderr)
            return 1
        for name, src in staged_files:
            dst = os.path.join(dest_dir, name)
            shutil.copy2(src, dst)
        print(f"Staged {len(staged_files)} fonts into {dest_dir}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
