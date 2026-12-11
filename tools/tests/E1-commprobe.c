/* E1 commpage probe: print the CPU counts that userland (notably
 * libsystem_malloc/malloc.c) reads from the commpage.  Host output is in
 * E1-commprobe.host.txt; the host is Apple Silicon, so that file is an
 * expected-values file citing the SDK header, not a host run.
 * Source: SDK xnu osfmk/i386/cpu_capabilities.h:
 *   _COMM_PAGE64_BASE_ADDRESS 0x7fffffe00000 (line 133)
 *   CPU_CAPABILITIES64 +0x010 (182), NCPUS +0x022 (188),
 *   PHYSICAL_CPUS +0x035 (197), LOGICAL_CPUS +0x036 (198),
 *   kNumCPUsShift 16 (60).
 * arm64 base differs (lane A10): osfmk/arm/cpu_capabilities.h:117
 * _COMM_PAGE64_BASE_ADDRESS 0xFFFFC000 (LP64 userland, lines 134-135);
 * field offsets are identical (+0x035/+0x036, lines 193-194).
 */
#include <stdio.h>
#include <stdint.h>
#include <sys/sysctl.h>

#if defined(__arm64__)
#define BASE ((volatile unsigned char *)0x0000000FFFFFC000ULL)
#else
#define BASE ((volatile unsigned char *)0x00007fffffe00000ULL)
#endif
#define U8(off)  BASE[off]
#define U64(off) (*(volatile uint64_t *)(void *)(BASE + off))

int main(void) {
    printf("E1-COMM-PHYS=%u\n", U8(0x035));
    printf("E1-COMM-LOGICAL=%u\n", U8(0x036));
    printf("E1-COMM-NCPUS=%u\n", U8(0x022));
    printf("E1-COMM-CAPSNCPU=%u\n", (unsigned)((U64(0x010) >> 16) & 0xff));
    int n = 0, a = 0, p = 0, l = 0;
    size_t s = sizeof(n);
    sysctlbyname("hw.ncpu", &n, &s, NULL, 0);
    s = sizeof(a); sysctlbyname("hw.activecpu", &a, &s, NULL, 0);
    s = sizeof(p); sysctlbyname("hw.physicalcpu", &p, &s, NULL, 0);
    s = sizeof(l); sysctlbyname("hw.logicalcpu", &l, &s, NULL, 0);
    printf("E1-SYSCTL-NCPU=%d ACTIVE=%d PHYS=%d LOGICAL=%d\n", n, a, p, l);
    return 0;
}
