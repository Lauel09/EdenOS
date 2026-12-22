#!/usr/bin/env python3
import re, sys

def parse(path, want='arm64-macos', only=None):
    text = open(path).read()
    lines = text.splitlines()
    out = set()
    mode = None
    targets = None
    i = 0

    def toks(blob):
        for t in re.split(r'[,\[\]\s]+', blob):
            t = t.strip().strip("'")
            if t.startswith('_') or t.startswith('$ld$'):
                out.add(t)

    while i < len(lines):
        line = lines[i]
        stripped = line.strip()
        m = re.match(r'^(exports|reexports):\s*$', stripped)
        if m:
            mode = m.group(1)
            targets = None
            i += 1
            continue
        if mode:
            if stripped.startswith('- targets:'):
                targets = stripped
                while ']' not in targets and i + 1 < len(lines):
                    i += 1
                    targets += ' ' + lines[i].strip()
            elif stripped.startswith('symbols:'):
                blob = stripped[len('symbols:'):]
                while ']' not in blob and i + 1 < len(lines):
                    i += 1
                    blob += ' ' + lines[i].strip()
                if (targets is None or want in targets) and (only is None or only == mode):
                    toks(blob)
            elif stripped.startswith('- ') and not stripped.startswith('- targets'):
                if (targets is None or want in targets) and (only is None or only == mode):
                    toks(stripped[2:])
            elif stripped and re.match(r'^[a-z-]+:', stripped):
                mode = None
                targets = None
        i += 1
    return out

if __name__ == '__main__':
    only = sys.argv[2] if len(sys.argv) > 2 else None
    for x in sorted(parse(sys.argv[1], only=only)):
        print(x)
