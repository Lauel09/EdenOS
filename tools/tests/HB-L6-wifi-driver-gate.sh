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
    for tok in "net80211" "IO80211Family" "airportd" "firmware" "IO80211_CAP_KERNEL_SUPPLICANT" "AX210" "BE200" "PureDarwin"; do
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
check_fw "iwlwifi-Qu-b0-hr-b0-77.ucode" "faa81d3c46bfa7e82700452a1590e15bc3b5bd2f954628f8820c12f4e3e01fe3" 1406572
check_fw "iwlwifi-Qu-b0-jf-b0-77.ucode" "6d0e41d309db34db23055d58a1389c875635fb1402f73a6a9ec72879761e6f9b" 1323292
check_fw "iwlwifi-Qu-c0-hr-b0-77.ucode" "de48c1a6fc671231e85495508d5ff05c3a2edb82610d79b0433fa5e560a0495f" 1406588
check_fw "iwlwifi-Qu-c0-jf-b0-77.ucode" "53f75e001ea83935d949f56a11c473f35bde5fc1800c902bc09b87a879507982" 1323308
check_fw "iwlwifi-QuZ-a0-hr-b0-77.ucode" "ad2f6202b0920db7cc5942d13253db322e0cab4adb135f26bcf4a984735a3b7c" 1406716
check_fw "iwlwifi-QuZ-a0-jf-b0-77.ucode" "0efd65924235b7593e3403f623719d377e55eab7462db26bfdd95224628b3170" 1323376
check_fw "iwlwifi-bz-b0-gf-a0-100.ucode" "eef51288bef91cfa40d31b9b3f352e67fa675b3a335b3d9b7328f8de06d47807" 1836712
check_fw "iwlwifi-bz-b0-gf-a0.pnvm" "f9d1db89359af5426d4b912eddbccc29260c98991ea2b5be07154519198f3572" 55208
check_fw "iwlwifi-cc-a0-77.ucode" "64287d37a0f92722de7aa90e9cb41d31a3b4b4fd0966b3ba5fa48cfa426f5a09" 1368096
check_fw "iwlwifi-ma-b0-gf-a0-89.ucode" "42874d917d35007d89532cee048c22ea386e8ded2255652a87c87a1acdf22a1f" 1752072
check_fw "iwlwifi-ma-b0-gf-a0.pnvm" "c60dce94d93ee6d587281b4f6125d476761dcb6cec20141e56344a7b1fcbef96" 55128
check_fw "iwlwifi-ma-b0-gf4-a0-89.ucode" "99209f06d2adcf3f06f32b9d6012470745666a0a9ff0abd89ffef8c48e83affc" 1604120
check_fw "iwlwifi-ma-b0-gf4-a0.pnvm" "5b2aa2a8644eded6b50765b667c13c093bc1974e44109bc6600431642b536edb" 27836
check_fw "iwlwifi-ma-b0-hr-b0-89.ucode" "3b37471551caa29bcd800701dbf11aba91aa3b8b9edd3fe78c5da1c441f872c4" 1539788
check_fw "iwlwifi-so-a0-gf-a0-77.ucode" "87590ea9535a8939fddb296bc7622f3a900f28f47b45cb4e435a2a1d5f496ccd" 1641260
check_fw "iwlwifi-so-a0-gf-a0.pnvm" "b37f038b3467ed568d107a9c1dfd916fa7e8cbd58b2f9bec0c2c53297ccfcab7" 55208
check_fw "iwlwifi-so-a0-gf4-a0-77.ucode" "d945bce539ee78033a85c288da9b988b2651a1623c5f6081b7db510d3967df76" 1669164
check_fw "iwlwifi-so-a0-gf4-a0.pnvm" "fb77cc355ade54a2345665f16329579fde6a9193d73cfb8f5af736a57c0e4f39" 27876
check_fw "iwlwifi-so-a0-hr-b0-77.ucode" "bed4958236366c3c451b3ec994a56b2ad83c08d70e0a1eae42fb00f2eaabbcc8" 1500532
check_fw "iwlwifi-so-a0-jf-b0-77.ucode" "9dccba0a8ba98483cb8385398d013b693b5b37cbff9402763ba215cc4921386c" 1446036
check_fw "iwlwifi-ty-a0-gf-a0-77.ucode" "fd8977dbfacfe50b8a6601479aa9ffd21d01e274e4a9efd13935dd9d667fd45b" 1594276
check_fw "iwlwifi-ty-a0-gf-a0.pnvm" "7056112e90244dc94cc43b8c7a84bd6b99f5e495d66194008ece5770e7412db0" 55052
# Every firmware/PNVM name requested by if_iwx must resolve to a shipped image.
macro_missing=0
for name in $(sed -n 's/.*"\(iwx-[^"]*\)".*/\1/p' "$Iwx/driver/if_iwxvar.h"); do
    # ma-a0-fm-a0 (AX231) has never been published in linux-firmware or OpenBSD.
    case "$name" in iwx-ma-a0-fm-a0*) continue ;; esac
    case "$name" in
        *.pnvm) file="$Fw/iwlwifi-${name#iwx-}" ;;
        *)      file="$Fw/iwlwifi-${name#iwx-}.ucode" ;;
    esac
    if [ ! -f "$file" ]; then
        echo "  MISSING-FIRMWARE-MACRO $name -> $file"
        macro_missing=$((macro_missing + 1))
    fi
