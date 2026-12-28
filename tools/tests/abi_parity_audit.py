#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""ABI parity audit for AppKit, Foundation, and QuartzCore against macOS.

Compares:
  1. Objective-C method type encodings of built arm64 frameworks against the
     host macOS runtime, restricted to methods declared in the macOS SDK
     public headers. Compares size and kind (integer, float, struct, pointer,
     object, etc.) of return values and every argument (including pointees).
  2. Exported string (NSString *const / CFStringRef) and numeric constants
     declared in the macOS SDK headers against host macOS runtime values.

Usage:
  abi_parity_audit.py --sysroot <arm64-sysroot> [--mode all|methods|constants]
                      [--sdk <MacOSX.sdk>]
                      [--method-allowlist <file>] [--const-allowlist <file>]
                      [--save-methods <file>] [--save-constants <file>]
                      [--json <file>]
"""
import argparse
import json
import math
import os
import re
import struct
import subprocess
import sys
import tempfile


FRAMEWORKS = ("Foundation", "AppKit", "QuartzCore")

# Built arm64 binaries to scan. AppKit re-exports UIFoundation & CoreAutoLayout;
# Foundation re-exports CoreAutoLayout.
SYSROOT_BINARIES = [
    ("Foundation", "System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"),
    ("Foundation", "System/Library/PrivateFrameworks/CoreAutoLayout.framework/Versions/A/CoreAutoLayout"),
    ("AppKit", "System/Library/Frameworks/AppKit.framework/Versions/C/AppKit"),
    ("AppKit", "System/Library/PrivateFrameworks/UIFoundation.framework/Versions/A/UIFoundation"),
    ("QuartzCore", "System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore"),
]


# ============================================================================
# 1. Objective-C Type Encoding Parser (LP64 arm64)
# ============================================================================
QUALIFIERS = set("rnNoORVj")

PRIMITIVE_TYPES = {
    "c": ("integer", 1),   # char / signed char
    "C": ("integer", 1),   # unsigned char
    "B": ("integer", 1),   # _Bool / BOOL on arm64
    "s": ("integer", 2),   # short
    "S": ("integer", 2),   # unsigned short
    "i": ("integer", 4),   # int
    "I": ("integer", 4),   # unsigned int
    "l": ("integer", 4),   # legacy 32-bit long in ObjC encoding
    "L": ("integer", 4),   # legacy 32-bit unsigned long
    "q": ("integer", 8),   # long / long long / NSInteger (LP64)
    "Q": ("integer", 8),   # unsigned long / NSUInteger (LP64)
    "t": ("integer", 16),  # __int128
    "T": ("integer", 16),  # unsigned __int128
    "f": ("float", 4),     # float
    "d": ("float", 8),     # double / CGFloat (LP64)
    "D": ("float", 16),    # long double
    "v": ("void", 0),      # void
    "@": ("object", 8),    # id / object / block (@?)
    "#": ("class", 8),     # Class
    ":": ("sel", 8),       # SEL
    "*": ("pointer", 8),   # char *
    "?": ("unknown", 8),   # unknown / function pointer
}


def _align_up(offset, align):
    if align <= 1:
        return offset
    return (offset + align - 1) & ~(align - 1)


def parse_one_type(enc, idx):
    """Parse one ObjC type encoding starting at idx.

    Returns (type_desc, next_idx), where type_desc is a dict:
      kind: 'integer'|'float'|'struct'|'union'|'array'|'pointer'|'object'|'class'|'sel'|'void'|'bitfield'|'unknown'
      size: byte size on LP64 arm64
      align: alignment on LP64 arm64
      raw: raw encoding slice (without qualifiers/offsets)
      pointee: type_desc (for '^T')
      fields: list of type_desc (for structs/unions)
    """
    n = len(enc)
    while idx < n and enc[idx] in QUALIFIERS:
        idx += 1
    if idx >= n:
        return {"kind": "unknown", "size": 0, "align": 1, "raw": ""}, idx

    ch = enc[idx]
    if ch == "@":
        if idx + 1 < n and enc[idx + 1] == "?":
            # Block type @? (possibly followed by <...> extended block signature)
            end = idx + 2
            if end < n and enc[end] == "<":
                depth = 1
                end += 1
                while end < n and depth > 0:
                    if enc[end] == "<":
                        depth += 1
                    elif enc[end] == ">":
                        depth -= 1
                    end += 1
            return {"kind": "object", "size": 8, "align": 8, "raw": "@?"}, end
        if idx + 1 < n and enc[idx + 1] == '"':
            end = enc.find('"', idx + 2)
            end = (end + 1) if end != -1 else n
            return {"kind": "object", "size": 8, "align": 8, "raw": "@"}, end
        return {"kind": "object", "size": 8, "align": 8, "raw": "@"}, idx + 1

    if ch == "^":
        pointee, nxt = parse_one_type(enc, idx + 1)
        return {
            "kind": "pointer",
            "size": 8,
            "align": 8,
            "raw": "^" + pointee["raw"],
            "pointee": pointee,
        }, nxt

    if ch == "*":
        return {
            "kind": "pointer",
            "size": 8,
            "align": 8,
            "raw": "*",
            "pointee": {"kind": "integer", "size": 1, "align": 1, "raw": "c"},
        }, idx + 1

    if ch == "{":
        # Struct: {name=fields...} or {name}
        start = idx
        idx += 1
        eq_pos = -1
        depth = 1
        scan = idx
        while scan < n and depth > 0:
            c = enc[scan]
            if c == "{":
                depth += 1
            elif c == "}":
                depth -= 1
            elif c == "=" and depth == 1 and eq_pos == -1:
                eq_pos = scan
            scan += 1
        end = scan
        if eq_pos == -1:
            # Opaque struct (e.g. {_NSZone=}? No, {_NSZone} without =)
            return {"kind": "struct", "size": -1, "align": 1, "raw": enc[start:end], "fields": None}, end
        fields = []
        pos = eq_pos + 1
        while pos < end - 1:
            # Skip optional field name "foo"
            if enc[pos] == '"':
                q = enc.find('"', pos + 1)
                if q != -1 and q < end - 1:
                    pos = q + 1
                    continue
            fdesc, pos = parse_one_type(enc, pos)
            fields.append(fdesc)
        # Compute LP64 struct size and alignment
        offset = 0
        max_align = 1
        known = True
        for f in fields:
            if f["size"] < 0:
                known = False
                break
            fa = max(1, f["align"])
            max_align = max(max_align, fa)
            offset = _align_up(offset, fa) + f["size"]
        total_size = _align_up(offset, max_align) if known else -1
        return {
            "kind": "struct",
            "size": total_size,
            "align": max_align,
            "raw": enc[start:end],
            "fields": fields,
        }, end

    if ch == "(":
        # Union: (name=fields...)
        start = idx
        idx += 1
        eq_pos = -1
        depth = 1
        scan = idx
        while scan < n and depth > 0:
            c = enc[scan]
            if c == "(":
                depth += 1
            elif c == ")":
                depth -= 1
            elif c == "=" and depth == 1 and eq_pos == -1:
                eq_pos = scan
            scan += 1
        end = scan
        if eq_pos == -1:
            return {"kind": "union", "size": -1, "align": 1, "raw": enc[start:end], "fields": None}, end
        fields = []
        pos = eq_pos + 1
        while pos < end - 1:
            if enc[pos] == '"':
                q = enc.find('"', pos + 1)
                if q != -1 and q < end - 1:
                    pos = q + 1
                    continue
            fdesc, pos = parse_one_type(enc, pos)
            fields.append(fdesc)
        max_size = 0
        max_align = 1
        for f in fields:
            if f["size"] > max_size:
                max_size = f["size"]
            max_align = max(max_align, f["align"])
        total_size = _align_up(max_size, max_align)
        return {
            "kind": "union",
            "size": total_size,
            "align": max_align,
            "raw": enc[start:end],
            "fields": fields,
        }, end

    if ch == "[":
        # Array: [countType]
        start = idx
        idx += 1
        num_start = idx
        while idx < n and enc[idx].isdigit():
            idx += 1
        count = int(enc[num_start:idx]) if idx > num_start else 0
        elem, idx = parse_one_type(enc, idx)
        if idx < n and enc[idx] == "]":
            idx += 1
        sz = (count * elem["size"]) if elem["size"] >= 0 else -1
        return {
            "kind": "array",
            "size": sz,
            "align": elem["align"],
            "raw": enc[start:idx],
            "count": count,
            "elem": elem,
        }, idx

    if ch == "b":
        # Bitfield: b<bits>
        start = idx
        idx += 1
        num_start = idx
        while idx < n and enc[idx].isdigit():
            idx += 1
        bits = int(enc[num_start:idx]) if idx > num_start else 0
        return {
            "kind": "bitfield",
            "size": (bits + 7) // 8,
            "align": 1,
            "raw": enc[start:idx],
        }, idx

    if ch in PRIMITIVE_TYPES:
        kind, size = PRIMITIVE_TYPES[ch]
        return {"kind": kind, "size": size, "align": max(1, min(size, 8)), "raw": ch}, idx + 1

    return {"kind": "unknown", "size": -1, "align": 1, "raw": ch}, idx + 1


def parse_method_encoding(enc):
    """Parse full method type encoding into [ret_type, arg0(self), arg1(_cmd), arg2, ...]."""
    types = []
    idx = 0
    n = len(enc)
    while idx < n:
        t, idx = parse_one_type(enc, idx)
        types.append(t)
        # Skip stack/frame offset digits (and optional negative sign)
        if idx < n and enc[idx] == "-":
            idx += 1
        while idx < n and enc[idx].isdigit():
            idx += 1
    return types


def flatten_struct_fields(t):
    """Flatten nested struct fields into a list of (kind, size) leaves."""
    if t["kind"] == "struct" and t.get("fields") is not None:
        out = []
        for f in t["fields"]:
            out.extend(flatten_struct_fields(f))
        return out
    if t["kind"] == "array" and t.get("elem") is not None:
        elem_flat = flatten_struct_fields(t["elem"])
        return elem_flat * t.get("count", 0)
    return [(t["kind"], t["size"])]


def types_compatible(mac_t, eden_t, is_pointee=False):
    """Compare two parsed type descriptors by size and kind.

    Returns (ok: bool, reason: str).
    """
    mk, ms = mac_t["kind"], mac_t["size"]
    ek, es = eden_t["kind"], eden_t["size"]

    # Treat object / class / id as compatible with each other (all 8-byte ObjC pointers)
    if mk in ("object", "class") and ek in ("object", "class"):
        return True, ""

    # Pointer comparison
    if mk == "pointer" and ek == "pointer":
        mp = mac_t.get("pointee")
        ep = eden_t.get("pointee")
        if mp and ep:
            # void * (^v) or opaque struct pointer (^{Foo=}) matches any pointer
            if mp["kind"] == "void" or ep["kind"] == "void":
                return True, ""
            if mp["kind"] == "struct" and (mp.get("fields") is None or mp["size"] <= 0):
                return True, ""
            if ep["kind"] == "struct" and (ep.get("fields") is None or ep["size"] <= 0):
                return True, ""
            if mp["kind"] == "unknown" or ep["kind"] == "unknown":
                return True, ""
            ok, sub = types_compatible(mp, ep, is_pointee=True)
            if not ok:
                return False, f"pointee mismatch ({mac_t['raw']} vs {eden_t['raw']}: {sub})"
        return True, ""

    # On arm64, BOOL is 'B' (1 byte) or 'c' (1 byte) — both integer size 1.
    if mk != ek:
        return False, f"kind {mk}({ms}B, {mac_t['raw']}) vs {ek}({es}B, {eden_t['raw']})"

    if ms != es:
        return False, f"size {mk}({ms}B, {mac_t['raw']}) vs {ek}({es}B, {eden_t['raw']})"

    if mk == "struct" and mac_t.get("fields") is not None and eden_t.get("fields") is not None:
        mf = flatten_struct_fields(mac_t)
        ef = flatten_struct_fields(eden_t)
        if mf != ef:
            return False, f"struct layout {mac_t['raw']} vs {eden_t['raw']}"

    return True, ""


def compare_method_encodings(mac_enc, eden_enc):
    """Compare return type and all explicit args (skipping self/@ and _cmd/:)."""
    mt = parse_method_encoding(mac_enc)
    et = parse_method_encoding(eden_enc)
    if len(mt) < 3 or len(et) < 3:
        return False, f"malformed encoding mac={mac_enc} eden={eden_enc}"
    if len(mt) != len(et):
        return False, f"arity {len(mt)-3} vs {len(et)-3} (mac={mac_enc} eden={eden_enc})"

    diffs = []
    ok, reason = types_compatible(mt[0], et[0])
    if not ok:
        diffs.append(f"ret: {reason}")
    for i in range(3, len(mt)):
        ok, reason = types_compatible(mt[i], et[i])
        if not ok:
            diffs.append(f"arg{i-3}: {reason}")
    if diffs:
        return False, "; ".join(diffs)
    return True, ""


# ============================================================================
# 2. macOS SDK Header Parser (via clang -E)
# ============================================================================
NUMERIC_BASE_TYPES = {
    "char": ("int8", 1),
    "signed char": ("int8", 1),
    "unsigned char": ("uint8", 1),
    "short": ("int16", 2),
    "signed short": ("int16", 2),
    "unsigned short": ("uint16", 2),
    "int": ("int32", 4),
    "signed int": ("int32", 4),
    "signed": ("int32", 4),
    "unsigned int": ("uint32", 4),
    "unsigned": ("uint32", 4),
    "long": ("int64", 8),
    "signed long": ("int64", 8),
    "unsigned long": ("uint64", 8),
    "long long": ("int64", 8),
    "signed long long": ("int64", 8),
    "unsigned long long": ("uint64", 8),
    "float": ("float32", 4),
    "double": ("float64", 8),
    "_Bool": ("uint8", 1),
    "BOOL": ("int8", 1),
    "NSInteger": ("int64", 8),
    "NSUInteger": ("uint64", 8),
    "CGFloat": ("float64", 8),
    "NSTimeInterval": ("float64", 8),
    "CFTimeInterval": ("float64", 8),
    "int32_t": ("int32", 4),
    "uint32_t": ("uint32", 4),
    "int64_t": ("int64", 8),
    "uint64_t": ("uint64", 8),
    "int16_t": ("int16", 2),
    "uint16_t": ("uint16", 2),
    "int8_t": ("int8", 1),
    "uint8_t": ("uint8", 1),
    "SInt32": ("int32", 4),
    "UInt32": ("uint32", 4),
}


def strip_attributes(s):
    """Remove __attribute__((...)) and common qualifiers from a declaration string."""
    # Iteratively strip __attribute__((...))
    out = []
    i = 0
    n = len(s)
    while i < n:
        idx = s.find("__attribute__", i)
        if idx == -1:
            out.append(s[i:])
            break
        out.append(s[i:idx])
        p = s.find("(", idx)
        if p == -1:
            break
        depth = 0
        j = p
        while j < n:
            if s[j] == "(":
                depth += 1
            elif s[j] == ")":
                depth -= 1
                if depth == 0:
                    j += 1
                    break
            j += 1
        i = j
    res = "".join(out)
    res = re.sub(r"\b(__nullable|__nonnull|_Nullable|_Nonnull|_Null_unspecified|__kindof|nullable|nonnull|null_unspecified|null_resettable|__unsafe_unretained|__strong|__weak|__autoreleasing|__bridge|__deprecated|const|volatile|restrict|oneway|in|out|inout|bycopy|byref)\b", " ", res)
    return " ".join(res.split())


def extract_selector_from_method_decl(decl):
    """Extract selector string from an ObjC method declaration starting with - or +."""
    # Strip leading - / + and return type (...)
    s = decl.strip()
    if not s or s[0] not in "-+":
        return None
    is_class = (s[0] == "+")
    s = s[1:].strip()
    if s.startswith("("):
        depth = 0
        i = 0
        while i < len(s):
            if s[i] == "(":
                depth += 1
            elif s[i] == ")":
                depth -= 1
                if depth == 0:
                    s = s[i + 1:].strip()
                    break
            i += 1
    # Remove trailing ; and __attribute__((...))
    s = s.rstrip(";").strip()
    s = strip_attributes(s)
    if ":" not in s:
        m = re.match(r"([A-Za-z_][A-Za-z0-9_]*)", s)
        if not m:
            return None
        return (is_class, m.group(1))
    # Multi-argument selector: collect every identifier immediately before ':'
    # outside of parentheses (types) and angle brackets (generics).
    parts = []
    depth_p = 0
    depth_a = 0
    tok = []
    i = 0
    while i < len(s):
        c = s[i]
        if c == "(":
            depth_p += 1
            tok = []
        elif c == ")":
            depth_p = max(0, depth_p - 1)
            tok = []
        elif c == "<" and depth_p == 0:
            depth_a += 1
        elif c == ">" and depth_p == 0:
            depth_a = max(0, depth_a - 1)
        elif depth_p == 0 and depth_a == 0:
            if c == ":":
                word = "".join(tok).strip()
                # If multiple words before ':', take last identifier (after previous param name)
                words = re.findall(r"[A-Za-z_][A-Za-z0-9_]*", word)
                parts.append((words[-1] if words else "") + ":")
                tok = []
            elif c == ",":
                # Variadic ", ..."
                break
            else:
                tok.append(c)
        i += 1
    sel = "".join(parts)
    return (is_class, sel) if sel else None


def extract_property_selectors(decl):
    """Extract (is_class, selector) pairs from an @property declaration."""
    s = decl.strip()
    if not s.startswith("@property"):
        return []
    s = s[len("@property"):].strip()
    attrs = ""
    if s.startswith("("):
        depth = 0
        i = 0
        while i < len(s):
            if s[i] == "(":
                depth += 1
            elif s[i] == ")":
                depth -= 1
                if depth == 0:
                    attrs = s[1:i]
                    s = s[i + 1:].strip()
                    break
            i += 1
    attr_list = [a.strip() for a in attrs.split(",") if a.strip()]
    is_class = "class" in attr_list
    readonly = "readonly" in attr_list
    getter = None
    setter = None
    for a in attr_list:
        if a.startswith("getter="):
            getter = a.split("=", 1)[1].strip()
        elif a.startswith("setter="):
            setter = a.split("=", 1)[1].strip()

    s = strip_attributes(s.rstrip(";").strip())
    # Handle block property: ret (^propName)(args)
    bm = re.search(r"\(\s*\^\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)", s)
    if bm:
        name = bm.group(1)
    else:
        # Remove trailing array brackets if any
        s = re.sub(r"\[[^\]]*\]$", "", s).strip()
        ids = re.findall(r"[A-Za-z_][A-Za-z0-9_]*", s)
        if not ids:
            return []
        name = ids[-1]

    g = getter or name
    out = [(is_class, g)]
    if not readonly:
        st = setter or ("set" + name[0].upper() + name[1:] + ":")
        out.append((is_class, st))
    return out


def parse_sdk_headers(sdk_path):
    """Preprocess Foundation, AppKit, and QuartzCore SDK headers and extract:
      - sdk_methods_by_owner: dict[class_or_proto, set[(is_class, sel)]]
      - sdk_classes: dict[class_name, framework]
      - sdk_constants: dict[symbol_name, dict(framework, kind, ctype, size)]
    """
    src = (
        "#import <Foundation/Foundation.h>\n"
        "#import <AppKit/AppKit.h>\n"
        "#import <QuartzCore/QuartzCore.h>\n"
    )
    cmd = [
        "xcrun", "--sdk", "macosx", "clang", "-arch", "arm64",
        "-isysroot", sdk_path, "-E", "-x", "objective-c", "-"
    ]
    proc = subprocess.run(cmd, input=src, text=True, capture_output=True)
    if proc.returncode != 0:
        sys.exit(f"clang -E failed on SDK headers:\n{proc.stderr[:1000]}")

    # Track typedef aliases across ALL included headers (so NSNotificationName, CGFloat, etc. resolve)
    string_typedefs = {"NSString", "CFStringRef"}
    numeric_typedefs = dict(NUMERIC_BASE_TYPES)

    sdk_methods_by_owner = {}
    sdk_classes = {}
    sdk_constants = {}

    cur_fw = None
    in_owner = None  # current @interface / @protocol name
    in_brace_depth = 0  # skip ivar blocks { ... } and inline function bodies { ... }
    buf = ""

    linemarker_re = re.compile(r'^#\s+\d+\s+"([^"]+)"')

    def fw_of_path(path):
        for fw in FRAMEWORKS:
            if f"/{fw}.framework/" in path and "/Headers/" in path:
                return fw
        return None

    def record_typedef(stmt):
        # Match simple typedefs like:
        #   typedef NSString * NSNotificationName;
        #   typedef double CGFloat;
        #   typedef float NSLayoutPriority;
        #   typedef NSInteger NSWindowLevel;
        clean = strip_attributes(stmt)
        if not clean.startswith("typedef "):
            return
        rest = clean[len("typedef "):].rstrip(";").strip()
        if "{" in rest or "(" in rest:
            return
        # String pointer typedef: NSString * Alias
        m = re.match(r"^(?:NSString|CFStringRef|[A-Za-z_][A-Za-z0-9_]*)\s*\*\s*([A-Za-z_][A-Za-z0-9_]*)$", rest)
        if m:
            base = rest.split("*")[0].strip()
            if base in string_typedefs:
                string_typedefs.add(m.group(1))
                return
        # Direct alias: typedef Base Alias
        parts = rest.split()
        if len(parts) >= 2:
            alias = parts[-1]
            base = " ".join(parts[:-1])
            if base in string_typedefs:
                string_typedefs.add(alias)
            elif base in numeric_typedefs:
                numeric_typedefs[alias] = numeric_typedefs[base]

    def process_extern(stmt, fw):
        clean = strip_attributes(stmt).rstrip(";").strip()
        if not clean.startswith("extern "):
            return
        rest = clean[len("extern "):].strip()
        # Skip extern "C", function prototypes, block vars
        if rest.startswith('"') or "(" in rest or "{" in rest:
            return
        # Handle array? Skip non-scalar arrays
        if "[" in rest:
            return
        # Extract variable name (last identifier)
        m = re.match(r"^(.*?)([A-Za-z_][A-Za-z0-9_]*)$", rest)
        if not m:
            return
        tpart = m.group(1).strip()
        name = m.group(2).strip()
        if not tpart or not name:
            return
        # Pointer to NSString / CFStringRef or string typedef
        if tpart.endswith("*"):
            base = tpart[:-1].strip()
            if base in string_typedefs:
                sdk_constants[name] = {"framework": fw, "kind": "string", "ctype": "NSString*", "size": 8}
                return
            return
        if tpart in string_typedefs:
            sdk_constants[name] = {"framework": fw, "kind": "string", "ctype": tpart, "size": 8}
            return
        if tpart in numeric_typedefs:
            nk, sz = numeric_typedefs[tpart]
            sdk_constants[name] = {"framework": fw, "kind": "number", "ctype": nk, "size": sz}
            return

    for raw_line in proc.stdout.splitlines():
        if raw_line.startswith("#"):
            lm = linemarker_re.match(raw_line)
            if lm:
                cur_fw = fw_of_path(lm.group(1))
            continue

        line = raw_line.strip()
        if not line:
            continue

        # Track typedefs globally (even from CoreGraphics/CoreFoundation) so types resolve
        if in_owner is None and in_brace_depth == 0 and line.startswith("typedef ") and line.endswith(";"):
            record_typedef(line)

        if cur_fw is None:
            continue

        # Track brace depth for ivar blocks / inline functions / enums / structs
        if in_brace_depth > 0:
            in_brace_depth += line.count("{") - line.count("}")
            if in_brace_depth < 0:
                in_brace_depth = 0
            continue

        if line.startswith("@end"):
            in_owner = None
            buf = ""
            continue

        if line.startswith("@interface ") or line.startswith("@protocol "):
            # Forward declarations end with ';' without opening an interface/protocol body
            if line.endswith(";") and ":" not in line and "(" not in line:
                continue
            m = re.match(r"^@(?:interface|protocol)\s+([A-Za-z_][A-Za-z0-9_]*)", line)
            if m:
                in_owner = m.group(1)
                if line.startswith("@interface "):
                    sdk_classes.setdefault(in_owner, cur_fw)
                sdk_methods_by_owner.setdefault(in_owner, set())
                if "{" in line:
                    in_brace_depth += line.count("{") - line.count("}")
            buf = ""
            continue

        if in_owner is not None:
            if line.startswith("{"):
                in_brace_depth += line.count("{") - line.count("}")
                continue
            if line.startswith("@optional") or line.startswith("@required") or line.startswith("@public") or line.startswith("@protected") or line.startswith("@private") or line.startswith("@package"):
                continue
            if buf:
                buf += " " + line
            elif line.startswith("-") or line.startswith("+") or line.startswith("@property"):
                buf = line
            else:
                continue
            if ";" in buf:
                stmt = buf.split(";", 1)[0] + ";"
                buf = ""
                if stmt.startswith("@property"):
                    for item in extract_property_selectors(stmt):
                        sdk_methods_by_owner[in_owner].add(item)
                elif stmt.startswith("-") or stmt.startswith("+"):
                    item = extract_selector_from_method_decl(stmt)
                    if item:
                        sdk_methods_by_owner[in_owner].add(item)
            continue

        # Outside @interface/@protocol: look for extern constants and multi-line typedefs
        if "{" in line:
            in_brace_depth += line.count("{") - line.count("}")
            buf = ""
            continue
        if buf:
            buf += " " + line
        elif line.startswith("extern ") or line.startswith("typedef "):
            buf = line
        else:
            continue
        if ";" in buf:
            stmt = buf.split(";", 1)[0] + ";"
            buf = ""
            if stmt.startswith("typedef "):
                record_typedef(stmt)
            elif stmt.startswith("extern "):
                process_extern(stmt, cur_fw)

    return sdk_methods_by_owner, sdk_classes, sdk_constants


# ============================================================================
# 3. EdenOS Built arm64 Framework Parser (otool -ov + Mach-O static reader)
# ============================================================================
def parse_eden_methods(binary_path):
    """Parse otool -ov output of an arm64 Mach-O binary.

    Returns dict[(class_name, is_class_method, selector)] = type_encoding.
    """
    out = subprocess.check_output(["otool", "-ov", binary_path], text=True, errors="replace")
    methods = {}

    section = None  # 'classlist' or 'catlist'
    cur_class = None
    in_meta = False
    in_method_list = False
    cur_is_class = False
    pending_name = None

    for line in out.splitlines():
        if "Contents of (" in line and "__objc_classlist" in line:
            section = "classlist"
            cur_class = None
            in_meta = False
            in_method_list = False
            continue
        if "Contents of (" in line and "__objc_catlist" in line:
            section = "catlist"
            cur_class = None
            in_meta = False
            in_method_list = False
            continue
        if "Contents of (" in line:
            section = None
            in_method_list = False
            continue

        if section == "classlist":
            if line.startswith("00") and "_OBJC_CLASS_$_" in line:
                cur_class = line.split("_OBJC_CLASS_$_", 1)[1].strip()
                in_meta = False
                in_method_list = False
                pending_name = None
                continue
            if line.strip() == "Meta Class":
                in_meta = True
                in_method_list = False
                pending_name = None
                continue
            # Class/metaclass baseMethods are indented 8 spaces (protocol lists are 16 spaces)
            if line.startswith("        baseMethods "):
                in_method_list = "0x0" not in line.split("baseMethods", 1)[1].strip().split()[0]
                cur_is_class = in_meta
                pending_name = None
                continue
            if line.startswith("        baseProtocols ") or line.startswith("        ivars ") or line.startswith("        baseProperties ") or line.startswith("        weakIvarLayout "):
                in_method_list = False
                pending_name = None
                continue
            if in_method_list:
                # Method entries are indented 12 spaces
                if line.startswith("            name "):
                    pending_name = line.split()[-1]
                elif line.startswith("            types ") and pending_name and cur_class:
                    enc = line.split()[-1]
                    methods[(cur_class, cur_is_class, pending_name)] = enc
                    pending_name = None

        elif section == "catlist":
            if line.startswith("    cls "):
                m = re.search(r"_OBJC_CLASS_\$_([A-Za-z0-9_]+)", line)
                cur_class = m.group(1) if m else None
                in_method_list = False
                pending_name = None
                continue
            if line.startswith("    instanceMethods "):
                in_method_list = not line.split("instanceMethods", 1)[1].strip().startswith("0x0")
                cur_is_class = False
                pending_name = None
                continue
            if line.startswith("    classMethods "):
                in_method_list = not line.split("classMethods", 1)[1].strip().startswith("0x0")
                cur_is_class = True
                pending_name = None
                continue
            if line.startswith("    protocols ") or line.startswith("    instanceProperties "):
                in_method_list = False
                pending_name = None
                continue
            if in_method_list:
                if line.startswith("        name "):
                    pending_name = line.split()[-1]
                elif line.startswith("        types ") and pending_name and cur_class:
                    enc = line.split()[-1]
                    methods[(cur_class, cur_is_class, pending_name)] = enc
                    pending_name = None

    return methods


class MachO64Reader:
    """Minimal 64-bit little-endian Mach-O reader for static constant decoding."""

    def __init__(self, path):
        self.path = path
        with open(path, "rb") as f:
            self.data = f.read()
        self.sections = []  # (segname, sectname, vmaddr, size, fileoff)
        self._parse_headers()
        self.symbols = self._load_exports()

    def _parse_headers(self):
        magic, _cputype, _cpusub, _filetype, ncmds, _sizeofcmds, _flags, _res = struct.unpack_from("<IIIIIIII", self.data, 0)
        if magic != 0xFEEDFACF:
            raise ValueError(f"Not a 64-bit Mach-O: {self.path}")
        off = 32
        for _ in range(ncmds):
            cmd, cmdsize = struct.unpack_from("<II", self.data, off)
            if cmd == 0x19:  # LC_SEGMENT_64
                segname = self.data[off + 8:off + 24].split(b"\x00", 1)[0].decode("ascii", "replace")
                nsects = struct.unpack_from("<I", self.data, off + 64)[0]
                soff = off + 72
                for _s in range(nsects):
                    sectname = self.data[soff:soff + 16].split(b"\x00", 1)[0].decode("ascii", "replace")
                    addr, size, fileoff = struct.unpack_from("<QQI", self.data, soff + 32)
                    self.sections.append((segname, sectname, addr, size, fileoff))
                    soff += 80
            off += cmdsize

    def _load_exports(self):
        syms = {}
        out = subprocess.check_output(["nm", "-gU", self.path], text=True, errors="replace")
        for line in out.splitlines():
            parts = line.split()
            if len(parts) >= 3 and parts[1] in ("D", "S", "B"):
                try:
                    addr = int(parts[0], 16)
                except ValueError:
                    continue
                name = parts[2]
                if name.startswith("_"):
                    syms[name[1:]] = (addr, parts[1])
        return syms

    def vm_to_fileoff(self, vmaddr):
        for seg, sect, addr, size, fileoff in self.sections:
            if addr <= vmaddr < addr + size:
                return fileoff + (vmaddr - addr), seg, sect
        return None, None, None

    def read_bytes(self, vmaddr, length):
        foff, _seg, _sect = self.vm_to_fileoff(vmaddr)
        if foff is None or foff + length > len(self.data):
            return None
        return self.data[foff:foff + length]

    def read_cfstring_constant(self, sym_name):
        """Decode an exported NSString *const / CFStringRef symbol statically."""
        if sym_name not in self.symbols:
            return None, "missing"
        addr, _stype = self.symbols[sym_name]
        raw_ptr = self.read_bytes(addr, 8)
        if not raw_ptr:
            return None, "unreadable"
        cfstr_addr = struct.unpack("<Q", raw_ptr)[0]
        if cfstr_addr == 0:
            return None, "dynamic_or_null"
        # Mask potential chained-fixup upper bits if present (raw vmaddr is < 0x100000000)
        cf_hdr = self.read_bytes(cfstr_addr, 32)
        if not cf_hdr:
            return None, "not_static_cfstring"
        _isa, flags, str_ptr, length = struct.unpack("<QQQQ", cf_hdr)
        # Standard CFConstantString flags: 0x07c8 (ASCII/UTF-8) or 0x07d0 (UTF-16)
        if (flags & 0xFF00) != 0x0700 or length > 65536:
            return None, f"non_cfstring_flags(0x{flags:x})"
        is_utf16 = bool(flags & 0x10)
        byte_len = length * 2 if is_utf16 else length
        sbytes = self.read_bytes(str_ptr, byte_len)
        if sbytes is None:
            return None, "unreadable_str_data"
        if is_utf16:
            return sbytes.decode("utf-16-le", "replace"), "ok"
        return sbytes.decode("utf-8", "replace"), "ok"

    def read_numeric_constant(self, sym_name, ctype, size):
        if sym_name not in self.symbols:
            return None, "missing"
        addr, _stype = self.symbols[sym_name]
        raw = self.read_bytes(addr, size)
        if not raw:
            return None, "unreadable"
        fmt_map = {
            "int8": "<b", "uint8": "<B",
            "int16": "<h", "uint16": "<H",
            "int32": "<i", "uint32": "<I",
            "int64": "<q", "uint64": "<Q",
            "float32": "<f", "float64": "<d",
        }
        val = struct.unpack(fmt_map[ctype], raw)[0]
        return val, "ok"


# ============================================================================
# 4. Host macOS Runtime Queriers (ObjC helpers compiled & run on host)
# ============================================================================
HOST_METHODS_OBJC = r"""
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>
#import <objc/runtime.h>
#import <stdio.h>
#import <string.h>

