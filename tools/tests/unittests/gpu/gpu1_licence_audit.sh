#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# GPU-1: Automated licence provenance and contamination gate for the EdenOS
# common GPU interface, Intel Gen11 driver, and SkyLight display backend.

set -eu

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
ROOT="$(CDPATH= cd -- "$SCRIPT_DIR/../../../.." && pwd)"

PASS=0
FAIL=0

ok() {
    PASS=$((PASS + 1))
    printf 'PASS: %s\n' "$1"
}

fail() {
    FAIL=$((FAIL + 1))
    printf 'FAIL: %s\n' "$1" >&2
}

AUDIT_DOC="$ROOT/Docs/design/intel-gpu-licences.md"
LICENSES_MD="$ROOT/LICENSES.md"

if [ -f "$AUDIT_DOC" ]; then
    ok "audit doc present (Docs/design/intel-gpu-licences.md)"
else
    fail "missing Docs/design/intel-gpu-licences.md"
fi

for token in "OpenBSD" "8086:8A56" "GPL-2.0-only" "PureDarwin" "EdenDRMKPI" "EdenIntelGfx" "BINARY EXCLUDED"; do
    if grep -q "$token" "$AUDIT_DOC" 2>/dev/null; then
        ok "audit doc covers '$token'"
    else
        fail "audit doc missing required section/token '$token'"
    fi
done

if grep -q "Docs/design/intel-gpu-licences.md" "$LICENSES_MD" && \
   grep -q "EdenDRMKPI" "$LICENSES_MD" && \
   grep -q "EdenIntelGfx" "$LICENSES_MD"; then
    ok "LICENSES.md indexes GPU driver provenance"
else
    fail "LICENSES.md missing GPU driver provenance entry"
fi

check_file() {
    f="$1"
    rel="${f#"$ROOT/"}"
    if ! head -n 12 "$f" | grep -Eq "SPDX-License-Identifier: (MPL-2\.0|MIT|ISC|BSD-2-Clause|BSD-3-Clause|Apache-2\.0)"; then
        fail "$rel missing allowed SPDX-License-Identifier in first 12 lines"
        return
    fi
    if grep -Eiq "GPL-2\.0|GPL-3\.0|GPLv2|GPLv3|GNU General Public License|MODULE_LICENSE\(\"GPL|PureDarwin|PD-1\.0" "$f"; then
        # Allow the audit doc and this script themselves to mention forbidden tokens as policy rules.
        case "$rel" in
            Docs/design/intel-gpu-licences.md|tools/tests/unittests/gpu/gpu1_licence_audit.sh)
                ;;
            *)
                fail "$rel contains forbidden licence marker"
                return
                ;;
        esac
    fi
    ok "licence clean: $rel"
}

check_file "$AUDIT_DOC"
check_file "$SCRIPT_DIR/gpu1_licence_audit.sh"

for path in \
    "$ROOT/include/eden/EdenGPUInterface.h" \
    "$ROOT/CoreServices/SkyLightServer/SLDisplayBackend.h" \
    "$ROOT/CoreServices/SkyLightServer/SLDisplayBackend.c"; do
    if [ -f "$path" ]; then
        check_file "$path"
    fi
done

for dir in \
    "$ROOT/Kernel/Extensions/EdenDRMKPI" \
    "$ROOT/Kernel/Extensions/EdenIntelGfx" \
    "$ROOT/tools/tests/unittests/gpu"; do
    if [ -d "$dir" ]; then
        for f in $(find "$dir" -type f \( -name '*.c' -o -name '*.cpp' -o -name '*.h' -o -name '*.sh' \) | sort); do
            case "$f" in
                "$SCRIPT_DIR/gpu1_licence_audit.sh") continue ;;
            esac
            check_file "$f"
        done
    fi
done

printf '=== GPU-1 licence audit summary: pass=%d fail=%d ===\n' "$PASS" "$FAIL"
[ "$FAIL" -eq 0 ]
