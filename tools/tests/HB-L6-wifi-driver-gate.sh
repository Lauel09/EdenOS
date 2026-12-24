#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# HB-L6-wifi-driver-gate.sh -- host contract gate for the EdenIntelIwx port,
# its firmware/licence audit, IO80211Family/airportd kernel-supplicant ABI and
# the design documents.  The hardware join/speed tests run on the reference
# laptop; the arm64 QEMU regression remains HB-L6-wifi-gate.sh.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
Iwx="$ROOT/Kernel/Extensions/EdenIntelIwx"
Fw="$ROOT/SystemLibrary/Firmware/non-oss/intel-wifi"
FAIL=0

pass() { echo "CHECK $1: PASS"; }
fail() { echo "CHECK $1: FAIL -- $2"; FAIL=1; }
check_file() { if [ -f "$1" ]; then pass "$2"; else fail "$2" "missing $1"; fi; }
check_grep() {
    if grep -q -- "$2" "$1" 2>/dev/null; then pass "$3"; else fail "$3" "$1 lacks $2"; fi
}

# 1. Design and licence documents.
check_file "$ROOT/Docs/design/wifi-iwx.md" "DESIGN-DOC"
if [ -f "$ROOT/Docs/design/wifi-iwx.md" ]; then
    lines=$(wc -l < "$ROOT/Docs/design/wifi-iwx.md" | tr -d ' ')
    words=$(wc -w < "$ROOT/Docs/design/wifi-iwx.md" | tr -d ' ')
    if [ "$lines" -le 150 ] && [ "$words" -le 1100 ]; then
        pass "DESIGN-TWO-PAGES"
    else
        fail "DESIGN-TWO-PAGES" "design is ${lines} lines / ${words} words"
    fi
    for tok in "net80211" "IO80211Family" "airportd" "firmware" "IO80211_CAP_KERNEL_SUPPLICANT"; do
        check_grep "$ROOT/Docs/design/wifi-iwx.md" "$tok" "DESIGN-$tok"
    done
fi
check_file "$ROOT/Docs/design/wifi-iwx-licences.md" "LICENCE-AUDIT"
check_file "$ROOT/LICENSES.md" "LICENCES-INDEX"
if [ -f "$ROOT/LICENSES.md" ]; then
    check_grep "$ROOT/LICENSES.md" "EdenIntelIwx" "LICENCES-INDEX-ROW"
    check_grep "$ROOT/LICENSES.md" "intel-wifi" "LICENCES-FIRMWARE-ROW"
fi

# 2. Firmware: unmodified bytes, separate non-OSS folder, Intel licence.
check_file "$Fw/LICENCE.iwlwifi_firmware" "FW-LICENCE"
check_file "$Fw/README" "FW-README"
if [ -f "$Fw/LICENCE.iwlwifi_firmware" ]; then
    for phrase in "Copyright (c) 2006-2021, Intel Corporation" "Redistribution" "No reverse engineering"; do
        check_grep "$Fw/LICENCE.iwlwifi_firmware" "$phrase" "FW-LICENCE-TERM"
    done
    sum=$(shasum -a 256 "$Fw/LICENCE.iwlwifi_firmware" | awk '{print $1}')
    if [ "$sum" = "16d5040c7cf851fc693b7542e20870935b99802533ea1bfd231c377a2305e5c5" ]; then
        pass "FW-LICENCE-SHA256"
    else
        fail "FW-LICENCE-SHA256" "unexpected licence hash $sum"
    fi
fi
check_fw() {
    file="$Fw/$1"; want="$2"; size="$3"
    if [ ! -f "$file" ]; then fail "FW-$1" "missing"; return; fi
    got=$(shasum -a 256 "$file" | awk '{print $1}')
    bytes=$(wc -c < "$file" | tr -d ' ')
    if [ "$got" = "$want" ] && [ "$bytes" = "$size" ]; then
        pass "FW-$1"
    else
        fail "FW-$1" "hash=$got size=$bytes"
    fi
}
check_fw "iwlwifi-Qu-b0-hr-b0-77.ucode"  "5e53c77a19f0cfabe039541bad814f90f47a6fec75ca6e3274610167c25897de" 1406576
check_fw "iwlwifi-Qu-c0-hr-b0-77.ucode"  "71bfd1f64299dcc32a6b3ff068a3b7c189f56a78d9d90add4b79cd463506700e" 1406592
check_fw "iwlwifi-QuZ-a0-hr-b0-77.ucode" "8f1b9bb98739a402d8414b7855b2c42256550ede329d06947d0f431f538dde77" 1406720
check_grep "$ROOT/SystemLibrary/Makefile" "Firmware/non-oss/intel-wifi" "FW-INSTALL-STAGING"
check_grep "$Iwx/compat/EdenIntelIwxIokit.cpp" "iwlwifi-%s.ucode" "FW-LOADER-NAME-MAP"
check_grep "$Iwx/compat/eden_iwx_compat.h" "System/Library/Firmware/non-oss/intel-wifi" "FW-LOADER-DIR"

# 3. Licence hygiene: no GPL-only or forbidden imports in compiled code.
missing=0
for f in $(find "$Iwx" -type f \( -name '*.c' -o -name '*.h' -o -name '*.cpp' \) | sort); do
    if ! head -40 "$f" | grep -qE 'SPDX-License-Identifier|\$OpenBSD:|\$NetBSD:|\$FreeBSD:'; then
        echo "  MISSING-HEADER $f"
        missing=$((missing + 1))
    fi
done
if [ "$missing" = "0" ]; then pass "LICENCE-EVERY-FILE-HEADER"; else fail "LICENCE-EVERY-FILE-HEADER" "$missing files"; fi

