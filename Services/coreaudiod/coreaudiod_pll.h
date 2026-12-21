/* SPDX-License-Identifier: MPL-2.0 */
/*
 * coreaudiod_pll.h -- 2nd-order PI/PLL hardware audio clock tracker.
 */

#ifndef EDEN_COREAUDIOD_PLL_H
#define EDEN_COREAUDIOD_PLL_H

#include "coreaudiod_proto.h"
#include <stdint.h>

typedef struct {
    double   nominal_rate;
    double   rate_scalar;
    double   integrator;
    double   kp;
    double   ki;
    uint64_t anchor_host_ns;
    uint64_t anchor_sample;
    uint64_t last_host_ns;
    uint64_t last_sample;
    uint64_t zero_host_ticks;
    uint64_t zero_sample;
    bool     initialized;
} ca_pll_t;

void ca_pll_init(ca_pll_t *pll, double nominal_rate);
void ca_pll_reset(ca_pll_t *pll, double nominal_rate);

/* Feed an ISR-captured (host_ticks, host_ns, sample_frames) pair.
 * Strictly RT-safe (no allocations, no locks, bounded arithmetic). */
void ca_pll_update(ca_pll_t *pll, uint64_t host_ticks, uint64_t host_ns,
                   uint64_t sample_frames);

/* Publish current PLL state into the shared CoreAudioClockSnapshot via seqlock. */
void ca_pll_publish(const ca_pll_t *pll,
                    CoreAudioClockSnapshot *snap,
                    uint64_t host_ticks,
                    uint64_t host_ns,
                    uint64_t sample_frames,
                    uint32_t period_frames,
                    uint32_t latency_frames,
                    uint32_t safety_offset_frames,
                    uint32_t hw_running,
                    uint64_t xrun_count,
                    uint64_t mix_cycles,
                    uint32_t hw_device_count);

#endif /* EDEN_COREAUDIOD_PLL_H */
