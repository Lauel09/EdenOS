#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""List public AppKit string and floating constants from a macOS SDK."""
import os
import re
import sys


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    return re.sub(r"//[^\n]*", " ", text)


def framework_headers(sdk, name):
    directory = os.path.join(sdk, "System/Library/Frameworks", name + ".framework", "Headers")
    if not os.path.isdir(directory):
        return []
    return [os.path.join(directory, f) for f in sorted(os.listdir(directory)) if f.endswith(".h")]


def collect_typedefs(sdk):
    string_types = {"NSString"}
    float_types = {"CGFloat", "double", "float"}
    for fw in ("Foundation", "AppKit", "CoreFoundation"):
        for path in framework_headers(sdk, fw):
            text = strip_comments(open(path, errors="replace").read())
            for m in re.finditer(
                r"typedef\s+NSString\s*\*\s*(?:_Nonnull\s+|_Nullable\s+)?(?:const\s+)?(\w+)",
                text,
            ):
                string_types.add(m.group(1))
    for fw in ("Foundation", "AppKit", "CoreGraphics"):
        for path in framework_headers(sdk, fw):
            text = strip_comments(open(path, errors="replace").read())
            for m in re.finditer(r"typedef\s+(?:CGFloat|double|float)\s+(\w+)", text):
                float_types.add(m.group(1))
    return string_types, float_types


def main():
    if len(sys.argv) != 2:
        sys.exit("usage: appkit_constants.py SDK_PATH")
    sdk = sys.argv[1]
    string_types, float_types = collect_typedefs(sdk)
    constants = {}
    for path in framework_headers(sdk, "AppKit"):
        text = strip_comments(open(path, errors="replace").read())
        for m in re.finditer(r"\b(?:APPKIT_EXTERN|extern)\b([^;{}]*);", text):
            declaration = m.group(1)
            if "(" in declaration:
                declaration = re.sub(r"\b[A-Z_a-z0-9]+\([^)]*\)", " ", declaration)
                if "(" in declaration:
                    continue
            declaration = re.sub(r"\b(?:NS_|API_|APPKIT_|__)[A-Za-z0-9_]*\b", " ", declaration)
            tokens = re.findall(r"[A-Za-z_][A-Za-z0-9_]*|\*", declaration)
            if not tokens:
                continue
            name = tokens[-1]
            if name == "*" or not re.match(r"(NS|IB)", name):
                continue
            head = tokens[:-1]
            if any(x in string_types for x in head):
                constants[name] = "string"
            elif any(x in float_types for x in head) and "*" not in head:
                constants[name] = "double"
    for name in sorted(constants):
        print(f"{name}\t{constants[name]}")


if __name__ == "__main__":
    main()
