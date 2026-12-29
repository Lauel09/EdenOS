#!/bin/sh
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPO=$(CDPATH= cd -- "$HERE/../.." && pwd)
. "$REPO/tools/lib/qemu.sh"
LOADER="$REPO/tools/bootloader/uefi_stub_arm64.c"
BRIDGE="$REPO/Kernel/Extensions/IOPCIFamily/EdenPCIECAMBridge.cpp"
VHID="$REPO/Kernel/Extensions/EdenVirtIOHID/EdenVirtIOHID.cpp"
AHCI="$REPO/Kernel/Extensions/EdenAHCIPort/EdenAHCIPort.cpp"
XHCI="$REPO/Kernel/Extensions/EdenXHCIPort/EdenXHCIPort.cpp"
P="$REPO/out/X13"
mkdir -p "$P"
fail=0
say() { printf '%s\n' "$*"; }
chk() { if [ "$2" = "0" ]; then say "PASS $1"; else say "FAIL $1"; fail=1; fi; }
has() { grep -qF "$2" "$1" 2>/dev/null; }
tmo() { _s=$1; shift; "$@" & _p=$!; ( sleep "$_s"; kill "$_p" 2>/dev/null ) & _w=$!; wait "$_p" 2>/dev/null; _r=$?; kill "$_w" 2>/dev/null; wait "$_w" 2>/dev/null; return $_r; }
DTB="$P/virt.dtb"
if [ -f "$REPO/out/X7/virt-r3.dtb" ]; then
    cp "$REPO/out/X7/virt-r3.dtb" "$DTB"
elif command -v qemu-system-aarch64 >/dev/null 2>&1 || [ -n "${EDEN_QEMU_ARM64:-}${QEMU_AARCH64:-}" ]; then
    eden_qemu_select arm64
    rm -f "$DTB"
    tmo 60 "$EDEN_QEMU_BIN" -machine "virt,gic-version=3,highmem=on,dumpdtb=$REPO/$DTB" -display none -serial none -monitor none > "$P/dumpdtb.log" 2>&1
else
    say "FAIL no-dtb-source"
    exit 1
fi
[ -s "$DTB" ]; chk "dtb-source-present" "$?"
VAR="$P/virt-nowin.dtb"
if sh "$REPO/tools/tests/x13-no-window-dtb.sh" "$DTB" "$VAR" > "$P/variant.log" 2>&1; then chk "no-window-dtb-built" 0; else chk "no-window-dtb-built" 1; fi
dtc -I dtb -O dts "$VAR" -o "$P/virt-nowin.dts" 2>/dev/null
has "$P/virt-nowin.dts" 'pci-host-ecam-generic'; chk "variant-keeps-pci-ecam-node" "$?"
python3 - "$P/virt-nowin.dts" <<'PY'
import sys
lines = open(sys.argv[1]).read().splitlines()
compat = None
for i, l in enumerate(lines):
    if "pci-host-ecam-generic" in l:
        compat = i
        break
if compat is None:
    sys.exit(1)
start = None
for i in range(compat, -1, -1):
    if lines[i].rstrip().endswith("{"):
        start = i
        break
if start is None:
    sys.exit(1)
depth = 0
found = False
for i in range(start, len(lines)):
    s = lines[i].lstrip()
    if depth == 1 and (s.startswith("ranges =") or s.startswith("ranges=")):
        found = True
    depth += lines[i].count("{") - lines[i].count("}")
    if depth == 0 and i > start:
        break