gpl_only=0
for f in $(find "$Iwx" -type f \( -name '*.c' -o -name '*.h' -o -name '*.cpp' \) | sort); do
    if grep -qE 'SPDX-License-Identifier: GPL|GNU General Public License' "$f"; then
        # OpenBSD if_iwx carries a dual BSD-3-Clause/GPLv2 header; BSD is selected.
        if echo "$f" | grep -qE '/driver/if_iwx(var|reg)?\.(c|h)$' &&
           grep -q "Redistribution and use in source and binary forms" "$f"; then
            continue
        fi
        echo "  GPL-ONLY $f"
        gpl_only=$((gpl_only + 1))
    fi
done
if [ "$gpl_only" = "0" ]; then pass "LICENCE-NO-GPL-ONLY"; else fail "LICENCE-NO-GPL-ONLY" "$gpl_only files"; fi
if grep -RqE '#[[:space:]]*include[[:space:]]*[<"](net/mac80211|.*itlwm|.*iwlax)' \
       "$Iwx" --include='*.c' --include='*.h' --include='*.cpp' ||
   find "$Iwx" -iname '*mac80211*' -o -iname '*itlwm*' -o -iname '*iwlax*' | grep -q .; then
    fail "LICENCE-NO-FORBIDDEN-IMPORT" "forbidden import/include in compiled sources"
else
    pass "LICENCE-NO-FORBIDDEN-IMPORT"
fi

# 4. New Eden files carry the agreed contributor identity.
contrib_ok=1
for f in "$Iwx/EdenIntelIwx.cpp" "$Iwx/compat/EdenIntelIwxIokit.cpp" \
         "$Iwx/compat/eden_iwx_glue.c" "$Iwx/compat/eden_iwx_compat.h" \
         "$Iwx/Makefile" "$Iwx/Info.plist"; do
    if grep -q "Siddharth Upadhyay" "$f" &&
       grep -q "siddharthu333@gmail.com" "$f" &&
       grep -q "2026" "$f" &&
       grep -q "SPDX-License-Identifier: MPL-2.0" "$f"; then
        :
    else
        echo "  MISSING-IDENTITY $f"
        contrib_ok=0
    fi
done
if [ "$contrib_ok" = "1" ]; then pass "CONTRIBUTOR-NEW-FILES"; else fail "CONTRIBUTOR-NEW-FILES" "missing identity/SPDX"; fi
if ! grep -Rq "contributors@edenos.org" "$Iwx"; then
    pass "CONTRIBUTOR-NO-PLACEHOLDER-EMAIL"
else
    fail "CONTRIBUTOR-NO-PLACEHOLDER-EMAIL" "placeholder email remains"
fi

# 5. IO80211Family / airportd kernel-supplicant ABI and build wiring.
Hdr="$ROOT/Kernel/Extensions/IO80211Family/IOKit/80211/ieee80211_net80211.h"
Ctl="$ROOT/Kernel/Extensions/IO80211Family/IOKit/80211/IO80211Controller.h"
CtlSrc="$ROOT/Kernel/Extensions/IO80211Family/IO80211Controller.cpp"
Air="$ROOT/CoreServices/airportd/main.c"
check_grep "$Hdr" "IO80211_CAP_KERNEL_SUPPLICANT" "ABI-CAPABILITY"
check_grep "$Hdr" "IO80211_ASSOC_FLAG_KERNEL_SUPPLICANT" "ABI-ASSOC-FLAG"
check_grep "$Hdr" "pmk_set" "ABI-PMK-SET"
check_grep "$Hdr" "uint8_t  pmk\[32\]" "ABI-PMK-BYTES"
check_grep "$Ctl" "onRefreshStateLocked" "ABI-REFRESH-HOOK-DECL"
check_grep "$CtlSrc" "onRefreshStateLocked();" "ABI-REFRESH-HOOK-CALL"
check_grep "$Air" "IO80211_CAP_KERNEL_SUPPLICANT" "AIRPORTD-CAPABILITY"
check_grep "$Air" "wpa2_derive_pmk" "AIRPORTD-PMK"
check_grep "$Air" "IO80211_ASSOC_FLAG_KERNEL_SUPPLICANT" "AIRPORTD-ASSOC-FLAG"
check_grep "$Iwx/EdenIntelIwx.cpp" "IO80211_CAP_KERNEL_SUPPLICANT" "DRIVER-CAPABILITY"
check_grep "$Iwx/Info.plist" "0x34F08086" "DRIVER-AX201-PCI"
check_grep "$ROOT/Kernel/Extensions/Makefile" "IO80211Family EdenIntelIwx" "BUILD-SUBDIR-ARM64"
if [ "$(grep -c 'IO80211Family EdenIntelIwx' "$ROOT/Kernel/Extensions/Makefile")" -ge 2 ]; then
    pass "BUILD-SUBDIR-BOTH-ARCH"
else
    fail "BUILD-SUBDIR-BOTH-ARCH" "both arch SUBDIR lists must include the driver"
fi
check_grep "$Iwx/compat/eden_iwx_glue.c" "ieee80211_ifdetach" "LIFECYCLE-IFDETACH"
check_grep "$Iwx/compat/eden_iwx_glue.c" "eden_iwx_note_scan_done" "SCAN-DONE-HOOK"

if [ "$FAIL" -ne 0 ]; then
    echo "HB-L6-WIFI-DRIVER-GATE FAIL"
    exit 1
fi
echo "HB-L6-WIFI-DRIVER-GATE ALL-PASS"
