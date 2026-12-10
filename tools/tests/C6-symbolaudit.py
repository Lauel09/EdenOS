#!/usr/bin/env python3
"""C6 item 2: audit CF/Foundation bridging exports against the host SDK .tbd.

Ground truth: MacOSX.sdk CoreFoundation.tbd / Foundation.tbd exports lists.
Prints a per-symbol classification, writes an export diff to the out dir, and
fails only on *unexpected* ravyn-only cross-framework bridging exports.

Usage: C6-symbolaudit.py <sdk> <cf-dylib> <foundation-dylib> <outdir> <nm>
"""
import collections
import os
import re
import subprocess
import sys

SDK, CF, FW, OUT, NM = sys.argv[1:6]
os.makedirs(OUT, exist_ok=True)


def tbd_symbols(path):
    s = open(path, encoding="utf-8", errors="replace").read()
    out = set()
    for m in re.finditer(
        r"^\s*(symbols|objc-classes|objc-protocols|objc-ivars):\s*\[(.*?)\]",
        s, re.S | re.M,
    ):
        kind, body = m.group(1), m.group(2)
        for tok in re.findall(r"'[^']*'|[A-Za-z_$][\w$]*", body):
            tok = tok.strip("'")
            if kind == "objc-classes":
                out.add("_OBJC_CLASS_$_" + tok)
            elif kind == "objc-metaclasses":
                out.add("_OBJC_METACLASS_$_" + tok)
            elif kind == "objc-protocols":
                out.add("_OBJC_PROTOCOL_$_" + tok)
            elif kind == "objc-ivars":
                out.add("_OBJC_IVAR_$_" + tok)
            else:
                out.add(tok)
    return out


def exported(path):
    s = subprocess.check_output([NM, "-gU", path], text=True, errors="replace")
    out = set()
    for line in s.splitlines():
        parts = line.split()
        # nm -gU prints "(indirect" for re-exported symbols; those are checked
        # separately via nm -m below.
        if len(parts) >= 3 and not parts[2].startswith("("):
            out.add(parts[2])
    return out


def nm_m(path):
    return subprocess.check_output([NM, "-m", path], text=True, errors="replace")


SDKFW = os.path.join(SDK, "System/Library/Frameworks")
cf_tbd = tbd_symbols(os.path.join(SDKFW, "CoreFoundation.framework/CoreFoundation.tbd"))
fw_tbd = tbd_symbols(os.path.join(SDKFW, "Foundation.framework/Foundation.tbd"))
cf_exports = exported(CF)
fw_exports = exported(FW)

# Cross-framework bridging: an NS* symbol exported by CF, or a CF* symbol
# exported by Foundation.  Apple's tbd files keep these in exactly one place.
cf_ns = sorted(x for x in cf_exports - cf_tbd if x.startswith("_NS"))
fw_cf = sorted(x for x in fw_exports - fw_tbd if x.startswith("_CF"))
# Allowlisted ravyn-private glue: not in Apple's public tbd, but required by
# ravyn Foundation / CF clients (source references listed in the handoff).
PRIVATE_GLUE = {
    "_CFSetupFoundationBridging",   # called by NSProcessInfo.m
    "__CFRuntimeRegisterObjCClass", # CFBridging.c -> CF runtime table
    "__CFNonObjCGetRetainCount",    # NSCFString.m -> CFRuntime.c
    "_CFCharacterSetCompact",       # internal CF charset helpers
    "_CFCharacterSetFast",
    "_CFPreferencesAppBooleanValue",
}
private = sorted((cf_exports | fw_exports) - cf_tbd - fw_tbd)
private_glue = [x for x in private if x in PRIVATE_GLUE]

classify = collections.OrderedDict()
classify["CF exports"] = len(cf_exports)
classify["Foundation exports"] = len(fw_exports)
classify["CF exports absent from Apple CF.tbd"] = len(cf_exports - cf_tbd)
classify["FW exports absent from Apple FW.tbd"] = len(fw_exports - fw_tbd)
classify["CF _NS* not in CF.tbd (cross-framework)"] = len(cf_ns)
classify["FW _CF* not in FW.tbd (cross-framework)"] = len(fw_cf)
classify["allowlisted private CF glue"] = len(private_glue)
for k, v in classify.items():
    print("%-48s %d" % (k, v))

with open(os.path.join(OUT, "C6-CF-exports.txt"), "w") as f:
    f.write("\n".join(sorted(cf_exports)) + "\n")
with open(os.path.join(OUT, "C6-Foundation-exports.txt"), "w") as f:
    f.write("\n".join(sorted(fw_exports)) + "\n")
with open(os.path.join(OUT, "C6-export-diff.txt"), "w") as f:
    f.write("CF only (not Apple CF.tbd):\n")
    f.write("\n".join(sorted(cf_exports - cf_tbd)) + "\n\n")
    f.write("Foundation only (not Apple FW.tbd):\n")
    f.write("\n".join(sorted(fw_exports - fw_tbd)) + "\n\n")
    f.write("Cross-framework CF _NS*: %s\n" % (cf_ns or "none"))
    f.write("Cross-framework FW _CF*: %s\n" % (fw_cf or "none"))

# Apple's CoreFoundation.tbd objc-classes includes NSArray/NSDictionary; CF
# must still re-export them (A8 gate contract).
classes = ("_OBJC_CLASS_$_NSArray", "_OBJC_CLASS_$_NSDictionary")
cf_nm_m = nm_m(CF)
missing_classes = [c for c in classes if ('(indirect) external ' + c) not in cf_nm_m]
print("CF ObjC class re-exports present : %s" % (not missing_classes))
print("C6-SYMBOLAUDIT: %s" % ("PASS" if not (cf_ns or fw_cf or missing_classes) else "FAIL"))
sys.exit(0 if not (cf_ns or fw_cf or missing_classes) else 1)
