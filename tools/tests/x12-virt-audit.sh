#!/bin/sh
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPO=$(CDPATH= cd -- "$HERE/../.." && pwd)
LOADER="$REPO/tools/bootloader/uefi_stub_arm64.c"
STARTS="$REPO/Kernel/xnu/osfmk/arm64/start.s"
QVH="$REPO/Kernel/xnu/pexpert/pexpert/arm64/QEMU_VIRT.h"
BRIDGE="$REPO/Kernel/Extensions/IOPCIFamily/RavynPCIECAMBridge.cpp"
fail=0
say() { printf '%s\n' "$*"; }
chk() { if [ "$2" = "0" ]; then say "PASS $1"; else say "FAIL $1"; fail=1; fi; }
has() { grep -qF "$2" "$1" 2>/dev/null; }
has "$LOADER" 'static int ecam_fallback_probe'; chk "ecam-probe-defined" "$?"
has "$LOADER" 'gFacts.pci_fallback_valid = 1'; chk "ecam-fallback-validated-flag" "$?"
has "$LOADER" 'ECAM probe-validated'; chk "ecam-fallback-labelled-validated" "$?"
has "$LOADER" 'QEMU-virt ECAM fallback refused'; chk "ecam-fallback-refusal-labelled" "$?"
has "$LOADER" 'ECAM fallback probe 0x%016llx id=0x%08x'; chk "ecam-probe-result-logged" "$?"
has "$LOADER" 'if (!gFacts.have_mmio32 && gFacts.pci_fallback_valid)'; chk "mmio32-fallback-gated-on-validated-ecam" "$?"
has "$LOADER" 'if (!gFacts.have_pio && gFacts.pci_fallback_valid)'; chk "pio-fallback-gated-on-validated-ecam" "$?"
has "$LOADER" 'ravyn-pci-no-window-fallback'; chk "loader-publishes-window-refusal-prop" "$?"
has "$LOADER" 'must not substitute its virt windows'; chk "loader-windows-refusal-commented" "$?"
has "$LOADER" 'WU32(gFacts.ecam_base ? 5 : 4)'; chk "loader-omits-pci-node-when-ecam-refused" "$?"
has "$LOADER" 'if (gFacts.ecam_base) {'; chk "loader-pci-node-conditional" "$?"
has "$BRIDGE" 'ravyn-pci-no-window-fallback'; chk "kernel-bridge-honours-window-refusal" "$?"
has "$BRIDGE" 'QEMU virt fallback refused by loader'; chk "kernel-bridge-refusal-logged" "$?"
sed -n '/^static int ecam_fallback_probe/,/^}$/p' "$LOADER" > /dev/null
d=$(mktemp -d "${TMPDIR:-/tmp}/x12probe.XXXXXX")
sed -n '/^static int ecam_fallback_probe/,/^}$/p' "$LOADER" > "$d/probe.inc"
{
  printf '%s\n' '#include <stdio.h>' '#include <stdint.h>' '#include <string.h>'
  printf '%s\n' 'typedef uint32_t UINT32; typedef uint64_t UINT64;'
  printf '%s\n' 'static UINT32 seq[8]; static int nseq; static UINT32 hdrv;'
  printf '%s\n' 'static UINT32 mmio_rd32(UINT64 a){ if(a==0) return seq[nseq++]; return hdrv; }'
  cat "$d/probe.inc"
  cat <<'EOF'
static int fails;
static void run(const char *nm, UINT32 a, UINT32 b, UINT32 h, int want){
  UINT32 id = 0xdeadbeef; int got;
  seq[0]=a; seq[1]=b; nseq=0; hdrv=h;
  got = ecam_fallback_probe(0, &id);
  if (got==want && id==a) { printf("PASS probe-%s\n", nm); }
  else { printf("FAIL probe-%s got=%d want=%d id=0x%08x\n", nm, got, want, id); fails=1; }
}
int main(void){
  run("valid-host-bridge", 0x08001b36u, 0x08001b36u, 0, 1);
  run("absent-ffffffff", 0xffffffffu, 0xffffffffu, 0, 0);
  run("unassigned-zero", 0, 0, 0, 0);
  run("unstable", 0x08001b36u, 0x08001b37u, 0, 0);
  run("vendor-ffff", 0x0800ffffu, 0x0800ffffu, 0, 0);
  run("device-ffff", 0xffff1b36u, 0xffff1b36u, 0, 0);
  run("hdrtype-nonzero", 0x08001b36u, 0x08001b36u, (1u<<16), 0);
  { UINT32 id = 1; int got = ecam_fallback_probe(0x001000ULL, &id);
    if (got==0 && id==0) printf("PASS probe-unaligned-base\n");
    else { printf("FAIL probe-unaligned-base got=%d id=0x%x\n", got, id); fails=1; } }
  return fails;
}
EOF
} > "$d/harness.c"
if cc -std=c99 -Wall -Wextra -Werror -o "$d/harness" "$d/harness.c" && "$d/harness"; then chk "ecam-probe-logic-table" 0; else chk "ecam-probe-logic-table" 1; fi
rm -rf "$d"
G=$(git -C "$REPO" grep -l 'QEMU_VIRT_PL011_BASE\|QEMU_VIRT_PL011_SIZE\|QEMU_VIRT_PL011_IRQ\|QEMU_VIRT_GICD_BASE\|QEMU_VIRT_GICD_SIZE\|QEMU_VIRT_GICR_BASE\|QEMU_VIRT_GICR_SIZE_PER_CPU' -- Kernel tools SysApps Applications Frameworks 2>/dev/null | grep -v 'QEMU_VIRT.h' | grep -v 'tools/tests/x1[12]' || true)
[ -z "$G" ]; chk "dead-defines-zero-consumers [$G]" "$?"
if grep -q '#define QEMU_VIRT_PL011_BASE\|#define QEMU_VIRT_GICD_BASE\|#define QEMU_VIRT_GICR_BASE' "$QVH"; then v=1; else v=0; fi
chk "dead-defines-removed-from-header" "$v"
G=$(git -C "$REPO" grep -n -i 'pl031' -- Kernel/xnu/osfmk/arm64 Kernel/ravynkern 2>/dev/null || true)
[ -z "$G" ]; chk "kernel-no-pl031-consumer [$G]" "$?"
has "$LOADER" 'rtc_utc_seconds'; chk "loader-rtc-is-firmware-gettime" "$?"
G=$(git -C "$REPO" grep -n '0x09010000\|0x09010000ULL' -- Kernel/xnu/osfmk/arm64 Kernel/ravynkern "$LOADER" 2>/dev/null || true)
[ -z "$G" ]; chk "no-pl031-virt-address-consumer [$G]" "$?"
G=$(git -C "$REPO" grep -n -i 'virtio-mmio\|virtio_mmio' -- Kernel/xnu/osfmk/arm64 Kernel/ravynkern Kernel/xnu/pexpert/arm 2>/dev/null || true)
[ -z "$G" ]; chk "no-virtio-mmio-consumer [$G]" "$?"
has "$REPO/Kernel/xnu/pexpert/arm/pe_gicv3.c" 'DTGetProperty(entryP, "reg"'; chk "gic-dt-reg-driven" "$?"
G=$(git -C "$REPO" grep -n '0x08000000ULL\|0x080A0000\|0x080a0000' -- Kernel/xnu/pexpert/arm/pe_gicv3.c Kernel/xnu/pexpert/arm/pe_serial.c Kernel/xnu/osfmk/arm64 Kernel/ravynkern 2>/dev/null || true)
[ -z "$G" ]; chk "no-virt-gic-pl011_literals-in-kernel-consumers [$G]" "$?"
has "$REPO/Kernel/xnu/pexpert/arm/pe_serial.c" 'uart_base = ml_io_map(soc_base + reg_prop[0]'; chk "pl011-dt-reg-driven" "$?"
has "$REPO/Kernel/xnu/pexpert/arm/pe_init.c" 'DTLookupEntry(0, "pram"'; chk "panic-log-dt-first" "$?"
has "$REPO/Kernel/xnu/pexpert/arm/pe_init.c" 'qemu-virt-io'; chk "panic-log-fallback-suppressed-on-virt" "$?"
has "$LOADER" 'firmware FDT fw-cfg node'; chk "x11-fwcfg-dt-first-intact" "$?"
has "$LOADER" 'memeq(sig, "QEMU", 4)'; chk "x11-fwcfg-signature-gate-intact" "$?"
has "$LOADER" 'if (!gFacts.have_uart)'; chk "x11-uart-fallback-gate-intact" "$?"
if grep -A3 'RAVYN_HANDOFF_EARLY_UART_OFF' "$STARTS" | grep -q 'cbz.x14'; then v=1; else v=0; fi
chk "x11-published-zero-early-uart-intact" "$v"
has "$BRIDGE" '#if defined(__arm64__)'; chk "bridge-arm64-only-x86-intact" "$?"
G=$(git -C "$REPO" grep -n -E '0x09000000|0x09020000|0x080A0000' -- Kernel/ravynkern 2>/dev/null || true)
[ -z "$G" ]; chk "ravynkern-no-virt-literals [$G]" "$?"
has "$REPO/Kernel/xnu/pexpert/arm/pe_gicv3.c" 'gGicTimerPpi = 30'; chk "timer-ppi-fallback-documented-in-driver" "$?"
if [ "$fail" = "0" ]; then say "RESULT PASS"; else say "RESULT FAIL"; fi
exit "$fail"
