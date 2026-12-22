#!/bin/sh
# A1c host probe: verify early-boot fixes are in the built arm64 plain kernel.
# Lane A1c (Docs/arm64/A1c.md). Host-only; guest parity is BULKTEST's ladder.
# Checks per fix, binary-level (nm/objdump/strings), never by totals alone.
set -u
cd "$(dirname "$0")/../.." || exit 2
K=../build/sysroot-arm64/System/Library/Kernels/kernel
KC=../build/sysroot-arm64/System/Library/Kernels/kernelcache
pass=0; fail=0
chk() { # chk <name> <status 0/1>
  if [ "$2" = 0 ]; then echo "PASS $1"; pass=$((pass+1));
  else echo "FAIL $1"; fail=$((fail+1)); fi
}
[ -f "$K" ]; chk "plain kernel present ($K)" $?
file "$K" | grep -q "Mach-O 64-bit executable arm64"; chk "plain kernel is Mach-O arm64" $?

sym() { nm "$K" 2>/dev/null | awk -v s="_$1" '$3==s {print $1; exit}'; }
SFC=$(sym start_first_cpu); AVM=$(sym arm_vm_init); SLIDE=$(sym PE_slide_devicetree)
TOK=$(sym ravyn_pl011_trace_ok)
[ -n "$SFC" ] && [ -n "$AVM" ] && [ -n "$SLIDE" ] && [ -n "$TOK" ]
chk "symbols _start_first_cpu/_arm_vm_init/_PE_slide_devicetree present" $?

# Fix1: _arm_vm_init must call _PE_slide_devicetree (!XNU_MONITOR DT slide).
SFC_STOP=$(printf '0x%x' $((0x$SFC + 0x1200)))
objdump -d --start-address=0x$SFC --stop-address=$SFC_STOP "$K" > /tmp/a1c-sfc.txt 2>/dev/null
[ -s /tmp/a1c-sfc.txt ]; chk "objdump _start_first_cpu produced output" $?
AVM_DEC=$((0x$AVM)); AVM_STOP=$(printf '0x%x' $((AVM_DEC + 0x6000)))
objdump -d --start-address=0x$AVM --stop-address=$AVM_STOP "$K" > /tmp/a1c-avm.txt 2>/dev/null
grep -q "bl.*0x$SLIDE <_PE_slide_devicetree>" /tmp/a1c-avm.txt
chk "Fix1: arm_vm_init calls PE_slide_devicetree" $?

# Fix4: _start_first_cpu must NOT clear ravyn_pl011_trace_ok via strb wzr
# (L2 alloc path instead); must contain the xzr zeroing loop.
if grep -q "strb.*wzr" /tmp/a1c-sfc.txt; then _f=1; else _f=0; fi
chk "Fix4: no strb wzr flag-clear in start_first_cpu" $_f
grep -q "str.*xzr" /tmp/a1c-sfc.txt; chk "Fix4: xzr zeroing loop in start_first_cpu" $?

# Fix2/Fix3 + trace strings.
strings "$K" | grep -q "qemu-virt-io"; chk "Fix2: qemu-virt-io string in kernel (panic-log skip)" $?
strings "$K" | grep -q "\[A1b\] arm_init"; chk "A1b C traces present ([A1b] arm_init)" $?
strings "$K" | grep -q "Darwin Kernel Version"; chk "Darwin banner string present (R4 source)" $?
grep -q "avail_cpus >= MAX_CPUS" Kernel/xnu/osfmk/arm64/machine_routines.c
chk "Fix3: MAX_CPUS guard in machine_routines.c source" $?
grep -q "PE_slide_devicetree" Kernel/xnu/osfmk/arm64/arm_vm_init.c
chk "Fix1: PE_slide_devicetree call in arm_vm_init.c source" $?

# Loader boot_args offsets pinned by _Static_assert (uefi_stub_arm64.c).
for off in 8 16 24 32 40 88 96 104 108 720 728; do
  grep -q "boot_args_arm64_t.*== $off" tools/bootloader/uefi_stub_arm64.c || \
  grep -q "offsetof(boot_args_arm64_t.*== $off" tools/bootloader/uefi_stub_arm64.c
  chk "loader _Static_assert boot_args offset $off" $?
done
[ "$(grep -c '_Static_assert(sizeof(boot_args_arm64_t) == 736' tools/bootloader/uefi_stub_arm64.c)" = 1 ]
chk "loader _Static_assert sizeof(boot_args)==736" $?

# kernelcache shadowing hazard (mkimage.sh:771): warn loudly if the staged
# kernelcache predates Fix1/Fix4 -- it replaces the plain kernel on the ESP.
if [ -f "$KC" ]; then
  KC_SLIDE=$(nm "$KC" 2>/dev/null | awk '$3=="_PE_slide_devicetree"{print $1; exit}')
  if [ -n "$KC_SLIDE" ]; then
    objdump -d --start-address=0x$AVM --stop-address=$AVM_STOP "$KC" 2>/dev/null | \
      grep -q "bl.*0x$KC_SLIDE <_PE_slide_devicetree>"
    _kc=$?
  else _kc=1; fi
  if [ "$_kc" = 0 ]; then echo "PASS kernelcache contains Fix1 slide call";
    pass=$((pass+1));
  else echo "WARN kernelcache LACKS Fix1 slide call: mkimage will stage it over plain kernel (mkimage.sh:771) -- boot plain kernel explicitly";
    fail=$((fail+1)); fi
else
  echo "PASS kernelcache absent (no shadowing)"; pass=$((pass+1))
fi

# x86_64 sysroot untouched (reference kernel must not be the arm64 build).
XK=../build/sysroot/System/Library/Kernels/kernel
if [ -f "$XK" ]; then
  file "$XK" | grep -q "x86_64"; chk "x86_64 sysroot kernel still x86_64 (untouched)" $?
else
  echo "INFO x86_64 sysroot kernel absent (skipped)"; pass=$((pass+1))
fi

echo "A1c-early-boot-audit: pass=$pass fail=$fail"
[ "$fail" = 0 ]