static void collect_protocols(Protocol *p, NSMutableSet *seen) {
    if (!p) return;
    NSString *name = [NSString stringWithUTF8String:protocol_getName(p)];
    if ([seen containsObject:name]) return;
    [seen addObject:name];
    unsigned int count = 0;
    Protocol * __unsafe_unretained *plist = protocol_copyProtocolList(p, &count);
    for (unsigned int i = 0; i < count; i++) {
        collect_protocols(plist[i], seen);
    }
    free(plist);
}

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        // Force framework classes to load
        [NSApplication class];
        [NSWindow class];
        [CALayer class];
        [NSObject class];

        char line[2048];
        while (fgets(line, sizeof(line), stdin)) {
            size_t len = strlen(line);
            while (len > 0 && (line[len-1] == '\n' || line[len-1] == '\r')) line[--len] = '\0';
            if (len == 0) continue;

            if (strncmp(line, "CHAIN\t", 6) == 0) {
                const char *cname = line + 6;
                Class cls = objc_getClass(cname);
                if (!cls) {
                    printf("CHAIN\t%s\tMISSING\n", cname);
                    continue;
                }
                NSMutableArray *supers = [NSMutableArray array];
                NSMutableSet *protos = [NSMutableSet set];
                Class cur = cls;
                while (cur) {
                    [supers addObject:[NSString stringWithUTF8String:class_getName(cur)]];
                    unsigned int pc = 0;
                    Protocol * __unsafe_unretained *plist = class_copyProtocolList(cur, &pc);
                    for (unsigned int i = 0; i < pc; i++) collect_protocols(plist[i], protos);
                    free(plist);
                    cur = class_getSuperclass(cur);
                }
                NSString *sstr = [supers componentsJoinedByString:@","];
                NSString *pstr = [[protos allObjects] componentsJoinedByString:@","];
                printf("CHAIN\t%s\t%s\t%s\n", cname, [sstr UTF8String], [pstr UTF8String]);
            } else if (strncmp(line, "METH\t", 5) == 0) {
                // METH\tClassName\t+|-\tselector
                char *p1 = line + 5;
                char *t1 = strchr(p1, '\t');
                if (!t1) continue;
                *t1 = '\0';
                char *p2 = t1 + 1;
                char *t2 = strchr(p2, '\t');
                if (!t2) continue;
                *t2 = '\0';
                char *selname = t2 + 1;

                Class cls = objc_getClass(p1);
                if (!cls) {
                    printf("METH\t%s\t%s\t%s\tNOCLASS\n", p1, p2, selname);
                    continue;
                }
                SEL sel = sel_registerName(selname);
                Method m = (p2[0] == '+') ? class_getClassMethod(cls, sel) : class_getInstanceMethod(cls, sel);
                if (!m) {
                    printf("METH\t%s\t%s\t%s\tNOMETH\n", p1, p2, selname);
                    continue;
                }
                const char *enc = method_getTypeEncoding(m);
                printf("METH\t%s\t%s\t%s\t%s\n", p1, p2, selname, enc ? enc : "");
            }
        }
    }
    return 0;
}
"""

HOST_CONSTANTS_OBJC = r"""
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>
#import <dlfcn.h>
#import <stdio.h>
#import <string.h>
#import <stdint.h>

