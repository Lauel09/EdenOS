#!/bin/sh
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPO=$(CDPATH= cd -- "$HERE/../.." && pwd)
LOADER="$REPO/tools/bootloader/uefi_stub_arm64.c"
STARTS="$REPO/Kernel/xnu/osfmk/arm64/start.s"
ARMVM="$REPO/Kernel/xnu/osfmk/arm64/arm_vm_init.c"
fail=0
say() { printf '%s\n' "$*"; }
chk() { if [ "$2" = "0" ]; then say "PASS $1"; else say "FAIL $1"; fail=1; fi; }
has() { grep -qF "$2" "$1" 2>/dev/null; }
G=$(git -C "$REPO" grep -n -E 'GICR_SCAN_BASE_FALLBACK|GICD_BASE_FALLBACK|ECAM_BASE_FALLBACK|MMIO32_BASE_FALLBACK|PIO_BASE_FALLBACK' -- tools/bootloader/uefi_stub_arm64.c)
say "loader fallback defines/uses:"
printf '%s\n' "$G"
n=$(printf '%s\n' "$G" | grep -c 'GICR_SCAN_BASE_FALLBACK' || true)
[ "$n" -ge 2 ]; chk "gicr-fallback-defined-and-used count=$n" "$?"
n=$(grep -c '0x080A0000' "$LOADER" || true)
[ "$n" = "1" ]; chk "gicr-literal-only-in-define count=$n" "$?"
for lit in '0x08000000ULL' '0x4010000000ULL' '0x10000000ULL' '0x3eff0000ULL'; do
  n=$(grep -c "$lit" "$LOADER" || true)
  lim=1; [ "$lit" = '0x10000000ULL' ] && lim=2
  [ "$n" -le "$lim" ]; chk "literal-$lit-only-in-define+ecamsize count=$n" "$?"
done
has "$LOADER" 'if (!gFacts.have_uart)'; chk "uart-fallback-gated-have_uart" "$?"
has "$LOADER" 'if (!gFacts.have_gic)'; chk "gic-fallback-gated-have_gic" "$?"
has "$LOADER" 'if (!gFacts.have_pci)'; chk "ecam-fallback-gated-have_pci" "$?"
has "$LOADER" 'if (!gFacts.have_mmio32)'; chk "mmio32-fallback-gated-have_mmio32" "$?"
has "$LOADER" 'if (!gFacts.have_pio)'; chk "pio-fallback-gated-have_pio" "$?"
has "$LOADER" 'no firmware GICR base'; chk "gicr-scan-zero-base-guard" "$?"
has "$LOADER" 'QEMU-virt fallback'; chk "fwcfg-fallback-labelled" "$?"
has "$LOADER" 'memeq(sig, "QEMU", 4)'; chk "fwcfg-signature-gate" "$?"
n=$(grep -c '0x09000000' "$STARTS" || true)
[ "$n" -ge 3 ]; chk "start-fallback-sites-documented count=$n" "$?"
if grep -A3 'RAVYN_HANDOFF_EARLY_UART_OFF' "$STARTS" | grep -q 'cbz.x14'; then v=1; else v=0; fi
chk "start-handoff-published-zero-honoured" "$v"
has "$ARMVM" 'DTFindEntry("boot-console"'; chk "armvm-alias-dt-resolved" "$?"
G=$(git -C "$REPO" grep -l 'QEMU_VIRT_GICD_BASE\|QEMU_VIRT_GICR_BASE\|QEMU_VIRT_PL011_BASE' -- Kernel tools/bootloader 2>/dev/null | grep -v 'QEMU_VIRT.h' || true)
[ -z "$G" ]; chk "qemu_virt-gic-pl011-defines-no-consumers [$G]" "$?"
G=$(git -C "$REPO" grep -n -E '0x09000000|0x09020000|0x080A0000' -- Kernel/ravynkern 2>/dev/null || true)
[ -z "$G" ]; chk "ravynkern-no-virt-literals [$G]" "$?"
has "$REPO/Kernel/xnu/pexpert/arm/pe_gicv3.c" 'DTGetProperty(entryP, "reg"'; chk "pe_gicv3-dt-reg-driven" "$?"
has "$REPO/Kernel/xnu/pexpert/arm/pe_serial.c" 'uart_base = ml_io_map(soc_base + reg_prop[0]'; chk "pe_serial-dt-reg-driven" "$?"
if [ "$fail" = "0" ]; then say "RESULT PASS"; else say "RESULT FAIL"; fi
exit "$fail"
