#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Generate deterministic PDF 1.5-1.7 test fixtures for HB-P8-IMG-1 gate:
  1. xref_objstm.pdf      - PDF 1.5 Cross-Reference Stream (/Type /XRef) + Object Stream (/Type /ObjStm)
  2. aes256_v5r6.pdf      - PDF 1.7 AES-256 V5/R6 (ISO 32000-2 Algorithm 2.B) password-protected
  3. jpx_openjpeg.pdf     - PDF 1.7 JPEG 2000 (/Filter /JPXDecode) image XObject (decoded by OpenJPEG 2.5.4)
  4. jbig2_decode.pdf     - PDF 1.7 JBIG2 (/Filter /JBIG2Decode) bi-level image XObject
  5. smask_transparency.pdf - PDF 1.7 /SMask + /Group /Transparency + ExtGState /ca alpha
  6. unicode_type0.pdf    - PDF 1.7 Type0 / CIDFontType2 / Identity-H / FontFile2 / ToUnicode
"""

import hashlib
import io
import os
import struct
import subprocess
import sys
import tempfile
import zlib
try:
    from PIL import Image
except ImportError:
    Image = None


def aes_cbc_encrypt(key: bytes, iv: bytes, plaintext: bytes, pad: bool = False) -> bytes:
    cmd = ["openssl", "enc", f"-aes-{len(key)*8}-cbc", "-K", key.hex(), "-iv", iv.hex()]
    if not pad:
        cmd.append("-nopad")
    res = subprocess.run(cmd, input=plaintext, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=True)
    return res.stdout


def aes_ecb_encrypt_block(key: bytes, block: bytes) -> bytes:
    cmd = ["openssl", "enc", f"-aes-{len(key)*8}-ecb", "-K", key.hex(), "-nopad"]
    res = subprocess.run(cmd, input=block, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=True)
    return res.stdout


def r6_compute_hash(password: bytes, salt: bytes, udata: bytes) -> bytes:
    """ISO 32000-2 Algorithm 2.B (Revision 6 password hash)."""
    k = hashlib.sha256(password + salt + udata).digest()
    i = 0
    while True:
        k1 = (password + k + udata) * 64
        e = aes_cbc_encrypt(k[:16], k[16:32], k1, pad=False)
        mod3 = int.from_bytes(e[:16], "big") % 3
        if mod3 == 0:
            k = hashlib.sha256(e).digest()
        elif mod3 == 1:
            k = hashlib.sha384(e).digest()
        else:
            k = hashlib.sha512(e).digest()
        i += 1
        if i >= 64 and e[-1] <= (i - 32):
            break
    return k[:32]


def build_classic_pdf(version: str, objects: dict, root_num: int, extra_trailer: str = "") -> bytes:
    """Build a standard PDF with classic xref table."""
    out = bytearray(f"%PDF-{version}\n%\xe2\xe3\xcf\xd3\n".encode("latin1"))
    max_obj = max(objects.keys())
    offsets = {}
    for num in range(1, max_obj + 1):
        if num not in objects:
            continue
        offsets[num] = len(out)
        out.extend(f"{num} 0 obj\n".encode("latin1"))
        body = objects[num]
        if isinstance(body, str):
            out.extend(body.encode("latin1"))
        else:
            out.extend(body)
        out.extend(b"\nendobj\n")
    xref_pos = len(out)
    out.extend(f"xref\n0 {max_obj + 1}\n".encode("latin1"))
    out.extend(b"0000000000 65535 f \n")
    for num in range(1, max_obj + 1):
        if num in offsets:
            out.extend(f"{offsets[num]:010d} 00000 n \n".encode("latin1"))
        else:
            out.extend(b"0000000000 65535 f \n")
    out.extend(
        f"trailer\n<< /Size {max_obj + 1} /Root {root_num} 0 R {extra_trailer}>>\n"
        f"startxref\n{xref_pos}\n%%EOF\n".encode("latin1")
    )
    return bytes(out)


def make_xref_objstm_pdf(path: str):
    """Fixture 1: PDF 1.5 with ObjStm (compressed objects 1,2,3) + XRef stream (object 5)."""
    # Content stream (obj 4): colorful deterministic rectangles
    content = (
        b"1 1 1 rg 0 0 200 200 re f\n"
        b"0.12 0.35 0.85 rg 20 20 70 160 re f\n"
        b"0.90 0.22 0.18 rg 110 20 70 70 re f\n"
        b"0.15 0.72 0.35 rg 110 110 70 70 re f\n"
    )
    content_z = zlib.compress(content)

    # Compressed objects inside ObjStm (object 6):
    # obj 1: Catalog, obj 2: Pages, obj 3: Page
    o1 = b"<< /Type /Catalog /Pages 2 0 R >>"
    o2 = b"<< /Type /Pages /Kids [3 0 R] /Count 1 >>"
    o3 = b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] /Contents 4 0 R >>"
    header = f"1 0 2 {len(o1)+1} 3 {len(o1)+1+len(o2)+1}\n".encode("latin1")
    objstm_raw = header + o1 + b"\n" + o2 + b"\n" + o3 + b"\n"
    objstm_z = zlib.compress(objstm_raw)

    out = bytearray(b"%PDF-1.5\n%\xe2\xe3\xcf\xd3\n")
    # Write obj 4 (content stream)
    off4 = len(out)
    out.extend(
        f"4 0 obj\n<< /Length {len(content_z)} /Filter /FlateDecode >>\nstream\n".encode("latin1")
        + content_z
        + b"\nendstream\nendobj\n"
    )
    # Write obj 5 (ObjStm containing 1, 2, 3)
    off5 = len(out)
    out.extend(
        f"5 0 obj\n<< /Type /ObjStm /N 3 /First {len(header)} /Length {len(objstm_z)} /Filter /FlateDecode >>\nstream\n".encode("latin1")
        + objstm_z
        + b"\nendstream\nendobj\n"
    )
    # Write obj 6 (XRef stream)
    off6 = len(out)
    # Entries for objects 0..6, /W [1 4 2]
    entries = bytearray()
    entries.extend(struct.pack(">BIH", 0, 0, 65535))  # obj 0: free
    entries.extend(struct.pack(">BIH", 2, 5, 0))      # obj 1: in ObjStm 5, idx 0
    entries.extend(struct.pack(">BIH", 2, 5, 1))      # obj 2: in ObjStm 5, idx 1
    entries.extend(struct.pack(">BIH", 2, 5, 2))      # obj 3: in ObjStm 5, idx 2
    entries.extend(struct.pack(">BIH", 1, off4, 0))   # obj 4: uncompressed at off4
    entries.extend(struct.pack(">BIH", 1, off5, 0))   # obj 5: ObjStm at off5
    entries.extend(struct.pack(">BIH", 1, off6, 0))   # obj 6: XRef stream at off6
    xref_z = zlib.compress(bytes(entries))
    out.extend(
        f"6 0 obj\n<< /Type /XRef /Size 7 /W [1 4 2] /Root 1 0 R /Length {len(xref_z)} /Filter /FlateDecode >>\nstream\n".encode("latin1")
        + xref_z
        + b"\nendstream\nendobj\n"
    )
    out.extend(f"startxref\n{off6}\n%%EOF\n".encode("latin1"))
    with open(path, "wb") as f:
        f.write(out)


def make_aes256_v5r6_pdf(path: str, user_pw: str = "EdenOS-AES256-R6!", owner_pw: str = "EdenOS-Owner-R6!"):
    """Fixture 2: PDF 1.7 AES-256 V5/R6 (ISO 32000-2 Algorithm 2.B) encrypted PDF."""
    # Deterministic salts & file encryption key (32 bytes)
    fek = hashlib.sha256(b"eden-p8-img-1-fek-v5r6").digest()
    u_val_salt = b"UValSlt1"  # 8 bytes
    u_key_salt = b"UKeySlt2"  # 8 bytes
    o_val_salt = b"OValSlt3"  # 8 bytes
    o_key_salt = b"OKeySlt4"  # 8 bytes
    zero_iv = b"\x00" * 16

    upw = user_pw.encode("utf-8")[:127]
    opw = owner_pw.encode("utf-8")[:127]

    # /U (48 bytes) & /UE (32 bytes)
    u_hash = r6_compute_hash(upw, u_val_salt, b"")
    U = u_hash + u_val_salt + u_key_salt
    ue_key = r6_compute_hash(upw, u_key_salt, b"")
    UE = aes_cbc_encrypt(ue_key, zero_iv, fek, pad=False)

    # /O (48 bytes) & /OE (32 bytes)
    o_hash = r6_compute_hash(opw, o_val_salt, U)
    O = o_hash + o_val_salt + o_key_salt
    oe_key = r6_compute_hash(opw, o_key_salt, U)
    OE = aes_cbc_encrypt(oe_key, zero_iv, fek, pad=False)

    # /P = -4 (all permissions), /Perms (16 bytes, AES-256-ECB encrypted)
    perms_int = -4
    p_le = struct.pack("<i", perms_int)
    perms_plain = p_le + b"\xff\xff\xff\xff" + b"T" + b"adb" + b"0000"
    Perms = aes_ecb_encrypt_block(fek, perms_plain)

    # Content stream encrypted with AES-256-CBC (random/deterministic 16-byte IV + PKCS7 padded ciphertext)
    content = (
        b"1 1 1 rg 0 0 200 200 re f\n"
        b"0.60 0.12 0.78 rg 25 25 150 150 re f\n"
        b"0.95 0.78 0.12 rg 60 60 80 80 re f\n"
    )
    iv = hashlib.md5(b"eden-aes256-content-iv").digest()
    content_enc = iv + aes_cbc_encrypt(fek, iv, content, pad=True)

    doc_id = hashlib.md5(b"eden-aes256-doc-id").digest().hex()

    enc_dict = (
        "<< /Filter /Standard /V 5 /R 6 /Length 256 "
        "/CF << /StdCF << /AuthEvent /DocOpen /CFM /AESV3 /Length 32 >> >> "
        "/StmF /StdCF /StrF /StdCF /EncryptMetadata true "
        f"/P {perms_int} "
        f"/U <{U.hex()}> /UE <{UE.hex()}> "
        f"/O <{O.hex()}> /OE <{OE.hex()}> "
        f"/Perms <{Perms.hex()}> >>"
    )

    objs = {
        1: "<< /Type /Catalog /Pages 2 0 R >>",
        2: "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        3: "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] /Contents 4 0 R >>",
        4: f"<< /Length {len(content_enc)} >>\nstream\n".encode("latin1") + content_enc + b"\nendstream",
        5: enc_dict,
    }
    pdf = build_classic_pdf("1.7", objs, 1, extra_trailer=f"/Encrypt 5 0 R /ID [<{doc_id}> <{doc_id}>] ")
    with open(path, "wb") as f:
        f.write(pdf)


def make_jpx_openjpeg_pdf(path: str):
    """Fixture 3: PDF 1.7 with real JPEG 2000 (/Filter /JPXDecode) image XObject."""
    # 320x320 drawn at 160x160 pt -> exact 1:1 at 2x (320x320) and exact 2:1 box at 1x (160x160),
    # avoiding fractional resampling kernel differences between Apple CoreGraphics and PDFium.
    w, h = 320, 320
    rgb = bytearray()
    for y in range(h):
        for x in range(w):
            if x < 160 and y < 160:
                rgb.extend((220, 40, 40))
            elif x >= 160 and y < 160:
                rgb.extend((40, 180, 60))
            elif x < 160 and y >= 160:
                rgb.extend((40, 80, 220))
            else:
                rgb.extend((240, 190, 30))
    if Image is not None:
        img = Image.frombytes("RGB", (w, h), bytes(rgb))
        buf = io.BytesIO()
        img.save(buf, format="JPEG2000", irreversible=False)  # lossless JP2 for >50 dB PSNR
        jp2_bytes = buf.getvalue()
    else:
        # Stdlib fallback on macOS: write 24-bit BMP and convert via sips
        with tempfile.TemporaryDirectory() as td:
            bmp_p = os.path.join(td, "in.bmp")
            jp2_p = os.path.join(td, "out.jp2")
            # 24-bit uncompressed BMP (w=320 is 4-byte aligned, bottom-up BGR)
            bgr_rows = bytearray()
            for y in range(h - 1, -1, -1):
                for x in range(w):
                    off = (y * w + x) * 3
                    bgr_rows.extend((rgb[off + 2], rgb[off + 1], rgb[off]))
            file_sz = 54 + len(bgr_rows)
            bmp_hdr = struct.pack("<2sIHHI", b"BM", file_sz, 0, 0, 54)
            dib_hdr = struct.pack("<IIIHHIIIIII", 40, w, h, 1, 24, 0, len(bgr_rows), 2835, 2835, 0, 0)
            with open(bmp_p, "wb") as f:
                f.write(bmp_hdr + dib_hdr + bgr_rows)
            subprocess.run(["/usr/bin/sips", "-s", "format", "jp2", bmp_p, "--out", jp2_p],
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
            with open(jp2_p, "rb") as f:
                jp2_bytes = f.read()

    content = b"1 1 1 rg 0 0 200 200 re f\nq 160 0 0 160 20 20 cm /Im1 Do Q\n"
    objs = {
        1: "<< /Type /Catalog /Pages 2 0 R >>",
        2: "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        3: "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] /Resources << /XObject << /Im1 5 0 R >> >> /Contents 4 0 R >>",
        4: f"<< /Length {len(content)} >>\nstream\n".encode("latin1") + content + b"\nendstream",
        5: (
            f"<< /Type /XObject /Subtype /Image /Width {w} /Height {h} "
            f"/BitsPerComponent 8 /Filter /JPXDecode /Length {len(jp2_bytes)} >>\nstream\n".encode("latin1")
            + jp2_bytes
            + b"\nendstream"
        ),
    }
    pdf = build_classic_pdf("1.7", objs, 1)
    with open(path, "wb") as f:
        f.write(pdf)


def make_jbig2_decode_pdf(path: str):
    """Fixture 4: PDF 1.7 with real JBIG2 (/Filter /JBIG2Decode) bi-level image XObject."""
    # Construct a minimal, 100% ISO/IEC 14492 + ISO 32000-1 §7.4.7 spec-compliant JBIG2
    # embedded stream (no file header, no End-of-File segment 51):
    # - 320x320 image drawn at 160x160 pt -> exact 1:1 at 2x and exact 2:1 at 1x.
    # - Segment 0: Page Information (type 48), 320x320, default pixel 0
    # - Segment 1: Immediate Lossless Generic Region (type 39), 160x160 at (80,80), MMR=1
    # In Group 4 (T.6) with width=160:
    #   Line 0 (all black, 160 pixels): H(0 white, 160 black)
    #     Horizontal mode (001) + white(0) = 00110101 + black_makeup(128) = 000011001000 + black(32) = 000001101010
    #   Lines 1..159 (all black, identical to line 0): V(0)='1' at x=0, V(0)='1' at x=160
    #   EOFB: 000000000001 000000000001
    bits = "001" + "00110101" + "000011001000" + "000001101010"  # Line 0: H(0 white, 160 black)
    for _ in range(159):
        bits += "11"  # V(0) at x=0, V(0) at x=160
    bits += "000000000001" + "000000000001"  # EOFB
    while len(bits) % 8 != 0:
        bits += "0"
    mmr_data = bytes(int(bits[i:i+8], 2) for i in range(0, len(bits), 8))

    def jbig2_seg(seg_num: int, seg_type: int, page: int, data: bytes) -> bytes:
        # Header: seg_num (4B), flags (1B: type in low 6 bits, page_assoc_size=0),
        # ref_count (1B: 0 refs), page_assoc (1B), data_len (4B)
        return struct.pack(">IBBBI", seg_num, seg_type & 0x3F, 0, page, len(data)) + data

    # Segment 0: Page Information (type 48): width=320, height=320, xres=0, yres=0, flags=0x01 (lossless, default=0), striping=0
    page_info = struct.pack(">IIIIBH", 320, 320, 0, 0, 0x01, 0)
    # Segment 1: Immediate Lossless Generic Region (type 39):
    #   Region segment info (17B): width=160, height=160, x=80, y=80, flags=0 (OR)
    #   Generic region flags (1B): bit 0 = MMR (1)
    #   MMR data
    gen_region = struct.pack(">IIIIBB", 160, 160, 80, 80, 0x00, 0x01) + mmr_data
    # Embedded PDF JBIG2 stream (ISO 32000-1 §7.4.7): no file header or End-of-File segment
    jbig2_bytes = (
        jbig2_seg(0, 48, 1, page_info)
        + jbig2_seg(1, 39, 1, gen_region)
    )

    content = b"1 1 1 rg 0 0 200 200 re f\n0 0 0 rg q 160 0 0 160 20 20 cm /Im1 Do Q\n"
    objs = {
        1: "<< /Type /Catalog /Pages 2 0 R >>",
        2: "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        3: "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] /Resources << /XObject << /Im1 5 0 R >> >> /Contents 4 0 R >>",
        4: f"<< /Length {len(content)} >>\nstream\n".encode("latin1") + content + b"\nendstream",
        5: (
            f"<< /Type /XObject /Subtype /Image /Width 320 /Height 320 "
            f"/ImageMask true /BitsPerComponent 1 /Decode [1 0] "
            f"/Filter /JBIG2Decode /Length {len(jbig2_bytes)} >>\nstream\n".encode("latin1")
            + jbig2_bytes
            + b"\nendstream"
        ),
    }
    pdf = build_classic_pdf("1.7", objs, 1)
    with open(path, "wb") as f:
        f.write(pdf)


def make_smask_transparency_pdf(path: str):
    """Fixture 5: PDF 1.7 with /Group /Transparency + /ExtGState /ca 0.5 + /SMask soft-masked image."""
    # 32x32 solid blue RGB image with 32x32 horizontal gradient SMask (0..255)
    w, h = 32, 32
    rgb_raw = bytes([20, 90, 230] * (w * h))
    smask_raw = bytes([int(x * 255 / (w - 1)) for y in range(h) for x in range(w)])
    rgb_z = zlib.compress(rgb_raw)
    smask_z = zlib.compress(smask_raw)

    content = (
        b"1 1 1 rg 0 0 200 200 re f\n"
        # Solid orange background strip
        b"0.95 0.50 0.10 rg 20 20 160 160 re f\n"
        # Semi-transparent green circle/rect via ExtGState /GS1 (/ca 0.5)
        b"q /GS1 gs 0.10 0.80 0.25 rg 20 100 160 80 re f Q\n"
        # Soft-masked blue image over orange background
        b"q 140 0 0 80 30 30 cm /Im1 Do Q\n"
    )
    objs = {
        1: "<< /Type /Catalog /Pages 2 0 R >>",
        2: "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        3: (
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] "
            "/Group << /Type /Group /S /Transparency /CS /DeviceRGB >> "
            "/Resources << /ExtGState << /GS1 7 0 R >> /XObject << /Im1 5 0 R >> >> "
            "/Contents 4 0 R >>"
        ),
        4: f"<< /Length {len(content)} >>\nstream\n".encode("latin1") + content + b"\nendstream",
        5: (
            f"<< /Type /XObject /Subtype /Image /Width {w} /Height {h} "
            f"/ColorSpace /DeviceRGB /BitsPerComponent 8 /SMask 6 0 R "
            f"/Filter /FlateDecode /Length {len(rgb_z)} >>\nstream\n".encode("latin1")
            + rgb_z
            + b"\nendstream"
        ),
        6: (
            f"<< /Type /XObject /Subtype /Image /Width {w} /Height {h} "
            f"/ColorSpace /DeviceGray /BitsPerComponent 8 "
            f"/Filter /FlateDecode /Length {len(smask_z)} >>\nstream\n".encode("latin1")
            + smask_z
            + b"\nendstream"
        ),
        7: "<< /Type /ExtGState /ca 0.5 /CA 0.5 /BM /Normal >>",
    }
    pdf = build_classic_pdf("1.7", objs, 1)
    with open(path, "wb") as f:
        f.write(pdf)


def parse_ttf_cmap_format4(font_bytes: bytes) -> dict:
    """Minimal SFNT cmap format 4 parser (Unicode -> GID) using stdlib struct."""
    num_tables = struct.unpack_from(">H", font_bytes, 4)[0]
    cmap_off = None
    for i in range(num_tables):
        tag = font_bytes[12 + i * 16 : 16 + i * 16]
        if tag == b"cmap":
            cmap_off = struct.unpack_from(">I", font_bytes, 12 + i * 16 + 8)[0]
            break
    if cmap_off is None:
        return {}
    num_sub = struct.unpack_from(">H", font_bytes, cmap_off + 2)[0]
    sub_off = None
    for i in range(num_sub):
        plat, enc, off = struct.unpack_from(">HHI", font_bytes, cmap_off + 4 + i * 8)
        if (plat == 3 and enc == 1) or (plat == 0 and enc == 3):
            sub_off = cmap_off + off
            break
    if sub_off is None:
        return {}
    fmt = struct.unpack_from(">H", font_bytes, sub_off)[0]
    if fmt != 4:
        return {}
    seg_count = struct.unpack_from(">H", font_bytes, sub_off + 6)[0] // 2
    end_codes_off = sub_off + 14
    start_codes_off = end_codes_off + 2 * seg_count + 2
    id_delta_off = start_codes_off + 2 * seg_count
    id_range_off = id_delta_off + 2 * seg_count
    mapping = {}
    for s in range(seg_count):
        end_c = struct.unpack_from(">H", font_bytes, end_codes_off + 2 * s)[0]
        start_c = struct.unpack_from(">H", font_bytes, start_codes_off + 2 * s)[0]
        delta = struct.unpack_from(">h", font_bytes, id_delta_off + 2 * s)[0]
        ro_pos = id_range_off + 2 * s
        ro = struct.unpack_from(">H", font_bytes, ro_pos)[0]
        if start_c == 0xFFFF:
            continue
        for c in range(start_c, min(end_c + 1, 0x10000)):
            if ro == 0:
                gid = (c + delta) & 0xFFFF
            else:
                idx_pos = ro_pos + ro + 2 * (c - start_c)
                g = struct.unpack_from(">H", font_bytes, idx_pos)[0]
                gid = ((g + delta) & 0xFFFF) if g != 0 else 0
            if gid != 0:
                mapping[c] = gid
    return mapping


def make_unicode_type0_pdf(path: str, font_path: str):
    """Fixture 6: PDF 1.7 with embedded Type0/CIDFontType2/FontFile2/ToUnicode Unicode text."""
    with open(font_path, "rb") as f:
        font_bytes = f.read()
    cmap = parse_ttf_cmap_format4(font_bytes)
    text1 = "EdenOS PDF 1.7"
    text2 = "Café αβγ € 2026"

    def encode_hex(s: str) -> bytes:
        gids = [cmap.get(ord(ch), 0) for ch in s]
        return ("<" + "".join(f"{g:04X}" for g in gids) + ">").encode("latin1")

    used = {}
    for ch in text1 + text2:
        g = cmap.get(ord(ch), 0)
        if g != 0:
            used[g] = ord(ch)

    bf_lines = "\n".join(f"<{g:04X}> <{cp:04X}>" for g, cp in sorted(used.items()))
    tounicode = (
        "/CIDInit /ProcSet findresource begin\n12 dict begin\nbegincmap\n"
        "/CIDSystemInfo << /Registry (Adobe) /Ordering (UCS) /Supplement 0 >> def\n"
        "/CMapName /Adobe-Identity-UCS def\n/CMapType 2 def\n"
        "1 begincodespacerange\n<0000> <FFFF>\nendcodespacerange\n"
        f"{len(used)} beginbfchar\n{bf_lines}\nendbfchar\n"
        "endcmap\nCMapName currentdict /CMap defineresource pop\nend\nend\n"
    ).encode("ascii")

    ff2_z = zlib.compress(font_bytes)
    content = (
        b"1 1 1 rg 0 0 200 200 re f\n"
        b"0.05 0.05 0.10 rg\n"
        b"BT /F1 18 Tf 16 130 Td " + encode_hex(text1) + b" Tj ET\n"
        b"BT /F1 16 Tf 16 80 Td " + encode_hex(text2) + b" Tj ET\n"
    )
    objs = {
        1: "<< /Type /Catalog /Pages 2 0 R >>",
        2: "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
        3: "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 200 200] /Resources << /Font << /F1 5 0 R >> >> /Contents 4 0 R >>",
        4: f"<< /Length {len(content)} >>\nstream\n".encode("latin1") + content + b"\nendstream",
        5: "<< /Type /Font /Subtype /Type0 /BaseFont /DejaVuSans /Encoding /Identity-H /DescendantFonts [6 0 R] /ToUnicode 9 0 R >>",
        6: "<< /Type /Font /Subtype /CIDFontType2 /BaseFont /DejaVuSans /CIDSystemInfo << /Registry (Adobe) /Ordering (Identity) /Supplement 0 >> /FontDescriptor 7 0 R /CIDToGIDMap /Identity /DW 600 >>",
        7: "<< /Type /FontDescriptor /FontName /DejaVuSans /Flags 32 /FontBBox [-1021 -463 1794 1232] /ItalicAngle 0 /Ascent 928 /Descent -236 /CapHeight 729 /StemV 80 /FontFile2 8 0 R >>",
        8: f"<< /Length {len(ff2_z)} /Length1 {len(font_bytes)} /Filter /FlateDecode >>\nstream\n".encode("latin1") + ff2_z + b"\nendstream",
        9: f"<< /Length {len(tounicode)} >>\nstream\n".encode("latin1") + tounicode + b"\nendstream",
    }
    pdf = build_classic_pdf("1.7", objs, 1)
    with open(path, "wb") as f:
        f.write(pdf)


def main():
    if len(sys.argv) < 3:
        print(f"Usage: {sys.argv[0]} <out_dir> <ttf_font_path>", file=sys.stderr)
        sys.exit(2)
    out_dir = sys.argv[1]
    font_path = sys.argv[2]
    os.makedirs(out_dir, exist_ok=True)
    make_xref_objstm_pdf(os.path.join(out_dir, "xref_objstm.pdf"))
    make_aes256_v5r6_pdf(os.path.join(out_dir, "aes256_v5r6.pdf"))
    make_jpx_openjpeg_pdf(os.path.join(out_dir, "jpx_openjpeg.pdf"))
    make_jbig2_decode_pdf(os.path.join(out_dir, "jbig2_decode.pdf"))
    make_smask_transparency_pdf(os.path.join(out_dir, "smask_transparency.pdf"))
    make_unicode_type0_pdf(os.path.join(out_dir, "unicode_type0.pdf"), font_path)
    print(f"Generated 6 PDF 1.5-1.7 fixtures in {out_dir}")


if __name__ == "__main__":
    main()