static void print_hex(const char *s, size_t len) {
    for (size_t i = 0; i < len; i++) {
        printf("%02x", (unsigned char)s[i]);
    }
}

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        [NSApplication class];
        [CALayer class];
        [NSObject class];

        char line[1024];
        while (fgets(line, sizeof(line), stdin)) {
            size_t len = strlen(line);
            while (len > 0 && (line[len-1] == '\n' || line[len-1] == '\r')) line[--len] = '\0';
            if (len == 0) continue;
            // Format: KIND\tCTYPE\tSYMNAME
            char *t1 = strchr(line, '\t');
            if (!t1) continue;
            *t1 = '\0';
            char *ctype = t1 + 1;
            char *t2 = strchr(ctype, '\t');
            if (!t2) continue;
            *t2 = '\0';
            char *sym = t2 + 1;

            void *ptr = dlsym(RTLD_DEFAULT, sym);
            if (!ptr) {
                printf("CONST\t%s\tMISSING\n", sym);
                continue;
            }
            if (strcmp(line, "string") == 0) {
                NSString * __unsafe_unretained s = *(NSString * __unsafe_unretained *)ptr;
                if (!s) {
                    printf("CONST\t%s\tNULL\n", sym);
                } else {
                    NSData *d = [s dataUsingEncoding:NSUTF8StringEncoding];
                    printf("CONST\t%s\tSTR\t", sym);
                    print_hex((const char *)[d bytes], [d length]);
                    printf("\n");
                }
            } else if (strcmp(line, "number") == 0) {
                if (strcmp(ctype, "float64") == 0) {
                    double v = *(const double *)ptr;
                    printf("CONST\t%s\tNUM\t%.17g\n", sym, v);
                } else if (strcmp(ctype, "float32") == 0) {
                    float v = *(const float *)ptr;
                    printf("CONST\t%s\tNUM\t%.9g\n", sym, (double)v);
                } else if (strcmp(ctype, "int64") == 0) {
                    int64_t v = *(const int64_t *)ptr;
                    printf("CONST\t%s\tNUM\t%lld\n", sym, (long long)v);
                } else if (strcmp(ctype, "uint64") == 0) {
                    uint64_t v = *(const uint64_t *)ptr;
                    printf("CONST\t%s\tNUM\t%llu\n", sym, (unsigned long long)v);
                } else if (strcmp(ctype, "int32") == 0) {
                    int32_t v = *(const int32_t *)ptr;
                    printf("CONST\t%s\tNUM\t%d\n", sym, v);
                } else if (strcmp(ctype, "uint32") == 0) {
                    uint32_t v = *(const uint32_t *)ptr;
                    printf("CONST\t%s\tNUM\t%u\n", sym, v);
                } else if (strcmp(ctype, "int16") == 0) {
                    int16_t v = *(const int16_t *)ptr;
                    printf("CONST\t%s\tNUM\t%d\n", sym, (int)v);
                } else if (strcmp(ctype, "uint16") == 0) {
                    uint16_t v = *(const uint16_t *)ptr;
                    printf("CONST\t%s\tNUM\t%u\n", sym, (unsigned)v);
                } else if (strcmp(ctype, "int8") == 0) {
                    int8_t v = *(const int8_t *)ptr;
                    printf("CONST\t%s\tNUM\t%d\n", sym, (int)v);
                } else if (strcmp(ctype, "uint8") == 0) {
                    uint8_t v = *(const uint8_t *)ptr;
                    printf("CONST\t%s\tNUM\t%u\n", sym, (unsigned)v);
                } else {
                    printf("CONST\t%s\tUNKNOWN_CTYPE\n", sym);
                }
            }
        }
    }
    return 0;
}
"""


def compile_host_helper(src_code, tmpdir, name):
    mpath = os.path.join(tmpdir, f"{name}.m")
    bpath = os.path.join(tmpdir, name)
    with open(mpath, "w") as f:
        f.write(src_code)
    cmd = [
        "xcrun", "--sdk", "macosx", "clang", "-arch", "arm64", "-O2",
        "-fobjc-arc", "-framework", "Foundation", "-framework", "AppKit",
        "-framework", "QuartzCore", mpath, "-o", bpath,
    ]
    proc = subprocess.run(cmd, text=True, capture_output=True)
    if proc.returncode != 0:
        sys.exit(f"Failed to compile host helper {name}:\n{proc.stderr}")
    return bpath


def load_allowlist(path):
    """Load allowlist file where each non-empty, non-comment line is:
      <key> # <one-line reason>
    """
    entries = {}
    if not path or not os.path.exists(path):
        return entries
    with open(path, "r") as f:
        for lineno, raw in enumerate(f, 1):
            line = raw.strip()
            if not line or line.startswith("#"):
                continue
            if "#" not in line:
                sys.exit(f"Allowlist {path}:{lineno} missing '# <reason>': {line}")
            key, reason = line.split("#", 1)
            key = key.strip()
            reason = reason.strip()
            if not key or not reason:
                sys.exit(f"Allowlist {path}:{lineno} empty key or reason: {line}")
            entries[key] = reason
    return entries


# ============================================================================
# 5. Main Audit Runners
# ============================================================================
def run_methods_audit(sysroot, sdk_methods_by_owner, sdk_classes, tmpdir, allowlist):
    eden_methods = {}  # (cls, is_class, sel) -> (fw, enc)
    for fw, rel in SYSROOT_BINARIES:
        full = os.path.join(sysroot, rel)
        if not os.path.isfile(full):
            sys.exit(f"Missing arm64 framework binary: {full}")
        m = parse_eden_methods(full)
        for key, enc in m.items():
            eden_methods[key] = (fw, enc)

    # Query host macOS runtime for superclass/protocol chains of all classes in EdenOS
    helper = compile_host_helper(HOST_METHODS_OBJC, tmpdir, "host_methods_helper")
    eden_classes = sorted({k[0] for k in eden_methods.keys()})
    chain_input = "\n".join(f"CHAIN\t{c}" for c in eden_classes) + "\n"
    out = subprocess.check_output([helper], input=chain_input, text=True)

    # Map class -> set of owners (self + superclasses + adopted protocols)
    class_owners = {}
    for line in out.splitlines():
        parts = line.split("\t")
        if len(parts) >= 3 and parts[0] == "CHAIN":
            cname = parts[1]
            if parts[2] == "MISSING":
                continue
            owners = set(p for p in parts[2].split(",") if p)
            if len(parts) >= 4:
                owners.update(p for p in parts[3].split(",") if p)
            class_owners[cname] = owners

    # Filter EdenOS methods to those declared in macOS SDK headers on the class,
    # any superclass, or any adopted protocol.
    candidates = []
    for (cname, is_class, sel), (fw, eden_enc) in sorted(eden_methods.items()):
        owners = class_owners.get(cname)
        if not owners:
            continue
        # Only check classes that are in the macOS SDK (or subclasses of SDK classes)
        if not any(o in sdk_classes for o in owners):
            continue
        is_sdk_method = any((is_class, sel) in sdk_methods_by_owner.get(o, ()) for o in owners)
        if not is_sdk_method:
            continue
        # Attribute framework by SDK class if known, else binary framework
        attr_fw = sdk_classes.get(cname, fw)
        candidates.append((attr_fw, cname, is_class, sel, eden_enc))

    # Query host macOS runtime for the exact method type encoding of each candidate
    meth_input = "\n".join(
        f"METH\t{cname}\t{'+' if is_class else '-'}\t{sel}"
        for (_fw, cname, is_class, sel, _enc) in candidates
    ) + "\n"
    mout = subprocess.check_output([helper], input=meth_input, text=True)
    mac_encodings = {}
    for line in mout.splitlines():
        parts = line.split("\t")
        if len(parts) == 5 and parts[0] == "METH":
            cname, kind_ch, sel, enc = parts[1], parts[2], parts[3], parts[4]
            if enc not in ("NOCLASS", "NOMETH", ""):
                mac_encodings[(cname, kind_ch == "+", sel)] = enc

    checked = 0
    mismatches = []
    allowlisted = []
    counts_by_fw = {fw: {"checked": 0, "mismatches": 0, "allowlisted": 0} for fw in FRAMEWORKS}

    for fw, cname, is_class, sel, eden_enc in candidates:
        mac_enc = mac_encodings.get((cname, is_class, sel))
        if not mac_enc:
            continue
        checked += 1
        counts_by_fw[fw]["checked"] += 1
        ok, reason = compare_method_encodings(mac_enc, eden_enc)
        if not ok:
            sig = f"{'+' if is_class else '-'}[{cname} {sel}]"
            entry = {
                "framework": fw,
                "signature": sig,
                "class": cname,
                "is_class": is_class,
                "selector": sel,
                "macos_encoding": mac_enc,
                "eden_encoding": eden_enc,
                "reason": reason,
            }
            if sig in allowlist:
                entry["allowlist_reason"] = allowlist[sig]
                allowlisted.append(entry)
                counts_by_fw[fw]["allowlisted"] += 1
            else:
                mismatches.append(entry)
                counts_by_fw[fw]["mismatches"] += 1

    return {
        "checked": checked,
        "mismatches": mismatches,
        "allowlisted": allowlisted,
        "counts_by_fw": counts_by_fw,
    }


def run_constants_audit(sysroot, sdk_constants, tmpdir, allowlist):
    readers = []
    for fw, rel in SYSROOT_BINARIES:
        full = os.path.join(sysroot, rel)
        if not os.path.isfile(full):
            sys.exit(f"Missing arm64 framework binary: {full}")
        readers.append((fw, MachO64Reader(full)))

    # Map exported symbol -> reader (only symbols that exist in our built frameworks)
    eden_sym_reader = {}
    for _fw, reader in readers:
        for sym in reader.symbols:
            if sym in sdk_constants and sym not in eden_sym_reader:
                eden_sym_reader[sym] = reader

    # Query host macOS runtime for all SDK constants that we export
    present_syms = sorted(eden_sym_reader.keys())
    helper = compile_host_helper(HOST_CONSTANTS_OBJC, tmpdir, "host_constants_helper")
    cin = "\n".join(
        f"{sdk_constants[s]['kind']}\t{sdk_constants[s]['ctype']}\t{s}"
        for s in present_syms
    ) + "\n"
    cout = subprocess.check_output([helper], input=cin, text=True)

    mac_vals = {}
    for line in cout.splitlines():
        parts = line.split("\t")
        if len(parts) >= 3 and parts[0] == "CONST":
            sym = parts[1]
            status = parts[2]
            if status == "STR":
                hexv = parts[3] if len(parts) >= 4 else ""
                mac_vals[sym] = ("string", bytes.fromhex(hexv).decode("utf-8", "replace"))
            elif status == "NUM" and len(parts) >= 4:
                mac_vals[sym] = ("number", parts[3])
            else:
                mac_vals[sym] = (status, None)

    checked = 0
    mismatches = []
    allowlisted = []
    dynamic_skipped = []
    counts_by_fw = {fw: {"checked": 0, "mismatches": 0, "allowlisted": 0, "dynamic": 0} for fw in FRAMEWORKS}

    for sym in present_syms:
        meta = sdk_constants[sym]
        fw = meta["framework"]
        if sym not in mac_vals:
            continue
        m_kind, m_val = mac_vals[sym]
        if m_kind in ("MISSING", "NULL", "UNKNOWN_CTYPE"):
            continue
        reader = eden_sym_reader[sym]
        checked += 1
        counts_by_fw[fw]["checked"] += 1

        if meta["kind"] == "string":
            e_val, status = reader.read_cfstring_constant(sym)
            if status != "ok":
                dynamic_skipped.append({"framework": fw, "symbol": sym, "status": status, "macos": m_val})
                counts_by_fw[fw]["dynamic"] += 1
                continue
            if e_val != m_val:
                entry = {
                    "framework": fw,
                    "symbol": sym,
                    "kind": "string",
                    "macos": m_val,
                    "eden": e_val,
                }
                if sym in allowlist:
                    entry["allowlist_reason"] = allowlist[sym]
                    allowlisted.append(entry)
                    counts_by_fw[fw]["allowlisted"] += 1
                else:
                    mismatches.append(entry)
                    counts_by_fw[fw]["mismatches"] += 1
        else:
            e_val, status = reader.read_numeric_constant(sym, meta["ctype"], meta["size"])
            if status != "ok":
                dynamic_skipped.append({"framework": fw, "symbol": sym, "status": status, "macos": m_val})
                counts_by_fw[fw]["dynamic"] += 1
                continue
            if meta["ctype"] in ("float32", "float64"):
                mf = float(m_val)
                ef = float(e_val)
                same = (math.isnan(mf) and math.isnan(ef)) or (
                    math.isinf(mf) and math.isinf(ef) and (mf > 0) == (ef > 0)
                ) or (abs(mf - ef) <= 1e-6 * max(1.0, abs(mf)))
            else:
                same = (int(m_val) == int(e_val))
            if not same:
                entry = {
                    "framework": fw,
                    "symbol": sym,
                    "kind": f"number({meta['ctype']})",
                    "macos": m_val,
                    "eden": str(e_val),
                }
                if sym in allowlist:
                    entry["allowlist_reason"] = allowlist[sym]
                    allowlisted.append(entry)
                    counts_by_fw[fw]["allowlisted"] += 1
                else:
                    mismatches.append(entry)
                    counts_by_fw[fw]["mismatches"] += 1

    return {
        "checked": checked,
        "mismatches": mismatches,
        "allowlisted": allowlisted,
        "dynamic_skipped": dynamic_skipped,
        "counts_by_fw": counts_by_fw,
    }


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--sysroot", required=True, help="Path to arm64 sysroot")
    ap.add_argument("--sdk", default="", help="Path to MacOSX.sdk (default: xcrun --show-sdk-path)")
    ap.add_argument("--mode", choices=("all", "methods", "constants"), default="all")
    ap.add_argument("--method-allowlist", default="", help="Allowlist file for method mismatches")
    ap.add_argument("--const-allowlist", default="", help="Allowlist file for constant mismatches")
    ap.add_argument("--save-methods", default="", help="Write full method mismatch list to file")
    ap.add_argument("--save-constants", default="", help="Write full constant mismatch list to file")
    ap.add_argument("--json", default="", help="Write full JSON report to file")
    args = ap.parse_args()

    sdk = args.sdk or subprocess.check_output(["xcrun", "--show-sdk-path"], text=True).strip()
    sdk_methods, sdk_classes, sdk_constants = parse_sdk_headers(sdk)

    method_allow = load_allowlist(args.method_allowlist)
    const_allow = load_allowlist(args.const_allowlist)

    report = {"sdk": sdk, "sysroot": args.sysroot}
    exit_code = 0

    with tempfile.TemporaryDirectory(prefix="abi_parity_") as tmpdir:
        if args.mode in ("all", "methods"):
            mres = run_methods_audit(args.sysroot, sdk_methods, sdk_classes, tmpdir, method_allow)
            report["methods"] = mres
            print(f"=== ABI Method Type-Encoding Audit (checked={mres['checked']}) ===")
            for fw in FRAMEWORKS:
                c = mres["counts_by_fw"][fw]
                print(f"  {fw:12s}: checked={c['checked']:5d}  mismatches={c['mismatches']:4d}  allowlisted={c['allowlisted']:3d}")
            print(f"  {'TOTAL':12s}: checked={mres['checked']:5d}  mismatches={len(mres['mismatches']):4d}  allowlisted={len(mres['allowlisted']):3d}")
            if args.save_methods:
                os.makedirs(os.path.dirname(os.path.abspath(args.save_methods)), exist_ok=True)
                with open(args.save_methods, "w") as f:
                    for m in mres["mismatches"]:
                        f.write(f"{m['framework']}\t{m['signature']}\tmac={m['macos_encoding']}\teden={m['eden_encoding']}\t{m['reason']}\n")
            if mres["mismatches"]:
                exit_code = 1

        if args.mode in ("all", "constants"):
            cres = run_constants_audit(args.sysroot, sdk_constants, tmpdir, const_allow)
            report["constants"] = cres
            print(f"=== ABI Exported Constants Audit (checked={cres['checked']}) ===")
            for fw in FRAMEWORKS:
                c = cres["counts_by_fw"][fw]
                print(f"  {fw:12s}: checked={c['checked']:5d}  mismatches={c['mismatches']:4d}  allowlisted={c['allowlisted']:3d}  dynamic={c['dynamic']:3d}")
            print(f"  {'TOTAL':12s}: checked={cres['checked']:5d}  mismatches={len(cres['mismatches']):4d}  allowlisted={len(cres['allowlisted']):3d}  dynamic={len(cres['dynamic_skipped']):3d}")
            if args.save_constants:
                os.makedirs(os.path.dirname(os.path.abspath(args.save_constants)), exist_ok=True)
                with open(args.save_constants, "w") as f:
                    for m in cres["mismatches"]:
                        f.write(f"{m['framework']}\t{m['symbol']}\t{m['kind']}\tmac={m['macos']!r}\teden={m['eden']!r}\n")
            if cres["mismatches"]:
                exit_code = 1

    if args.json:
        os.makedirs(os.path.dirname(os.path.abspath(args.json)), exist_ok=True)
        with open(args.json, "w") as f:
            json.dump(report, f, indent=2)

    sys.exit(exit_code)


if __name__ == "__main__":
    main()
