#!/bin/sh
# A1b host probe: arm64 kernel carries the early-trace instrumentation,
# hack.s exports real OSSpinLock*, x86_64 sysroot untouched. Host-only.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT"
K=../build/sysroot-arm64/System/Library/Kernels/kernel
TC=../build/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
fails=0
chk() { if [ "$2" = "yes" ]; then printf 'PASS %s\n' "$1"; else printf 'FAIL %s\n' "$1"; fails=$((fails+1)); fi; }

[ -f "$K" ] && chk "kernel exists" yes || chk "kernel exists" no
file "$K" 2>/dev/null | grep -q 'Mach-O 64-bit executable arm64' && chk "kernel is arm64 Mach-O" yes || chk "kernel is arm64 Mach-O" no

for s in '[A1b] arm_init' '[A1b] cpu_bootstrap done' '[A1b] kernel_early_bootstrap done' '[A1b] arm_vm_init' '[A1b] PE_init_platform(FALSE)' 'Darwin Kernel Version'; do
  strings "$K" 2>/dev/null | grep -qF "$s" && chk "trace string: $s" yes || chk "trace string: $s" no
done

"$TC/nm" "$K" 2>/dev/null | grep -q 'ravyn_pl011_trace_ok' && chk "ravyn_pl011_trace_ok symbol" yes || chk "ravyn_pl011_trace_ok symbol" no

# hack.s arm64 branch: real defs, no alias to undefined target
grep -q '^_OSSpinLockTry:' Libraries/libfirehose_kernel/hack.s && chk "hack.s defines _OSSpinLockTry" yes || chk "hack.s defines _OSSpinLockTry" no
grep -q '^_OSSpinLockLock:' Libraries/libfirehose_kernel/hack.s && chk "hack.s defines _OSSpinLockLock" yes || chk "hack.s defines _OSSpinLockLock" no
grep -q '_OSSpinLockLock = _OSSpinLockTry' Libraries/libfirehose_kernel/hack.s && chk "hack.s alias bug gone" no || chk "hack.s alias bug gone" yes

# x86_64 sysroot untouched: its kernel must still be the x86_64 one
file ../build/sysroot/System/Library/Kernels/kernel 2>/dev/null | grep -q 'x86_64' && chk "x86_64 sysroot kernel untouched" yes || chk "x86_64 sysroot kernel untouched" no

[ "$fails" = 0 ] && echo "A1B-EARLY-TRACE PASS" || echo "A1B-EARLY-TRACE FAIL fails=$fails"
exit "$fails"