done
if [ "$macro_missing" = "0" ]; then pass "FW-ALL-DRIVER-MACROS"; else fail "FW-ALL-DRIVER-MACROS" "$macro_missing missing"; fi
check_grep "$ROOT/SystemLibrary/Makefile" "Firmware/non-oss/intel-wifi" "FW-INSTALL-STAGING"
check_grep "$Iwx/compat/EdenIntelIwxIokit.cpp" "iwlwifi-%s.ucode" "FW-LOADER-NAME-MAP"
check_grep "$Iwx/compat/eden_iwx_compat.h" "System/Library/Firmware/non-oss/intel-wifi" "FW-LOADER-DIR"
check_grep "$Fw/README" "20251021" "FW-SOURCE-TAG"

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
pci_missing=0
for id in 2723 02F0 A0F0 34F0 06F0 43F0 3DF0 4DF0 2725 2726 51F0 7A70 7AF0 7E40 7F70 54F0 51F1 7740; do
    if ! grep -qi "0x${id}8086" "$Iwx/Info.plist"; then
        echo "  MISSING-PCI-ID $id"
        pci_missing=$((pci_missing + 1))
    fi
done
if [ "$pci_missing" = "0" ]; then pass "DRIVER-ALL-IWX-PCI-IDS"; else fail "DRIVER-ALL-IWX-PCI-IDS" "$pci_missing of 18 OpenBSD iwx_devices IDs absent"; fi
check_grep "$ROOT/Kernel/Extensions/Makefile" "IO80211Family EdenIntelIwx" "BUILD-SUBDIR-ARM64"
if [ "$(grep -c 'IO80211Family EdenIntelIwx' "$ROOT/Kernel/Extensions/Makefile")" -ge 2 ]; then
    pass "BUILD-SUBDIR-BOTH-ARCH"
else
    fail "BUILD-SUBDIR-BOTH-ARCH" "both arch SUBDIR lists must include the driver"
fi
check_grep "$Iwx/compat/eden_iwx_glue.c" "ieee80211_ifdetach" "LIFECYCLE-IFDETACH"
check_grep "$Iwx/compat/eden_iwx_glue.c" "eden_iwx_note_scan_done" "SCAN-DONE-HOOK"

# 6. Runtime path invariants for real hardware that can only be checked statically here.
mclget_body=$(awk '/^m_clget\(struct mbuf/ {f=1} f {print} f && /^}/ {exit}' "$Iwx/compat/pd80211_compat.c")
if printf '%s\n' "$mclget_body" | grep -qE 'M_EXT|MBUF_EXT'; then
    pass "COMPAT-MCLGET-ALLOC-FAILURE"
else
    fail "COMPAT-MCLGET-ALLOC-FAILURE" "m_clget must return NULL when cluster allocation leaves M_EXT clear"
fi
refcnt_body=$(awk '/^refcnt_finalize\(/ {f=1} f {print} f && /^}/ {exit}' "$Iwx/compat/eden_iwx_glue.c")
if printf '%s\n' "$refcnt_body" | grep -q 'refcnt_rele(r)'; then
    pass "COMPAT-REFCNT-FINALIZE"
else
    fail "COMPAT-REFCNT-FINALIZE" "refcnt_finalize must release the caller's reference before waiting"
fi
dma_segs=$(sed -n 's/.*Segment64 segs\[\([0-9][0-9]*\)\].*/\1/p' "$Iwx/compat/EdenIntelIwxIokit.cpp" | head -1)
if [ -n "$dma_segs" ] && [ "$dma_segs" -ge 24 ]; then
    pass "DMA-SEGMENT-CAPACITY"
else
    fail "DMA-SEGMENT-CAPACITY" "DMA segment buffer ${dma_segs:-missing} cannot cover IWX_TFH_NUM_TBS-2 maps"
fi
check_grep "$Iwx/compat/EdenIntelIwxIokit.cpp" "len > map->_dm_size" "DMA-MAP-SIZE-CHECK"
scan_ms=$(sed -n 's/.*eden_iwx_scan_and_wait(fDev, \([0-9][0-9]*\)).*/\1/p' "$Iwx/EdenIntelIwx.cpp" | head -1)
if [ -n "$scan_ms" ] && [ "$scan_ms" -ge 10000 ]; then
    pass "SCAN-WAIT-TIMEOUT"
else
    fail "SCAN-WAIT-TIMEOUT" "scan wait ${scan_ms:-missing}ms is too short for a full 2.4+5GHz pass"
fi
stop_body=$(awk '/^void EdenIntelIwx::stop\(/ {f=1} f {print} f && /^}/ {exit}' "$Iwx/EdenIntelIwx.cpp")
unreg_line=$(printf '%s\n' "$stop_body" | grep -n 'eden_iwx_iokit_unregister' | head -1 | cut -d: -f1)
free_line=$(printf '%s\n' "$stop_body" | grep -n 'eden_iwx_free' | head -1 | cut -d: -f1)
if [ -n "$unreg_line" ] && [ -n "$free_line" ] && [ "$unreg_line" -lt "$free_line" ]; then
    pass "STOP-IRQ-BEFORE-FREE"
else
    fail "STOP-IRQ-BEFORE-FREE" "stop must remove the interrupt source before freeing the softc"
fi
if grep -q '!kernelSupp && matched->security == IO80211_SEC_NONE' "$CtlSrc"; then
    pass "ABI-OPEN-NET-DEFERRED"
else
    fail "ABI-OPEN-NET-DEFERRED" "base ASSOC must not fake RUN/link-up for kernel-supplicant hardware"
fi

if [ "$FAIL" -ne 0 ]; then
    echo "HB-L6-WIFI-DRIVER-GATE FAIL"
    exit 1
fi
echo "HB-L6-WIFI-DRIVER-GATE ALL-PASS"