sys.exit(1 if found else 0)
PY
chk "variant-omits-pci-ranges" "$?"
dtc -I dtb -O dts "$DTB" -o "$P/virt.dts" 2>/dev/null
has "$P/virt.dts" 'ranges'; chk "control-dtb-has-ranges" "$?"
has "$LOADER" 'if (n->ranges && n->ranges_len)'; chk "loader-ranges-optional" "$?"
has "$LOADER" 'int windows_refused = !have_mmio32_pub || !have_pio_pub'; chk "loader-windows-refused-condition" "$?"
has "$LOADER" 'wprop_str("ravyn-pci-no-window-fallback", "1")'; chk "loader-publishes-refusal-prop" "$?"
has "$LOADER" 'none published (QEMU-virt window fallback refused'; chk "loader-refusal-logged" "$?"
has "$LOADER" 'firmware _CRS/ranges'; chk "loader-paired-control-firmware-windows" "$?"
has "$LOADER" 'CHAR16 line[LOADER_LOG_MAX + 3]'; chk "loader-console-buffer-fits-log-line" "$?"
if grep -q 'CHAR16 line\[160\]' "$LOADER"; then v=1; else v=0; fi; chk "loader-console-no-160-overflow" "$v"
X86L="$REPO/tools/bootloader/uefi_stub.c"
has "$X86L" 'CHAR16 line[LOADER_LOG_MAX + 3]'; chk "x86-loader-console-buffer-fits-log-line" "$?"
has "$BRIDGE" 'ravyn-pci-no-window-fallback'; chk "bridge-reads-refusal-prop" "$?"
has "$BRIDGE" 'OSData *d = OSDynamicCast(OSData, o)'; chk "bridge-refusal-accepts-osdata-dt-string" "$?"
has "$BRIDGE" 'OSData *d = OSDynamicCast(OSData, ctlObj)'; chk "bridge-ctlname-accepts-osdata-dt-string" "$?"
N=$(grep -c 'QEMU virt fallback refused by loader' "$BRIDGE" 2>/dev/null || true)
[ "$N" -ge 3 ]; chk "bridge-refusal-logged-ecam-mmio32-pio (n=$N)" "$?"
has "$BRIDGE" 'setProperty("ravyn-pci-mmio32-size", fMmio32Size, 64)'; chk "bridge-publishes-mmio32-size" "$?"
has "$BRIDGE" 'setProperty("ravyn-pci-mmio64-size", fMmio64Size, 64)'; chk "bridge-publishes-mmio64-size" "$?"
has "$BRIDGE" 'setProperty("ravyn-pci-pio-size", fPioSize, 64)'; chk "bridge-publishes-pio-size" "$?"
has "$BRIDGE" 'using QEMU virt'; chk "bridge-paired-control-fallback-only-without-prop" "$?"
if grep -q 'MMIO32_FALLBACK_BASE\|0xF0000000ULL' "$XHCI"; then v=1; else v=0; fi; chk "xhci-no-guessed-bar-base" "$v"
has "$XHCI" 'bridgeMMIO32Window'; chk "xhci-discovers-bridge-window" "$?"
has "$XHCI" 'ravyn-pci-mmio32-base'; chk "xhci-reads-bridge-mmio32-base-prop" "$?"
has "$XHCI" 'refusing guessed base'; chk "xhci-refuses-without-window" "$?"
has "$XHCI" '0xFFFFFFFFU'; chk "xhci-bar-sizing-present" "$?"
has "$XHCI" 'kAssignedAddrKey "assigned-addresses"'; chk "xhci-assigned-addresses-path" "$?"
has "$XHCI" 'IOInterruptEventSource::interruptEventSource('; chk "xhci-interrupt-source-index0" "$?"
has "$XHCI" 'IOSleep(1)'; chk "xhci-poll-fallback" "$?"
has "$AHCI" 'configWrite32(reg, 0xffffffffU)'; chk "ahci-bar-sizing-present" "$?"
has "$AHCI" 'kIOPCIConfigBaseAddress5'; chk "ahci-abar-bar5-path" "$?"
has "$AHCI" 'IOInterruptEventSource::interruptEventSource('; chk "ahci-interrupt-source-index0" "$?"
has "$AHCI" 'falling back to polling'; chk "ahci-poll-fallback" "$?"
has "$VHID" 'PCI_CFG_CAP_PTR'; chk "virtiohid-cap-list-walk" "$?"
has "$VHID" 'configWrite32(reg, 0xffffffff)'; chk "virtiohid-bar-sizing-present" "$?"
has "$VHID" 'mapDeviceMemoryWithRegister(reg, 0)'; chk "virtiohid-provider-bar-first" "$?"
if grep -q 'IOInterruptEventSource\|interruptEventSource' "$VHID"; then v=1; else v=0; fi; chk "virtiohid-no-irq-source-polls" "$v"
has "$VHID" 'IOTimerEventSource::timerEventSource'; chk "virtiohid-timer-poll" "$?"
G=$(grep -nE '0xF0000000ULL|0x4010000000|0x3eff0000|0x09000000ULL|0x10000000ULL' "$VHID" "$AHCI" "$XHCI" 2>/dev/null | grep -v 'sanity cap' || true)
[ -z "$G" ]; chk "drivers-no-hardcoded-machine-bases [$G]" "$?"
has "$BRIDGE" '#if defined(__arm64__)'; chk "bridge-arm64-only-x86-intact" "$?"
if grep -q '__arm64__' "$XHCI"; then v=1; else v=0; fi; chk "xhci-discovery-arch-neutral" "$v"
if [ "$fail" = "0" ]; then say "RESULT PASS"; else say "RESULT FAIL"; fi
exit "$fail"
