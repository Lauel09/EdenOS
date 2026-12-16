#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Build a minimal TrueType font that exercises GPOS 3 (cursive), GPOS 7
# (context) and GPOS 8 (chain context) under the 'kern' feature, which both
# the macOS host and our CoreText apply by default. Ten empty glyphs map
# 'a'..'j' to glyphs 1..10. The host's own output on this font is the golden;
# nothing here encodes expected positioning.
# Usage: mkfont.py <out.ttf>
import struct, sys

NAMES = 'abcdefghij'
NG = len(NAMES) + 1  # + .notdef
UPEM = 1000

def pad4(b):
    return b + b'\0' * ((4 - len(b) % 4) % 4)

def checksum(b):
    b = pad4(b)
    return sum(struct.unpack('>%dI' % (len(b) // 4), b)) & 0xFFFFFFFF

class B:
    def __init__(self):
        self.b = bytearray()
    def u16(self, v):
        self.b += struct.pack('>H', v & 0xFFFF)
    def i16(self, v):
        self.b += struct.pack('>h', v)
    def u32(self, v):
        self.b += struct.pack('>I', v)
    def raw(self, bs):
        self.b += bs
    def align2(self):
        if len(self.b) & 1:
            self.b += b'\0'
    def off(self):
        return len(self.b)
    def patch16(self, at, v):
        struct.pack_into('>H', self.b, at, v)

def coverage(glyphs):
    b = B()
    b.u16(1)
    b.u16(len(glyphs))
    for g in glyphs:
        b.u16(g)
    return bytes(b.b)

def classdef(mapping):
    # format 2 ranges (sorted glyph -> class), simplest: one range per glyph
    items = sorted(mapping.items())
    b = B()
    b.u16(2)
    b.u16(len(items))
    for g, c in items:
        b.u16(g)
        b.u16(g)
        b.u16(c)
    return bytes(b.b)

def anchor(x, y):
    b = B()
    b.u16(1)
    b.i16(x)
    b.i16(y)
    return bytes(b.b)

def single_pos(glyphs, xpl, ypl):
    b = B()
    b.u16(1)              # format
    pos = b.off(); b.u16(0)
    b.u16(0x0003)         # xPlacement | yPlacement
    b.i16(xpl); b.i16(ypl)
    cov = coverage(glyphs)
    b.patch16(pos, b.off())
    b.raw(cov)
    return bytes(b.b)

def cursive(records, flags):
    # records: [(glyph, entry(x,y) or None, exit(x,y) or None)]
    b = B()
    b.u16(1)
    covpos = b.off(); b.u16(0)
    b.u16(len(records))
    ee = []
    for g, ent, ext in records:
        e1 = b.off(); b.u16(0)
        e2 = b.off(); b.u16(0)
        ee.append((e1, e2))
    anchors = []
    for i, (g, ent, ext) in enumerate(records):
        if ent:
            anchors.append((ee[i][0], anchor(*ent)))
        if ext:
            anchors.append((ee[i][1], anchor(*ext)))
    for at, a in anchors:
        b.patch16(at, b.off())
        b.raw(a)
    b.patch16(covpos, b.off())
    b.raw(coverage([r[0] for r in records]))
    return bytes(b.b)

def context3(inputs, records):
    b = B()
    b.u16(3)
    b.u16(len(inputs))
    b.u16(len(records))
    pos = []
    for _ in inputs:
        pos.append(b.off()); b.u16(0)
    for seq, lk in records:
        b.u16(seq); b.u16(lk)
    for at, glyphs in zip(pos, inputs):
        b.patch16(at, b.off())
        b.raw(coverage(glyphs))
    return bytes(b.b)

def chain3(back, inputs, look, records):
    b = B()
    b.u16(3)
    b.u16(len(back))
    pos = []
    for _ in back:
        pos.append(b.off()); b.u16(0)
    b.u16(len(inputs))
    for _ in inputs:
        pos.append(b.off()); b.u16(0)
    b.u16(len(look))
    for _ in look:
        pos.append(b.off()); b.u16(0)
    b.u16(len(records))
    for seq, lk in records:
        b.u16(seq); b.u16(lk)
    for at, glyphs in zip(pos, list(back) + list(inputs) + list(look)):
        b.patch16(at, b.off())
        b.raw(coverage(glyphs))
    return bytes(b.b)

def context1(first, rules):
    # rules: [(input_glyphs_after_first, [(seq, lookup)])]
    b = B()
    b.u16(1)
    covpos = b.off(); b.u16(0)
    b.u16(1)
    setpos = b.off(); b.u16(0)
    b.patch16(setpos, b.off())
    set_base = b.off()
    b.u16(len(rules))
    rps = []
    for _ in rules:
        rps.append(b.off()); b.u16(0)
    for at, (inp, recs) in zip(rps, rules):
        b.patch16(at, b.off() - set_base)
        b.u16(1 + len(inp))
        b.u16(len(recs))
        for g in inp:
            b.u16(g)
        for seq, lk in recs:
            b.u16(seq); b.u16(lk)
    b.patch16(covpos, b.off())
    b.raw(coverage([first]))
    return bytes(b.b)

def chain1(first, rules):
    # rules: [(back, input_after_first, look, [(seq, lookup)])]
    b = B()
    b.u16(1)
    covpos = b.off(); b.u16(0)
    b.u16(1)
    setpos = b.off(); b.u16(0)
    b.patch16(setpos, b.off())
    set_base = b.off()
    b.u16(len(rules))
    rps = []
    for _ in rules:
        rps.append(b.off()); b.u16(0)
    for at, (back, inp, look, recs) in zip(rps, rules):
        b.patch16(at, b.off() - set_base)
        b.u16(len(back))
        for g in back:
            b.u16(g)
        b.u16(1 + len(inp))
        for g in inp:
            b.u16(g)
        b.u16(len(look))
        for g in look:
            b.u16(g)
        b.u16(len(recs))
        for seq, lk in recs:
            b.u16(seq); b.u16(lk)
    b.patch16(covpos, b.off())
    b.raw(coverage([first]))
    return bytes(b.b)

def context2(first, classes, class_rules):
    # classes: glyph -> class for input; class_rules: {class: [(input_classes, recs)]}
    b = B()
    b.u16(2)
    covpos = b.off(); b.u16(0)
    cdpos = b.off(); b.u16(0)
    cls = sorted(class_rules)
    n = (max(cls) + 1) if cls else 0
    b.u16(n)
    setpos = []
    for _ in range(n):
        setpos.append(b.off()); b.u16(0)
    for c in cls:
        b.patch16(setpos[c], b.off())
        set_base = b.off()
        rules = class_rules[c]
        b.u16(len(rules))
        rps = []
        for _ in rules:
            rps.append(b.off()); b.u16(0)
        for at, (inp, recs) in zip(rps, rules):
            b.patch16(at, b.off() - set_base)
            b.u16(1 + len(inp))
            b.u16(len(recs))
            for ic in inp:
                b.u16(ic)
            for seq, lk in recs:
                b.u16(seq); b.u16(lk)
    b.patch16(covpos, b.off())
    b.raw(coverage([first]))
    b.patch16(cdpos, b.off())
    b.raw(classdef(classes))
    return bytes(b.b)

def chain2(first, back_cls, in_cls, look_cls, class_rules):
    b = B()
    b.u16(2)
    covpos = b.off(); b.u16(0)
    bc = b.off(); b.u16(0)
    ic = b.off(); b.u16(0)
    lc = b.off(); b.u16(0)
    cls = sorted(class_rules)
    n = (max(cls) + 1) if cls else 0
    b.u16(n)
    setpos = []
    for _ in range(n):
        setpos.append(b.off()); b.u16(0)
    for c in cls:
        b.patch16(setpos[c], b.off())
        set_base = b.off()
        rules = class_rules[c]
        b.u16(len(rules))
        rps = []
        for _ in rules:
            rps.append(b.off()); b.u16(0)
        for at, (back, inp, look, recs) in zip(rps, rules):
            b.patch16(at, b.off() - set_base)
            b.u16(len(back))
            for bcx in back:
                b.u16(bcx)
            b.u16(1 + len(inp))
            for icx in inp:
                b.u16(icx)
            b.u16(len(look))
            for lcx in look:
                b.u16(lcx)
            b.u16(len(recs))
            for seq, lk in recs:
                b.u16(seq); b.u16(lk)
    b.patch16(covpos, b.off())
    b.raw(coverage([first]))
    b.patch16(bc, b.off())
    b.raw(classdef(back_cls))
    b.patch16(ic, b.off())
    b.raw(classdef(in_cls))
    b.patch16(lc, b.off())
    b.raw(classdef(look_cls))
    return bytes(b.b)

def single_subst(pairs):
    # [(glyph, substitute)] SingleSubst format 2
    b = B()
    b.u16(2)
    covpos = b.off(); b.u16(0)
    b.u16(len(pairs))
    for g, s in pairs:
        b.u16(s)
    b.patch16(covpos, b.off())
    b.raw(coverage([g for g, s in pairs]))
    return bytes(b.b)

def multiple_subst(pairs):
    # [(glyph, [substitutes])] MultipleSubst format 1
    b = B()
    b.u16(1)
    covpos = b.off(); b.u16(0)
    b.u16(len(pairs))
    seqpos = []
    for g, seq in pairs:
        seqpos.append(b.off()); b.u16(0)
    for at, (g, seq) in zip(seqpos, pairs):
        b.patch16(at, b.off())
        b.u16(len(seq))
        for s in seq:
            b.u16(s)
    b.patch16(covpos, b.off())
    b.raw(coverage([g for g, seq in pairs]))
    return bytes(b.b)

def alternate_subst(pairs):
    # [(glyph, [alternates])] AlternateSubst format 1
    b = B()
    b.u16(1)
    covpos = b.off(); b.u16(0)
    b.u16(len(pairs))
    setpos = []
    for g, alts in pairs:
        setpos.append(b.off()); b.u16(0)
    for at, (g, alts) in zip(setpos, pairs):
        b.patch16(at, b.off())
        b.u16(len(alts))
        for s in alts:
            b.u16(s)
    b.patch16(covpos, b.off())
    b.raw(coverage([g for g, alts in pairs]))
    return bytes(b.b)

def reversechain(cov_glyphs, backtrack_covs, lookahead_covs, subst):
    # ReverseChainContextSubst format 1; backtrack covs[0] is nearest the input
    b = B()
    b.u16(1)
    covpos = b.off(); b.u16(0)
    b.u16(len(backtrack_covs))
    btpos = []
    for _ in backtrack_covs:
        btpos.append(b.off()); b.u16(0)
    b.u16(len(lookahead_covs))
    lapos = []
    for _ in lookahead_covs:
        lapos.append(b.off()); b.u16(0)
    b.u16(len(subst))
    for s in subst:
        b.u16(s)
    for at, gs in zip(btpos, backtrack_covs):
        b.patch16(at, b.off())
        b.raw(coverage(gs))
    for at, gs in zip(lapos, lookahead_covs):
        b.patch16(at, b.off())
        b.raw(coverage(gs))
    b.patch16(covpos, b.off())
    b.raw(coverage(cov_glyphs))
    return bytes(b.b)

def rename_tag(data, tag_from, tag_to):
    num = struct.unpack_from('>H', data, 4)[0]
    tables = {}
    for i in range(num):
        o = 12 + i * 16
        tag = data[o:o+4].decode('latin1')
        off, ln = struct.unpack_from('>II', data, o+8)
        tables[tag_to if tag == tag_from else tag] = data[off:off+ln]
    tags = sorted(tables)
    out = bytearray(struct.pack('>IHHHH', 0x00010000, len(tags), 0, 0, 0))
    offset = 12 + 16 * len(tags)
    dirs = []; body = bytearray()
    for tag in tags:
        d = tables[tag]
        dirs.append((tag, checksum(d), offset + len(body), len(d)))
        body += pad4(d)
    for tag, cs, off, ln in dirs:
        out += tag.encode('latin1') + struct.pack('>III', cs, off, ln)
    out += body
    head_off = [d[2] for d in dirs if d[0] == 'head'][0]
    struct.pack_into('>I', out, head_off + 8, (0xB1B0AFBA - checksum(bytes(out))) & 0xFFFFFFFF)
    return bytes(out)

def gdef(classes, mark_classes=None):
    b = B()
    b.u16(1); b.u16(0)
    cd = b.off(); b.u16(0)
    b.u16(0)
    b.u16(0)
    if mark_classes:
        mc = b.off(); b.u16(0)
        b.patch16(mc, b.off())
        b.raw(classdef(mark_classes))
    b.patch16(cd, b.off())
    b.raw(classdef(classes))
    return bytes(b.b)

def markbase(mark, base, mark_anchor, base_anchor):
    # one mark glyph, one base glyph, one mark class
    b = B()
    b.u16(1)
    mp = b.off(); b.u16(0)
    bp = b.off(); b.u16(0)
    b.u16(1)
    ma = b.off(); b.u16(0)
    ba = b.off(); b.u16(0)
    b.patch16(mp, b.off()); b.raw(coverage([mark]))
    b.patch16(bp, b.off()); b.raw(coverage([base]))
    b.patch16(ma, b.off())
    ma_base = b.off()
    b.u16(1)
    b.u16(0)
    ap = b.off(); b.u16(0)
    if mark_anchor:
        b.patch16(ap, b.off() - ma_base); b.raw(anchor(*mark_anchor))
    b.patch16(ba, b.off())
    ba_base = b.off()
    b.u16(1)
    ap2 = b.off(); b.u16(0)
    if base_anchor:
        b.patch16(ap2, b.off() - ba_base); b.raw(anchor(*base_anchor))
    return bytes(b.b)

def lookup(ltype, flags, subtables):
    b = B()
    b.u16(ltype)
    b.u16(flags)
    b.u16(len(subtables))
    poses = []
    for _ in subtables:
        poses.append(b.off()); b.u16(0)
    for at, st in zip(poses, subtables):
        b.align2()
        b.patch16(at, b.off())
        b.raw(st)
    return bytes(b.b)

def gpos(lookups, feature_lookups, tag='kern', feature_list=None):
    b = B()
    b.u16(1); b.u16(0)
    sl = b.off(); b.u16(0)
    fl = b.off(); b.u16(0)
    ll = b.off(); b.u16(0)

    # ScriptList: DFLT -> Script { default LangSys, no others }; LangSys has kern.
    slstart = b.off(); b.patch16(sl, slstart)
    b.u16(1)
    b.raw(b'DFLT')
    sp = b.off(); b.u16(0)
    scstart = b.off(); b.patch16(sp, scstart - slstart)
    b.u16(0)          # defaultLangSysOffset (patched)
    b.u16(0)          # langSysCount
    lsstart = b.off()
    b.patch16(scstart, lsstart - scstart)
    b.u16(0)          # lookupOrder
    b.u16(0xFFFF)     # required feature
    b.u16(1); b.u16(0)

    feats = feature_list if feature_list is not None else [(tag, feature_lookups)]
    flstart = b.off(); b.patch16(fl, flstart)
    b.u16(len(feats))
    fps = []
    for ftag, idxs in feats:
        b.raw(ftag.encode('latin1'))
        fps.append(b.off()); b.u16(0)
    for fp, (ftag, idxs) in zip(fps, feats):
        ftstart = b.off(); b.patch16(fp, ftstart - flstart)
        b.u16(0)
        b.u16(len(idxs))
        for i in idxs:
            b.u16(i)

    llstart = b.off(); b.patch16(ll, llstart)
    b.u16(len(lookups))
    lps = []
    for _ in lookups:
        lps.append(b.off()); b.u16(0)
    for at, lk in zip(lps, lookups):
        b.patch16(at, b.off() - llstart)
        b.raw(lk)
    return bytes(b.b)

def extension(inner_type, inner):
    b = B()
    b.u16(1)
    b.u16(inner_type)
    b.u32(0)
    struct.pack_into('>I', b.b, 4, b.off())
    b.raw(inner)
    return bytes(b.b)

def simple_glyph(x0, y0, x1, y1):
    pts = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    b = B()
    b.i16(1)
    b.i16(x0); b.i16(y0); b.i16(x1); b.i16(y1)
    b.u16(len(pts) - 1)
    b.u16(0)
    for _ in pts:
        b.b.append(1)
    px = py = 0
    for x, y in pts:
        b.i16(x - px); b.i16(y - py)
        px, py = x, y
    return bytes(b.b)

def build_font(lookups, feature_lookups, gdef_table=None, tag='kern', outlines=None, gsub_lookups=None, gsub_feats=None, gsub_tag='rlig', gp_feats=None):
    glyphs = b''
    offsets = [0]
    for g in range(NG):
        if outlines and g in outlines:
            glyphs += simple_glyph(*outlines[g])
        offsets.append(len(glyphs))
    glyf = glyphs
    loca = struct.pack('>%dH' % (NG + 1), *[o // 2 for o in offsets])

    hmtx = b''
    for i in range(NG):
        hmtx += struct.pack('>Hh', 600, 0)

    cmap = B()
    cmap.u16(0); cmap.u16(1)
    cmap.u16(3); cmap.u16(1); cmap.u32(12)
    segs = [(0x61, 0x61 + len(NAMES) - 1, 1 - 0x61), (0xFFFF, 0xFFFF, 1)]
    n = len(segs)
    body = B()
    body.u16(4); body.u16(0); body.u16(0)          # format, length (patched), language
    segx2 = n * 2
    import math
    exp = int(math.floor(math.log2(n)))
    sr = 2 * (1 << exp)
    body.u16(segx2); body.u16(sr); body.u16(exp); body.u16(segx2 - sr)
    for s, e, d in segs:
        body.u16(e)
    body.u16(0)
    for s, e, d in segs:
        body.u16(s)
    for s, e, d in segs:
        body.u16(d)
    for s, e, d in segs:
        body.u16(0)
    body.patch16(2, len(body.b))
    cmap.raw(bytes(body.b))

    name = B()
    strings = [(1, 'F149 Synth'), (2, 'Regular'), (4, 'F149 Synth'), (6, 'F149-Synth')]
    name.u16(0); name.u16(len(strings)); name.u16(6 + 12 * len(strings))
    data = b''
    for nid, s in strings:
        enc = s.encode('utf-16-be')
        name.u16(3); name.u16(1); name.u16(0); name.u16(nid); name.u16(len(enc)); name.u16(len(data))
        data += enc
    name.raw(data)

    post = struct.pack('>IIhhIIIII', 0x00030000, 0, -100, 50, 0, 0, 0, 0, 0)

    os2 = B()
    os2.u16(1); os2.i16(600); os2.u16(400); os2.u16(5); os2.u16(0)
    for _ in range(10):
        os2.i16(0)
    os2.i16(0)
    os2.raw(b'\0' * 10)
    os2.u32(0); os2.u32(0); os2.u32(0); os2.u32(0)
    os2.raw(b'F149')
    os2.u16(0x40)
    os2.u16(0x61); os2.u16(0x6A)
    os2.i16(800); os2.i16(-200); os2.i16(0)
    os2.u16(800); os2.u16(200)
    os2.u32(1); os2.u32(0)

    head = B()
    head.u32(0x00010000); head.u32(0x00010000); head.u32(0); head.u32(0x5F0F3CF5)
    head.u16(0); head.u16(UPEM)
    head.raw(struct.pack('>qq', 0, 0))
    head.i16(0); head.i16(-200); head.i16(600); head.i16(800)
    head.u16(0); head.u16(8); head.i16(2); head.i16(0); head.i16(0)

    hhea = B()
    hhea.u32(0x00010000); hhea.i16(800); hhea.i16(-200); hhea.i16(0)
    hhea.u16(600); hhea.i16(0); hhea.i16(0); hhea.i16(600)
    hhea.i16(1); hhea.i16(0); hhea.i16(0)
    hhea.raw(b'\0' * 8)
    hhea.i16(0); hhea.u16(NG)

    maxp = B()
    maxp.u32(0x00010000); maxp.u16(NG)
    for _ in range(13):
        maxp.u16(0)

    tables = {
        'cmap': bytes(cmap.b), 'glyf': glyf, 'head': bytes(head.b), 'hhea': bytes(hhea.b),
        'hmtx': hmtx, 'loca': loca, 'maxp': bytes(maxp.b), 'name': bytes(name.b),
        'OS/2': bytes(os2.b), 'post': post, 'GPOS': gpos(lookups, feature_lookups, tag, gp_feats),
    }
    if gsub_lookups is not None:
        tables['GSUB'] = gpos(gsub_lookups, gsub_feats or [], gsub_tag,
                              [(gsub_tag, gsub_feats or [])] if isinstance(gsub_feats, list) and (not gsub_feats or not isinstance(gsub_feats[0], tuple)) else gsub_feats)
    if gdef_table:
        tables['GDEF'] = gdef_table
    tags = sorted(tables)
    out = bytearray()
    out += struct.pack('>IHHHH', 0x00010000, len(tags), 0, 0, 0)
    offset = 12 + 16 * len(tags)
    dirs = []
    body = bytearray()
    for tag in tags:
        data = tables[tag]
        dirs.append((tag, checksum(data), offset + len(body), len(data)))
        body += pad4(data)
    for tag, cs, off, ln in dirs:
        out += tag.encode('latin1') + struct.pack('>III', cs, off, ln)
    out += body
    head_off = [d[2] for d in dirs if d[0] == 'head'][0]
    adj = (0xB1B0AFBA - checksum(bytes(out))) & 0xFFFFFFFF
    struct.pack_into('>I', out, head_off + 8, adj)
    return bytes(out)

def cmap4(pairs):
    segs = [(c, c, g - c) for c, g in sorted(pairs)] + [(0xFFFF, 0xFFFF, 1)]
    n = len(segs)
    b = B()
    b.u16(0); b.u16(1); b.u16(3); b.u16(1); b.u32(12)
    sub = B()
    segx2 = n * 2
    import math
    exp = int(math.floor(math.log2(n))); sr = 2 * (1 << exp)
    sub.u16(4); sub.u16(0); sub.u16(0)
    sub.u16(segx2); sub.u16(sr); sub.u16(exp); sub.u16(segx2 - sr)
    for s, e, d in segs: sub.u16(e)
    sub.u16(0)
    for s, e, d in segs: sub.u16(s)
    for s, e, d in segs: sub.u16(d & 0xFFFF)
    for _ in segs: sub.u16(0)
    sub.patch16(2, len(sub.b))
    b.raw(bytes(sub.b))
    return bytes(b.b)

def retable(data, cmap):
    num = struct.unpack_from('>H', data, 4)[0]
    tables = {}
    for i in range(num):
        o = 12 + i * 16
        tag = data[o:o+4].decode('latin1')
        off, ln = struct.unpack_from('>II', data, o+8)
        tables[tag] = data[off:off+ln]
    tables['cmap'] = cmap
    tags = sorted(tables)
    out = bytearray(struct.pack('>IHHHH', 0x00010000, len(tags), 0, 0, 0))
    offset = 12 + 16 * len(tags)
    dirs = []; body = bytearray()
    for tag in tags:
        d = tables[tag]
        dirs.append((tag, checksum(d), offset + len(body), len(d)))
        body += pad4(d)
    for tag, cs, off, ln in dirs:
        out += tag.encode('latin1') + struct.pack('>III', cs, off, ln)
    out += body
    head_off = [d[2] for d in dirs if d[0] == 'head'][0]
    adj = (0xB1B0AFBA - checksum(bytes(out))) & 0xFFFFFFFF
    struct.pack_into('>I', out, head_off + 8, adj)
    return bytes(out)

def anchor2(x, y, idx=1):
    b = B()
    b.u16(2); b.i16(x); b.i16(y); b.u16(idx)
    return bytes(b.b)

def anchor3(x, y):
    b = B()
    b.u16(3); b.i16(x); b.i16(y); b.u16(0); b.u16(0)
    return bytes(b.b)

def markbase_multi(marks, bases, nclass):
    # marks: [(glyph, class, anchorbytes|None)]; bases: [(glyph, [anchor|None]*nclass)]
    b = B()
    b.u16(1)
    mp = b.off(); b.u16(0)
    bp = b.off(); b.u16(0)
    b.u16(nclass)
    ma = b.off(); b.u16(0)
    ba = b.off(); b.u16(0)
    b.patch16(mp, b.off()); b.raw(coverage([m[0] for m in marks]))
    b.patch16(bp, b.off()); b.raw(coverage([x[0] for x in bases]))
    b.patch16(ma, b.off())
    ma_base = b.off(); b.u16(len(marks))
    recs = []
    for g, cls, anch in marks:
        b.u16(cls); recs.append(b.off()); b.u16(0)
    for at, (g, cls, anch) in zip(recs, marks):
        if anch:
            b.patch16(at, b.off() - ma_base); b.raw(anch)
    b.patch16(ba, b.off())
    for g, anchset in bases:
        ba_base = b.off(); b.u16(nclass)
        aps = []
        for _ in anchset:
            aps.append(b.off()); b.u16(0)
        for at, anch in zip(aps, anchset):
            if anch:
                b.patch16(at, b.off() - ba_base); b.raw(anch)
    return bytes(b.b)

def marklig_table(marks, ligs, nclass):
    # marks: [(glyph,class,anchor|None)]; ligs: [(glyph, [[anchor|None]*nclass per component])]
    b = B()
    b.u16(1)
    mp = b.off(); b.u16(0)
    lp = b.off(); b.u16(0)
    b.u16(nclass)
    ma = b.off(); b.u16(0)
    la = b.off(); b.u16(0)
    b.patch16(mp, b.off()); b.raw(coverage([m[0] for m in marks]))
    b.patch16(lp, b.off()); b.raw(coverage([x[0] for x in ligs]))
    b.patch16(ma, b.off())
    ma_base = b.off(); b.u16(len(marks))
    recs = []
    for g, cls, anch in marks:
        b.u16(cls); recs.append(b.off()); b.u16(0)
    for at, (g, cls, anch) in zip(recs, marks):
        if anch:
            b.patch16(at, b.off() - ma_base); b.raw(anch)
    b.patch16(la, b.off())
    la_base = b.off(); b.u16(len(ligs))
    lps = []
    for _ in ligs:
        lps.append(b.off()); b.u16(0)
    for at, (g, comps) in zip(lps, ligs):
        b.patch16(at, b.off() - la_base)
        attach_start = b.off()
        b.u16(len(comps))
        all_aps = []
        for comp in comps:
            aps = []
            for _ in comp:
                aps.append(b.off()); b.u16(0)
            all_aps.append(aps)
        for aps, comp in zip(all_aps, comps):
            for ap_at, anch in zip(aps, comp):
                if anch:
                    b.patch16(ap_at, b.off() - attach_start)
                    b.raw(anch)
    return bytes(b.b)

def pair1(covglyphs, pvf1, pvf2, pairs):
    # pairs: {first_glyph_index_in_cov: [(second, v1tuple, v2tuple)]}
    b = B()
    b.u16(1)
    covpos = b.off(); b.u16(0)
    b.u16(pvf1); b.u16(pvf2)
    b.u16(len(covglyphs))
    setpos = []
    for _ in covglyphs:
        setpos.append(b.off()); b.u16(0)
    for i in range(len(covglyphs)):
        b.patch16(setpos[i], b.off())
        recs = pairs.get(i, [])
        b.u16(len(recs))
        for sec, v1, v2 in recs:
            b.u16(sec)
            for v in v1: b.i16(v)
            for v in v2: b.i16(v)
    b.patch16(covpos, b.off()); b.raw(coverage(covglyphs))
    return bytes(b.b)

def pair2(covglyphs, cd1, cd2, pvf1, pvf2, n1, n2, matrix):
    # matrix: {(c1,c2): (v1tuple, v2tuple)}
    b = B()
    b.u16(2)
    covpos = b.off(); b.u16(0)
    b.u16(pvf1); b.u16(pvf2)
    c1p = b.off(); b.u16(0)
    c2p = b.off(); b.u16(0)
    b.u16(n1); b.u16(n2)
    n1v = bin(pvf1).count('1'); n2v = bin(pvf2).count('1')
    for c1 in range(n1):
        for c2 in range(n2):
            v1, v2 = matrix.get((c1, c2), ((0,) * n1v, (0,) * n2v))
            for v in v1: b.i16(v)
            for v in v2: b.i16(v)
    b.patch16(covpos, b.off()); b.raw(coverage(covglyphs))
    b.patch16(c1p, b.off()); b.raw(classdef(cd1))
    b.patch16(c2p, b.off()); b.raw(classdef(cd2))
    return bytes(b.b)

def single_pos_vf(glyphs, vf, values, fmt=1):
    # values: per-glyph tuples aligned to vf bits 0..3 (device bits handled by caller via single_pos_dev)
    b = B()
    b.u16(fmt)
    covpos = b.off(); b.u16(0)
    b.u16(vf)
    if fmt == 2:
        b.u16(len(values))
        for vals in values:
            for v in vals: b.i16(v)
    else:
        for v in values[0]: b.i16(v)
    b.patch16(covpos, b.off()); b.raw(coverage(glyphs))
    return bytes(b.b)

def device_table(start=8, end=32, deltas=None):
    # deltaFormat 1: 2-bit signed deltas, first size in top bits
    n = end - start + 1
    words = (n + 3) // 4
    b = B()
    b.u16(start); b.u16(end); b.u16(1)
    for w in range(words):
        word = 0
        for k in range(4):
            idx = w * 4 + k
            d = (deltas or {}).get(start + idx, 0) & 3
            word |= d << (14 - 4 * k) if False else d << (14 - 2 * k)
        b.u16(word)
    return bytes(b.b)

def single_pos_dev(glyph, base_xpl, delta17=1):
    # vf: xPlacement(1) | xPlacementDevice(0x10); value then device offset
    b = B()
    b.u16(1)
    covpos = b.off(); b.u16(0)
    b.u16(0x0011)
    b.i16(base_xpl)
    dev_at = b.off(); b.u16(0)
    b.patch16(dev_at, b.off() - dev_at)
    b.raw(device_table(deltas={17: delta17}))
    b.patch16(covpos, b.off()); b.raw(coverage([glyph]))
    return bytes(b.b)

def ligature_subst(first, ligs):
    # ligs: [(components_after_first, lig_glyph)]
    b = B()
    b.u16(1)
    covpos = b.off(); b.u16(0)
    b.u16(1)
    setpos = b.off(); b.u16(0)
    b.patch16(setpos, b.off())
    set_base = b.off(); b.u16(len(ligs))
    lps = []
    for _ in ligs:
        lps.append(b.off()); b.u16(0)
    for at, (comps, lig) in zip(lps, ligs):
        b.patch16(at, b.off() - set_base)
        b.u16(lig); b.u16(1 + len(comps))
        for c in comps: b.u16(c)
    b.patch16(covpos, b.off()); b.raw(coverage([first]))
    return bytes(b.b)

def single_subst_fmt1(glyph, delta):
    b = B()
    b.u16(1)
    covpos = b.off(); b.u16(0)
    b.i16(delta)
    b.patch16(covpos, b.off()); b.raw(coverage([glyph]))
    return bytes(b.b)

def G(s):
    return [1 + NAMES.index(c) for c in s]

def case(text, lookups, features, gdef_table=None, tag='kern', probe=True, outlines=None, cp=None, gp_feats=None, gsubs=None, gsubfeats=None, gsubtag='rlig', cpmap=None):
    return {'text': text, 'lookups': lookups, 'features': features, 'gdef': gdef_table, 'tag': tag, 'probe': probe, 'outlines': outlines, 'cp': cp, 'gp_feats': gp_feats, 'gsubs': gsubs, 'gsubfeats': gsubfeats, 'gsubtag': gsubtag, 'cpmap': cpmap}

def cases():
    return {
        'cursive-ltr': case('ab', [lookup(3, 0, [cursive([(G('a')[0], None, (600, 100)),
                                                        (G('b')[0], (100, 200), (620, 300))], 0)])], [0]),
        'cursive-rtl': case('cd', [lookup(3, 1, [cursive([(G('c')[0], (100, 50), (200, 60)),
                                                        (G('d')[0], (300, 70), (600, 150))], 1)])], [0]),
        'cursive-ext': case('ab', [lookup(9, 0, [extension(3, cursive([(G('a')[0], None, (600, 100)),
                                                                      (G('b')[0], (100, 200), (620, 300))], 0))])], [0]),
        'cursive-chain': case('abc', [lookup(3, 0, [cursive([(G('a')[0], None, (600, 100)),
                                                             (G('b')[0], (100, 200), (500, 300)),
                                                             (G('c')[0], (200, 250), None)], 0)])], [0]),
        'context1': case('ja', [lookup(1, 0, [single_pos(G('a'), 7, 9)]),
                                lookup(7, 0, [context1(G('j')[0], [(G('a'), [(1, 0)])])])], [0, 1]),
        'context2': case('eg', [lookup(1, 0, [single_pos(G('g'), 40, 60)]),
                                lookup(7, 0, [context2(G('e')[0], {G('g')[0]: 1}, {0: [([1], [(1, 0)])]})])], [0, 1]),
        'context3': case('ef', [lookup(1, 0, [single_pos(G('f'), 40, 60)]),
                                lookup(7, 0, [context3([G('e'), G('f')], [(1, 0)])])], [0, 1]),
        'chain1': case('bjcd', [lookup(1, 0, [single_pos(G('j'), -25, 35)]),
                                lookup(8, 0, [chain1(G('j')[0], [([G('b')[0]], [G('c')[0]], [G('d')[0]], [(0, 0)])])])], [0, 1]),
        'chain2': case('ehif', [lookup(1, 0, [single_pos(G('h'), -25, 35)]),
                                lookup(8, 0, [chain2(G('h')[0], {G('e')[0]: 1}, {G('i')[0]: 1}, {G('f')[0]: 1},
                                                     {0: [([1], [1], [1], [(0, 0)])]})])], [0, 1]),
        'chain3': case('ghi', [lookup(1, 0, [single_pos(G('h'), -25, 35)]),
                               lookup(8, 0, [chain3([G('g')], [G('h')], [G('i')], [(0, 0)])])], [0, 1]),
        'mark-nobase-anchor': case('ab', [lookup(4, 0, [markbase(G('b')[0], G('a')[0], (0, 400), None)])],
                                  [0], gdef({G('a')[0]: 1, G('b')[0]: 3}), tag='mark', probe=False),
        'mark-base-anchor': case('ab', [lookup(4, 0, [markbase(G('b')[0], G('a')[0], (0, 400), (50, 500))])],
                                 [0], gdef({G('a')[0]: 1, G('b')[0]: 3}), tag='mark'),
        'mark-no-mark-anchor': case('ab', [lookup(4, 0, [markbase(G('b')[0], G('a')[0], None, (50, 500))])],
                                    [0], gdef({G('a')[0]: 1, G('b')[0]: 3}), tag='mark', probe=False),
        'mark-no-anchors': case('ab', [lookup(4, 0, [markbase(G('b')[0], G('a')[0], None, None)])],
                                [0], gdef({G('a')[0]: 1, G('b')[0]: 3}), tag='mark', probe=False),
        'mark-below-nobase': case('ab', [lookup(4, 0, [markbase(G('b')[0], G('a')[0], (0, -400), None)])],
                                  [0], gdef({G('a')[0]: 1, G('b')[0]: 3}), tag='mark', probe=False),
        'mark-below-nomark': case('ab', [lookup(4, 0, [markbase(G('b')[0], G('a')[0], None, (50, -500))])],
                                  [0], gdef({G('a')[0]: 1, G('b')[0]: 3}), tag='mark', probe=False),
        'mark-base': case('ab', [lookup(4, 0, [markbase(G('b')[0], G('a')[0], (0, 400), (50, 500))])],
                          [0], gdef({G('a')[0]: 1, G('b')[0]: 3}), tag='mark'),
        'mark-above-nobase-ink': case('ab', [lookup(4, 0, [markbase(G('b')[0], G('a')[0], (0, 400), None)])],
                                      [0], gdef({G('a')[0]: 1, G('b')[0]: 3}), tag='mark',
                                      outlines={G('a')[0]: (100, 0, 500, 400), G('b')[0]: (0, 550, 200, 750)}),
        'mark-below-nobase-ink': case('ab', [lookup(4, 0, [markbase(G('b')[0], G('a')[0], (0, -400), None)])],
                                      [0], gdef({G('a')[0]: 1, G('b')[0]: 3}), tag='mark',
                                      outlines={G('a')[0]: (100, 0, 500, 400), G('b')[0]: (0, -350, 200, -50)}),
        'mark-nomark-anchor-ink': case('ab', [lookup(4, 0, [markbase(G('b')[0], G('a')[0], None, (50, 500))])],
                                       [0], gdef({G('a')[0]: 1, G('b')[0]: 3}), tag='mark',
                                       outlines={G('a')[0]: (100, 0, 500, 400), G('b')[0]: (0, 550, 200, 750)}),
        'mark-ink-above-gap': case('ab', [lookup(4, 0, [markbase(G('b')[0], G('a')[0], (0, 400), None)])],
                                      [0], gdef({G('a')[0]: 1, G('b')[0]: 3}), tag='mark', cp=0x301,
                                      outlines={G('a')[0]: (100, 0, 500, 400), G('b')[0]: (0, 550, 200, 750)}),
        'mark-ink-below-gap': case('ab', [lookup(4, 0, [markbase(G('b')[0], G('a')[0], (0, -400), None)])],
                                      [0], gdef({G('a')[0]: 1, G('b')[0]: 3}), tag='mark', cp=0x323,
                                      outlines={G('a')[0]: (100, 0, 500, 400), G('b')[0]: (0, -350, 200, -50)}),
        'mark-ink-above0': case('ab', [lookup(4, 0, [markbase(G('b')[0], G('a')[0], (0, 400), None)])],
                                      [0], gdef({G('a')[0]: 1, G('b')[0]: 3}), tag='mark', cp=0x31B,
                                      outlines={G('a')[0]: (100, 0, 500, 400), G('b')[0]: (0, 550, 200, 750)}),
        'mark-ink-centre': case('ab', [lookup(4, 0, [markbase(G('b')[0], G('a')[0], (0, 400), None)])],
                                      [0], gdef({G('a')[0]: 1, G('b')[0]: 3}), tag='mark', cp=0x334,
                                      outlines={G('a')[0]: (100, 0, 500, 400), G('b')[0]: (0, 550, 200, 750)}),
        'mark-ink-abovegap-tall': case('ab', [lookup(4, 0, [markbase(G('b')[0], G('a')[0], (0, 400), None)])],
                                      [0], gdef({G('a')[0]: 1, G('b')[0]: 3}), tag='mark', cp=0x301,
                                      outlines={G('a')[0]: (100, 0, 500, 900), G('b')[0]: (0, 550, 200, 750)}),
        'mark-ink-abovegap-nobaseink': case('ab', [lookup(4, 0, [markbase(G('b')[0], G('a')[0], (0, 400), None)])],
                                      [0], gdef({G('a')[0]: 1, G('b')[0]: 3}), tag='mark', cp=0x301,
                                      outlines={G('b')[0]: (0, 550, 200, 750)}),
        'mark-ink-above0-nobaseink': case('ab', [lookup(4, 0, [markbase(G('b')[0], G('a')[0], (0, 400), None)])],
                                      [0], gdef({G('a')[0]: 1, G('b')[0]: 3}), tag='mark', cp=0x31B,
                                      outlines={G('b')[0]: (0, 550, 200, 750)}),
        'mark-ink-centre-nobaseink': case('ab', [lookup(4, 0, [markbase(G('b')[0], G('a')[0], (0, 400), None)])],
                                      [0], gdef({G('a')[0]: 1, G('b')[0]: 3}), tag='mark', cp=0x334,
                                      outlines={G('b')[0]: (0, 550, 200, 750)}),
        'mark-ink-centre-noinkmark': case('ab', [lookup(4, 0, [markbase(G('b')[0], G('a')[0], (0, 400), None)])],
                                      [0], gdef({G('a')[0]: 1, G('b')[0]: 3}), tag='mark', cp=0x334,
                                      outlines={G('a')[0]: (100, 0, 500, 400)}),
        'mark-ink-abovegap-noinkmark': case('ab', [lookup(4, 0, [markbase(G('b')[0], G('a')[0], (0, 400), None)])],
                                      [0], gdef({G('a')[0]: 1, G('b')[0]: 3}), tag='mark', cp=0x301,
                                      outlines={G('a')[0]: (100, 0, 500, 400)}),
        'gsub-multiple': case('a', [lookup(2, 0, [multiple_subst([(G('a')[0], [G('d')[0], G('e')[0]])])])], [0], tag='gsub'),
        'gsub-multiple-mid': case('ba', [lookup(2, 0, [multiple_subst([(G('a')[0], [G('d')[0], G('e')[0]])])])], [0], tag='gsub'),
        'gsub-multiple-empty': case('ab', [lookup(2, 0, [multiple_subst([(G('a')[0], [])])])], [0], tag='gsub'),
        'gsub-multiple-self': case('a', [lookup(2, 0, [multiple_subst([(G('a')[0], [G('d')[0], G('a')[0]])])])], [0], tag='gsub'),
        'gsub-alternate': case('a', [lookup(3, 0, [alternate_subst([(G('a')[0], [G('d')[0], G('e')[0]])])])], [0], tag='gsub'),
        'gsub-alternate-empty': case('a', [lookup(3, 0, [alternate_subst([(G('a')[0], [])])])], [0], tag='gsub'),
        'gsub-revchain': case('abc', [lookup(8, 0, [reversechain([G('b')[0]], [[G('a')[0]]], [[G('c')[0]]], [G('e')[0]])])], [0], tag='gsub'),
        'gsub-revchain-nomatch': case('acb', [lookup(8, 0, [reversechain([G('b')[0]], [[G('a')[0]]], [], [G('e')[0]])])], [0], tag='gsub'),
        'gsub-revchain-cascade': case('abbe', [lookup(8, 0, [reversechain([G('b')[0]], [], [[G('e')[0]]], [G('e')[0]])])], [0], tag='gsub'),
        'gsub-revchain-bt-cab': case('cab', [lookup(8, 0, [reversechain([G('b')[0]], [[G('a')[0]], [G('c')[0]]], [], [G('e')[0]])])], [0], tag='gsub'),
        'gsub-revchain-bt-acb': case('acb', [lookup(8, 0, [reversechain([G('b')[0]], [[G('a')[0]], [G('c')[0]]], [], [G('e')[0]])])], [0], tag='gsub'),
        'gsub-context-multiple': case('ab', [lookup(2, 0, [multiple_subst([(G('a')[0], [G('d')[0], G('e')[0]])])]), lookup(5, 0, [context3([[G('a')[0]]], [(0, 0)])])], [0, 1], tag='gsub'),
        'gsub-ctx3-defer': case('ab', [lookup(5, 0, [context3([G('a'), G('b')], [(1, 2)])]), lookup(1, 0, [single_subst([(G('e')[0], G('d')[0])])]), lookup(1, 0, [single_subst([(G('b')[0], G('e')[0])])])], [0, 1, 2], tag='gsub'),
        'gsub-chain3-defer': case('cabd', [lookup(6, 0, [chain3([G('c')], [G('a'), G('b')], [G('d')], [(1, 2)])]), lookup(1, 0, [single_subst([(G('e')[0], G('d')[0])])]), lookup(1, 0, [single_subst([(G('b')[0], G('e')[0])])])], [0, 1, 2], tag='gsub'),
        'single-yadv': case('ab', [lookup(1, 0, [single_pos_vf(G('a'), 0x000F, [(10, 20, 30, 40)])])], [0]),
        'single-fmt2': case('ab', [lookup(1, 0, [single_pos_vf(G('ab'), 0x0007, [(5, 6, 7), (-5, -6, -7)], fmt=2)])], [0]),
        'single-device': case('a', [lookup(1, 0, [single_pos_dev(G('a')[0], 10, 1)])], [0]),
        'pair1-yadv': case('ab', [lookup(2, 0, [pair1(G('a'), 0x000F, 0x000F, {0: [(G('b')[0], (1, 2, 3, 4), (5, 6, 7, 8))]})])], [0]),
        'pair2-yadv': case('ab', [lookup(2, 0, [pair2(G('a'), {G('a')[0]: 1}, {G('b')[0]: 1}, 0x000F, 0x0007, 2, 2, {(1, 1): ((1, 2, 3, 4), (5, 6, 7))})])], [0]),
        'cursive-single': case('ab', [lookup(1, 0, [single_pos_vf(G('b'), 0x0007, [(50, 30, 0)])]),
                                     lookup(3, 0, [cursive([(G('a')[0], None, (600, 100)), (G('b')[0], (100, 200), (620, 300))], 0)])], [0, 1]),
        'cursive-advbefore': case('ab', [lookup(1, 0, [single_pos_vf(G('a'), 0x0004, [(100, )])]),
                                        lookup(3, 0, [cursive([(G('a')[0], None, (600, 100)), (G('b')[0], (100, 200), (620, 300))], 0)])], [0, 1]),
        'cursive-rtl-single': case('cd', [lookup(1, 0, [single_pos_vf(G('c'), 0x0007, [(50, 30, 10)])]),
                                         lookup(3, 1, [cursive([(G('c')[0], (100, 50), (200, 60)), (G('d')[0], (300, 70), (600, 150))], 1)])], [0, 1]),
        'cursive-rtl3': case('cde', [lookup(3, 1, [cursive([(G('c')[0], (100, 50), (200, 60)), (G('d')[0], (300, 70), (600, 150)), (G('e')[0], (100, 80), (500, 200))], 1)])], [0]),
        'ctx1-iso': case('ja', [lookup(1, 0, [single_pos(G('a'), 7, 9)]),
                               lookup(7, 0, [context1(G('j')[0], [(G('a'), [(1, 0)])])])], [1]),
        'ctx2-iso': case('eg', [lookup(1, 0, [single_pos(G('g'), 40, 60)]),
                               lookup(7, 0, [context2(G('e')[0], {G('g')[0]: 1}, {0: [([1], [(1, 0)])]})])], [1]),
        'ctx3-iso': case('ef', [lookup(1, 0, [single_pos(G('f'), 40, 60)]),
                               lookup(7, 0, [context3([G('e'), G('f')], [(1, 0)])])], [1]),
        'chain1-iso': case('bjcd', [lookup(1, 0, [single_pos(G('j'), -25, 35)]),
                                   lookup(8, 0, [chain1(G('j')[0], [([G('b')[0]], [G('c')[0]], [G('d')[0]], [(0, 0)])])])], [1]),
        'chain2-iso': case('ehif', [lookup(1, 0, [single_pos(G('h'), -25, 35)]),
                                   lookup(8, 0, [chain2(G('h')[0], {G('e')[0]: 1}, {G('i')[0]: 1}, {G('f')[0]: 1},
                                                        {0: [([1], [1], [1], [(0, 0)])]})])], [1]),
        'chain3-iso': case('ghi', [lookup(1, 0, [single_pos(G('h'), -25, 35)]),
                                  lookup(8, 0, [chain3([G('g')], [G('h')], [G('i')], [(0, 0)])])], [1]),
        'marklig-multi': case('abde', [lookup(5, 0, [marklig_table([(G('d')[0], 0, anchor(0, 400)), (G('e')[0], 0, anchor(0, 450))],
                                                                     [(G('c')[0], [[anchor(100, 500)], [anchor(300, 600)]])], 1)])], [0],
                              gdef_table=gdef({G('a')[0]: 1, G('b')[0]: 1, G('c')[0]: 2, G('d')[0]: 3, G('e')[0]: 3}),
                              gp_feats=[('mark', [0])], tag='mark',
                              gsubs=[lookup(4, 0, [ligature_subst(G('a')[0], [([G('b')[0]], G('c')[0])])])], gsubfeats=[0], gsubtag='liga'),
        'markmark-stack': case('abc', [lookup(4, 0, [markbase_multi([(G('b')[0], 0, anchor(0, 400))], [(G('a')[0], [anchor(50, 500)])], 1)]),
                                       lookup(6, 0, [markbase_multi([(G('c')[0], 0, anchor(0, 300))], [(G('b')[0], [anchor(200, 700)])], 1)])], [0, 1],
                              gdef_table=gdef({G('a')[0]: 1, G('b')[0]: 3, G('c')[0]: 3}),
                              gp_feats=[('mark', [0]), ('mkmk', [1])], tag='mark'),
        'markbase-stack': case('abc', [lookup(4, 0, [markbase_multi([(G('b')[0], 0, anchor(0, 400)), (G('c')[0], 0, anchor(0, 300))],
                                                                    [(G('a')[0], [anchor(50, 500)])], 1)])], [0],
                              gdef_table=gdef({G('a')[0]: 1, G('b')[0]: 3, G('c')[0]: 3}), gp_feats=[('mark', [0])], tag='mark'),
        'anchor2-mark': case('ab', [lookup(4, 0, [markbase_multi([(G('b')[0], 0, anchor2(10, 400, 2))], [(G('a')[0], [anchor(50, 500)])], 1)])], [0],
                            gdef_table=gdef({G('a')[0]: 1, G('b')[0]: 3}), gp_feats=[('mark', [0])], tag='mark'),
        'anchor3-mark': case('ab', [lookup(4, 0, [markbase_multi([(G('b')[0], 0, anchor3(10, 400))], [(G('a')[0], [anchor3(50, 500)])], 1)])], [0],
                            gdef_table=gdef({G('a')[0]: 1, G('b')[0]: 3}), gp_feats=[('mark', [0])], tag='mark'),
        'class1-mark': case('ab', [lookup(4, 0, [markbase_multi([(G('b')[0], 1, anchor(0, 400))], [(G('a')[0], [anchor(11, 501), anchor(50, 500)])], 2)])], [0],
                           gdef_table=gdef({G('a')[0]: 1, G('b')[0]: 3}), gp_feats=[('mark', [0])], tag='mark'),
        'gsub-ctx1-iso': case('ab', [], [], tag='gsub',
                             gsubs=[lookup(1, 0, [single_subst([(G('b')[0], G('e')[0])])]),
                                    lookup(5, 0, [context1(G('a')[0], [(G('b'), [(1, 0)])])])], gsubfeats=[1]),
        'gsub-ctx2-iso': case('ab', [], [], tag='gsub',
                             gsubs=[lookup(1, 0, [single_subst([(G('b')[0], G('e')[0])])]),
                                    lookup(5, 0, [context2(G('a')[0], {G('b')[0]: 1}, {0: [([1], [(1, 0)])]})])], gsubfeats=[1]),
        'gsub-ctx3-iso': case('ab', [], [], tag='gsub',
                             gsubs=[lookup(1, 0, [single_subst([(G('b')[0], G('e')[0])])]),
                                    lookup(5, 0, [context3([G('a'), G('b')], [(1, 0)])])], gsubfeats=[1]),
        'gsub-chain1-iso': case('cab', [], [], tag='gsub',
                               gsubs=[lookup(1, 0, [single_subst([(G('a')[0], G('e')[0])])]),
                                      lookup(6, 0, [chain1(G('a')[0], [([G('c')[0]], [], [G('b')[0]], [(0, 0)])])])], gsubfeats=[1]),
        'gsub-chain2-iso': case('cab', [], [], tag='gsub',
                               gsubs=[lookup(1, 0, [single_subst([(G('a')[0], G('e')[0])])]),
                                      lookup(6, 0, [chain2(G('a')[0], {G('c')[0]: 1}, {}, {G('b')[0]: 1}, {0: [([1], [], [1], [(0, 0)])]})])], gsubfeats=[1]),
        'gsub-chain3-iso': case('cab', [], [], tag='gsub',
                               gsubs=[lookup(1, 0, [single_subst([(G('a')[0], G('e')[0])])]),
                                      lookup(6, 0, [chain3([G('c')], [G('a')], [G('b')], [(0, 0)])])], gsubfeats=[1]),
        'gsub-single-fmt1': case('a', [], [], tag='gsub',
                                gsubs=[lookup(1, 0, [single_subst_fmt1(G('a')[0], 2)])], gsubfeats=[0]),
        'gsub-ext-single': case('a', [], [], tag='gsub',
                                gsubs=[lookup(7, 0, [extension(1, single_subst([(G('a')[0], G('d')[0])]))])], gsubfeats=[0]),
        'gsub-lig-mark': case('a\u0301b', [], [], tag='gsub', cpmap={0x61: G('a')[0], 0x301: G('b')[0], 0x62: G('c')[0]},
                             gdef_table=gdef({G('a')[0]: 1, G('b')[0]: 3, G('c')[0]: 1, G('e')[0]: 2}),
                             gsubs=[lookup(4, 8, [ligature_subst(G('a')[0], [([G('c')[0]], G('e')[0])])])], gsubfeats=[0], gsubtag='liga'),
        'gsub-init-synth': case('ab', [], [], tag='gsub',
                               gsubs=[lookup(1, 0, [single_subst([(G('a')[0], G('d')[0])])])], gsubfeats=[0], gsubtag='init'),
        'gsub-medi-synth': case('abc', [], [], tag='gsub',
                               gsubs=[lookup(1, 0, [single_subst([(G('b')[0], G('e')[0])])])], gsubfeats=[0], gsubtag='medi'),
        'gsub-fina-synth': case('abc', [], [], tag='gsub',
                               gsubs=[lookup(1, 0, [single_subst([(G('c')[0], G('f')[0])])])], gsubfeats=[0], gsubtag='fina'),
        'markmark-solo': case('abc', [lookup(6, 0, [markbase_multi([(G('c')[0], 0, anchor(0, 300))], [(G('b')[0], [anchor(200, 700)])], 1)])], [0],
                              gdef_table=gdef({G('a')[0]: 1, G('b')[0]: 3, G('c')[0]: 3}),
                              gp_feats=[('mkmk', [0])], tag='mark'),
        'markbase-stack2': case('abc', [lookup(4, 0, [markbase_multi([(G('c')[0], 0, anchor(0, 300))], [(G('a')[0], [anchor(50, 500)])], 1)])], [0],
                              gdef_table=gdef({G('a')[0]: 1, G('b')[0]: 3, G('c')[0]: 3}), gp_feats=[('mark', [0])], tag='mark'),
        'marklig-direct': case('ade', [lookup(5, 0, [marklig_table([(G('d')[0], 0, anchor(0, 400)), (G('e')[0], 0, anchor(0, 450))],
                                                                     [(G('c')[0], [[anchor(100, 500)], [anchor(300, 600)]])], 1)])], [0],
                              gdef_table=gdef({G('c')[0]: 2, G('d')[0]: 3, G('e')[0]: 3}),
                              gp_feats=[('mark', [0])], tag='mark', cpmap={0x61: G('c')[0], 0x64: G('d')[0], 0x65: G('e')[0]}),
        'gsub-lig-simple': case('ab', [], [], tag='gsub',
                               gsubs=[lookup(4, 0, [ligature_subst(G('a')[0], [([G('b')[0]], G('c')[0])])])], gsubfeats=[0], gsubtag='liga'),
        'gsub-locl-synth': case('abc', [], [], tag='gsub',
                               gsubs=[lookup(1, 0, [single_subst([(G('b')[0], G('e')[0])])])], gsubfeats=[0], gsubtag='locl'),
        'gpos-ext-context2': case('eg', [lookup(1, 0, [single_pos(G('g'), 40, 60)]),
                                        lookup(9, 0, [extension(7, context2(G('e')[0], {G('g')[0]: 1}, {0: [([1], [(1, 0)])]}))])], [0, 1]),
        'gpos-ext-chain2': case('ehif', [lookup(1, 0, [single_pos(G('h'), -25, 35)]),
                                         lookup(9, 0, [extension(8, chain2(G('h')[0], {G('e')[0]: 1}, {G('i')[0]: 1}, {G('f')[0]: 1},
                                                                          {0: [([1], [1], [1], [(0, 0)])]}))])], [0, 1]),
        'gpos-ext-markbase': case('ab', [lookup(9, 0, [extension(4, markbase(G('b')[0], G('a')[0], (0, 400), (50, 500)))])],
                                  [0], gdef_table=gdef({G('a')[0]: 1, G('b')[0]: 3}), tag='mark'),
        'gsub-ext-multiple': case('a', [], [], tag='gsub',
                                  gsubs=[lookup(7, 0, [extension(2, multiple_subst([(G('a')[0], [G('d')[0], G('e')[0]])]))])], gsubfeats=[0]),
        'gsub-ext-context2': case('ab', [], [], tag='gsub',
                                  gsubs=[lookup(1, 0, [single_subst([(G('b')[0], G('e')[0])])]),
                                         lookup(7, 0, [extension(5, context2(G('a')[0], {G('b')[0]: 1}, {0: [([1], [(1, 0)])]}))])], gsubfeats=[1]),
        'gsub-ext-lig': case('ab', [], [], tag='gsub',
                             gsubs=[lookup(7, 0, [extension(4, ligature_subst(G('a')[0], [([G('b')[0]], G('c')[0])]))])], gsubfeats=[0], gsubtag='liga'),
        'gsub-ctx1-2rec': case('ab', [], [], tag='gsub',
                              gsubs=[lookup(1, 0, [single_subst([(G('a')[0], G('d')[0])])]),
                                     lookup(1, 0, [single_subst([(G('b')[0], G('e')[0])])]),
                                     lookup(5, 0, [context1(G('a')[0], [(G('b'), [(0, 0), (1, 1)])])])], gsubfeats=[2]),
        'gsub-chain1-2rec': case('cab', [], [], tag='gsub',
                                gsubs=[lookup(1, 0, [single_subst([(G('a')[0], G('d')[0])])]),
                                       lookup(1, 0, [single_subst([(G('b')[0], G('e')[0])])]),
                                       lookup(6, 0, [chain1(G('a')[0], [([G('c')[0]], [], [], [(0, 0), (1, 1)])])])], gsubfeats=[2]),
    }

if __name__ == '__main__':
    outdir = sys.argv[1] if len(sys.argv) > 1 else '.'
    import os
    os.makedirs(outdir, exist_ok=True)
    manifest = []
    for name, c in cases().items():
        text = c['text']
        ftag = c.get('tag', 'kern')
        data = build_font(c['lookups'], c['features'], c.get('gdef'), 'rlig' if ftag == 'gsub' else ftag, c.get('outlines'),
                          c.get('gsubs'), c.get('gsubfeats'), c.get('gsubtag', 'rlig'), c.get('gp_feats'))
        if ftag == 'gsub' and c.get('gsubs') is None:
            data = rename_tag(data, 'GPOS', 'GSUB')
        if c.get('cpmap'):
            data = retable(data, cmap4(list(c['cpmap'].items())))
        if c.get('cp'):
            data = retable(data, cmap4([(0x61, G('a')[0]), (c['cp'], G('b')[0])]))
            text = 'a' + chr(c['cp'])
        fn = name + '.ttf'
        open(os.path.join(outdir, fn), 'wb').write(data)
        if c.get('probe', True):
            manifest.append('%s\t%s' % (fn, text))
        print('%s %d bytes' % (fn, len(data)))
    open(os.path.join(outdir, 'cases.txt'), 'w').write('\n'.join(manifest) + '\n')
