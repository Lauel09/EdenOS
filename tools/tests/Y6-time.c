/*
 * Y6-time.c -- mach_absolute_time / CLOCK_MONOTONIC parity probe.
 *
 * On Apple x86_64 mach_timebase_info is 1/1; on Apple silicon it is 125/3.
 * The architecture-specific ratio is recorded, and the two clocks are
 * checked for agreement after conversion.
 *
 * Apple: <mach/mach_time.h>, <time.h> CLOCK_MONOTONIC; host probe macOS 26.0.
 */
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <mach/mach_time.h>

static uint64_t
nsec_of(struct timespec ts)
{
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

int
main(void)
{
    mach_timebase_info_data_t tb;
    struct timespec a, b;
    uint64_t m0, m1, mns, cns, diff;
    int cr;

    memset(&tb, 0, sizeof(tb));
    mach_timebase_info(&tb);
    printf("Y6-TIME-BEGIN\n");
    printf("timebase_num=%u\n", tb.numer);
    printf("timebase_den=%u\n", tb.denom);

    m0 = mach_absolute_time();
    cr = clock_gettime(CLOCK_MONOTONIC, &a);
    printf("clock_monotonic_ok=%d\n", cr == 0 ? 1 : 0);
    /* short busy loop; means the two clock reads are nearly simultaneous */
    { volatile unsigned long i; for (i = 0; i < 200000; i++) { } }
    clock_gettime(CLOCK_MONOTONIC, &b);
    m1 = mach_absolute_time();

    mns = ((m1 - m0) * (uint64_t)tb.numer) / (uint64_t)tb.denom;
    cns = nsec_of(b) - nsec_of(a);
    diff = mns > cns ? mns - cns : cns - mns;
    printf("mach_delta_ns=%llu\n", (unsigned long long)mns);
    printf("clock_delta_ns=%llu\n", (unsigned long long)cns);
    /* Both clocks advance together and agree within 10 ms. */
    printf("agree=%d\n", (cr == 0 && mns > 0 && cns > 0 && diff < 10000000ULL) ? 1 : 0);
    printf("Y6-TIME-END\n");
    return 0;
}
