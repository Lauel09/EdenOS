#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
"""Fail when a change adds code that looks finished but does nothing.

Usage: check-stubs.py [--base REV] [--head REV]     default: origin/main and HEAD

Looks only at functions with added lines, in Eden code. FAIL:
  marker   the word EDEN_TEMP_STUB, or a comment or message that says stub / not implemented
  ignored  in a framework: a function that throws its arguments away and returns nothing, self or a constant
If macOS really does nothing there, write the reason on a line inside the function:
  // MACOS-NOOP: <what macOS does and how it was checked>
"""
import argparse
import re
import subprocess
import sys

ZONES = ("Applications/", "CoreServices/", "Frameworks/", "Libraries/SwiftOverlays/", "Services/",
         "Kernel/Extensions/")
SKIP = ("/OpenSwiftUI/", "/OpenCombine/", "/OpenAttributeGraph/", "/freetype/", "/tests/", "/Tests/",
        "CoreServices/WindowServer/", "Frameworks/Security/")
API = ("Frameworks/", "Libraries/SwiftOverlays/")   # apps may override a method to do nothing
EXT = (".c", ".cpp", ".m", ".mm", ".swift")
MARKER = re.compile(r"EDEN_TEMP_STUB|(?://|/\*|^\s*\*|\").*\b(?:stub(?:bed)?\b(?! (?:out|file|librar|dylib))|"
                    r"not (?:yet )?implemented|unimplemented|TODO:? implement)", re.I)
TEMP = re.compile("EDEN_TEMP_STUB")
NOOP = re.compile(r"MACOS-NOOP:\s*\S.{9,}")
OBJC = re.compile(r"^\s*[-+]\s*(?:\(|\w)")
SWIFT = re.compile(r"^\s*(?:@\w+(?:\([^)]*\))?\s+|[a-z]+(?:\(set\))?\s+)*(?:func\s|init[?(<])")
DISCARD = re.compile(r"^(?:_ = .+|\(void\)\s*\w+;)$")
CONST = re.compile(r"^(?:return\s*)?(?:self|nil|NULL|Nil|0|0\.0|NO|YES|true|false|\[\]|\[:\]|\"\"|@\"\"|@\[\]|@\{\}"
                   r"|EmptyView\(\)|\.zero|kern_return_success|noErr)?;?$", re.I)


def git(*args):
    return subprocess.run(["git", *args], capture_output=True, text=True, errors="replace", check=True).stdout


def added_lines(base, head):
    files, path, n = {}, None, 0
    for raw in git("diff", "-U0", "--no-renames", "--diff-filter=AM", f"{base}...{head}", "--", *ZONES).split("\n"):
        if raw.startswith("+++ "):
            path = raw[6:]
            ok = path.endswith(EXT) and not any(s in path for s in SKIP)
            path = path if ok else None
        elif raw.startswith("@@"):
            n = int(re.search(r"\+(\d+)", raw).group(1))
        elif raw.startswith("+") and path:
            files.setdefault(path, set()).add(n)
            n += 1
        elif raw.startswith("+"):
            n += 1
    return files


def functions(lines, swift):
    """Yield (first line, last line, body lines) for each function, numbered from 1."""
    start = SWIFT if swift else OBJC
    i = 0
    while i < len(lines):
        if not start.match(lines[i]):
            i += 1
            continue
        depth, opened, body, j, cur = 0, False, [], i, ""
        paren = 0
        while j < len(lines) and j < i + 80:
            code = re.sub(r'"(?:\\.|[^"\\])*"', '""', lines[j])
            code = re.sub(r"//.*|/\*.*?\*/", "", code)
            for ch in code:
                if not opened and ch in "()":
                    paren += 1 if ch == "(" else -1
                if ch == "{" and (opened or paren == 0):
                    depth += 1
                    if depth == 1:
                        opened = True
                        continue
                elif ch == "}" and opened:
                    depth -= 1
                    if depth == 0:
                        break
                elif ch == ";" and not opened and paren == 0:
                    break
                if opened:
                    cur += ch
            if opened:
                body.append(cur.strip())
                cur = ""
            if (opened and depth == 0) or (not opened and paren == 0 and ";" in code):
                break
            j += 1
        if opened and depth == 0:
            yield i + 1, j + 1, [b for b in body if b]
        i = i + 1 if not opened else max(j, i + 1)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--base", default="origin/main")
    ap.add_argument("--head", default="HEAD")
    a = ap.parse_args()
    bad = []
    files = added_lines(a.base, a.head)
    for path, added in sorted(files.items()):
        lines = git("show", f"{a.head}:{path}").split("\n")
        # imported drivers use the word "stub" in their own comments
        imported = path.startswith("Kernel/") and "MPL-2.0" not in "\n".join(lines[:15])
        marker = TEMP if imported else MARKER
        for n in sorted(added):
            if n <= len(lines) and marker.search(lines[n - 1]) and not NOOP.search(lines[n - 1]):
                bad.append((path, n, "marker", lines[n - 1].strip()))
        for first, last, body in functions(lines, path.endswith(".swift")) if path.startswith(API) else ():
            if not added.intersection(range(first, last + 1)) or any(NOOP.search(x) for x in lines[first - 1:last]):
                continue
            stmts = [s.strip() + (";" if ";" in b else "") for b in body for s in b.split(";") if s.strip()]
            dropped = [s for s in stmts if DISCARD.match(s)]
            rest = [s for s in stmts if not DISCARD.match(s)]
            if dropped and len(rest) <= 1 and all(CONST.match(s) for s in rest):
                bad.append((path, first, "ignored", lines[first - 1].strip()))
    for path, n, rule, text in bad:
        print(f"{path}:{n}: {rule}: {text[:110]}")
    print(f"{'FAIL' if bad else 'PASS'}: {len(bad)} possible stub(s) in {len(files)} changed file(s)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
