#!/usr/bin/env python3
"""E9-window-pixels: compare the d5appkit window content host vs guest.

Guest: PPM screendump of the ravynOS framebuffer, cropped to the content rect
       from the NSWindow (450,300,300,200) in top-left framebuffer coords.
Host:  screencapture -l <windowid> -o PNG, converted to the sRGB profile with
       `sips --matchTo 'sRGB Profile.icc'`, cropped to the content area
       (0,64,600,400) of the 2x Retina capture and box-filtered to 1x.

Prints per-channel max delta, the number of pixels differing beyond the
tolerance, and SHA-256 digests of the two 300x200 content crops.  No images
are committed.
"""
import argparse
import hashlib
import struct
import sys
import zlib


def read_png_rgb(path):
    data = open(path, 'rb').read()
    assert data[:8] == b'\x89PNG\r\n\x1a\n', 'not a PNG'
    pos, idat = 8, b''
    while pos < len(data):
        n = struct.unpack('>I', data[pos:pos + 4])[0]
        typ = data[pos + 4:pos + 8]
        chunk = data[pos + 8:pos + 8 + n]
        if typ == b'IHDR':
            w, h, depth, color, _, _, interlace = struct.unpack('>IIBBBBB', chunk)
        elif typ == b'IDAT':
            idat += chunk
        pos += 12 + n
    assert depth == 8 and color in (2, 6) and interlace == 0, 'unsupported PNG'
    bpp = 4 if color == 6 else 3
    raw = zlib.decompress(idat)
    stride = w * bpp
    rows, prev, pos = [], bytearray(stride), 0
    for _ in range(h):
        filt = raw[pos]
        pos += 1
        cur = bytearray(raw[pos:pos + stride])
        pos += stride
        for i in range(stride):
            a = cur[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if filt == 1:
                cur[i] = (cur[i] + a) & 255
            elif filt == 2:
                cur[i] = (cur[i] + b) & 255
            elif filt == 3:
                cur[i] = (cur[i] + (a + b) // 2) & 255
            elif filt == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pred = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
                cur[i] = (cur[i] + pred) & 255
        rows.append(bytes(cur))
        prev = cur
    return w, h, bpp, rows


def read_ppm_rgb(path):
    f = open(path, 'rb')
    assert f.readline().strip() == b'P6', 'not a binary PPM'
    w, h = map(int, f.readline().split())
    assert int(f.readline()) == 255
    data = f.read()
    assert len(data) == w * h * 3, 'truncated PPM'
    return w, h, data


def crop_downsample(w, h, bpp, rows, x, y, cw, ch, scale):
    out = bytearray()
    for j in range(ch):
        for i in range(cw):
            acc = [0, 0, 0]
            for dy in range(scale):
                row = rows[y + j * scale + dy]
                for dx in range(scale):
                    p = (x + i * scale + dx) * bpp
                    for k in range(3):
                        acc[k] += row[p + k]
            out += bytes(v // (scale * scale) for v in acc)
    return bytes(out)


def crop_ppm(w, h, data, x, y, cw, ch):
    out = bytearray()
    for j in range(ch):
        start = ((y + j) * w + x) * 3
        out += data[start:start + cw * 3]
    return bytes(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('guest')
    ap.add_argument('host')
    ap.add_argument('--guest-rect', default='450,300,300,200')
    ap.add_argument('--host-rect', default='0,64,600,400')
    ap.add_argument('--scale', type=int, default=2)
    ap.add_argument('--tol', type=int, default=8,
                    help='per-channel delta allowed for a pixel to match')
    ap.add_argument('--max-diff-frac', type=float, default=0.005,
                    help='full-content differing fraction allowed for Apple rounded corners')
    ap.add_argument('--corner-x', type=int, default=16,
                    help='horizontal inset for the corner-clip-free interior')
    ap.add_argument('--corner-bottom', type=int, default=21,
                    help='bottom inset for the corner-clip-free interior')
    a = ap.parse_args()

    gx, gy, gw, gh = map(int, a.guest_rect.split(','))
    hx, hy, hw, hh = map(int, a.host_rect.split(','))
    assert (gw, gh) == (hw // a.scale, hh // a.scale), 'rect/scale mismatch'

    pw, ph, pdata = read_ppm_rgb(a.guest)
    assert gx + gw <= pw and gy + gh <= ph, 'guest crop outside framebuffer'
    guest = crop_ppm(pw, ph, pdata, gx, gy, gw, gh)

    iw, ih, bpp, rows = read_png_rgb(a.host)
    assert hx + hw <= iw and hy + hh <= ih, 'host crop outside PNG'
    host = crop_downsample(iw, ih, bpp, rows, hx, hy, gw, gh, a.scale)

    def stats(rect_guest, rect_host, width, height):
        max_delta = [0, 0, 0]
        differing = sum_delta = 0
        for j in range(height):
            for i in range(width):
                gp = (j * rect_guest[0] + i) * 3 + rect_guest[1]
                hp = (j * rect_host[0] + i) * 3 + rect_host[1]
                d = [abs(guest[gp + k] - host[hp + k]) for k in range(3)]
                for k in range(3):
                    max_delta[k] = max(max_delta[k], d[k])
                sum_delta += sum(d)
                if any(v > a.tol for v in d):
                    differing += 1
        return max_delta, differing, sum_delta, width * height

    full = stats((gw, 0), (gw, 0), gw, gh)
    # Apple clips the window's bottom corners (observed in the host capture);
    # ravyn's W1 compositor paints a rectangular surface.  Compare the
    # corner-clip-free interior strictly, and bound the corner-only delta on
    # the full content rectangle.
    ix, iy = a.corner_x, 0
    iw = gw - 2 * a.corner_x
    ih = gh - a.corner_bottom
    inner = stats((gw, (iy * gw + ix) * 3), (gw, (iy * gw + ix) * 3), iw, ih)
    print('E9-window-pixels: guest crop %d,%d %dx%d in %s' % (gx, gy, gw, gh, a.guest))
    print('E9-window-pixels: host crop %d,%d %dx%d @%dx downsampled from %s' %
          (hx, hy, hw, hh, a.scale, a.host))
    print('E9-window-pixels: full max channel delta R=%d G=%d B=%d (tol=%d)' %
          (*full[0], a.tol))
    print('E9-window-pixels: full differing pixels %d/%d (%.4f%%)' %
          (full[1], full[3], 100.0 * full[1] / full[3]))
    print('E9-window-pixels: full mean channel delta %.4f' %
          (full[2] / (full[3] * 3)))
    print('E9-window-pixels: interior %dx%d (inset x=%d bottom=%d) max delta R=%d G=%d B=%d' %
          (iw, ih, a.corner_x, a.corner_bottom, *inner[0]))
    print('E9-window-pixels: interior differing pixels %d/%d' % (inner[1], inner[3]))
    print('E9-window-pixels: sha256 guest=%s' % hashlib.sha256(guest).hexdigest())
    print('E9-window-pixels: sha256 host=%s' % hashlib.sha256(host).hexdigest())
    bad = []
    if max(inner[0]) > a.tol:
        bad.append(' interior-channel-delta(%d,%d,%d)>%d' % (*inner[0], a.tol))
    if inner[1] != 0:
        bad.append(' interior-differing(%d)' % inner[1])
    if full[1] > a.max_diff_frac * full[3]:
        bad.append(' too-many-differing(%d)' % full[1])
    if bad:
        print('E9-window-pixels: FAIL' + ''.join(bad))
        return 1
    print('E9-window-pixels: PASS content matches host within stated tolerance')
    return 0


if __name__ == '__main__':
    sys.exit(main())
