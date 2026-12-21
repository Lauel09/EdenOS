/* SPDX-License-Identifier: MPL-2.0 */
/*
 * coreaudiod_pll.c -- 2nd-order PI/PLL hardware audio clock tracker.
 *
 * Tracks hardware (mach_absolute_time(), dma_frame_pos) pairs to compute a
 * smooth, drift-compensated mRateScalar within [0.99, 1.01] and publishes
 * zero-lock snapshots into CoreAudioClockSnapshot.
 */

#include "coreaudiod_pll.h"
#include <math.h>
#include <string.h>

void ca_pll_init(ca_pll_t *pll, double nominal_rate) {
    memset(pll, 0, sizeof(*pll));
    pll->nominal_rate = (nominal_rate > 1000.0) ? nominal_rate : 48000.0;
    pll->rate_scalar  = 1.0;
    /* Critically damped 2nd-order PI filter (~1.5 s time constant) */
    const double omega = 2.0 * 3.141592653589793 / 1.5;
    pll->kp = 1.41421356 * omega;
    pll->ki = omega * omega * 0.25;
}

void ca_pll_reset(ca_pll_t *pll, double nominal_rate) {
    ca_pll_init(pll, nominal_rate);
}

void ca_pll_update(ca_pll_t *pll, uint64_t host_ticks, uint64_t host_ns,
                   uint64_t sample_frames) {
    if (!pll->initialized) {
        pll->anchor_host_ns  = host_ns;
        pll->anchor_sample   = sample_frames;
        pll->last_host_ns    = host_ns;
        pll->last_sample     = sample_frames;
        pll->zero_host_ticks = host_ticks;
        pll->zero_sample     = sample_frames;
        pll->rate_scalar     = 1.0;
        pll->integrator      = 0.0;
        pll->initialized     = true;
        return;
    }

    if (host_ns <= pll->last_host_ns || sample_frames <= pll->last_sample) {
        return;
    }

    double dt_s = (double)(host_ns - pll->last_host_ns) * 1e-9;
    double ds   = (double)(sample_frames - pll->last_sample);

    /* Reject huge pauses (e.g., TCG scheduling hiccup > 250 ms) without poisoning PLL */
    if (dt_s <= 1e-4 || dt_s > 0.25) {
        pll->last_host_ns = host_ns;
        pll->last_sample  = sample_frames;
        return;
    }

    double inst_rate = (ds / dt_s) / pll->nominal_rate;
    /* Clamp instantaneous measurement to plausible crystal/emulation bounds */
    if (inst_rate < 0.99) inst_rate = 0.99;
    if (inst_rate > 1.01) inst_rate = 1.01;

    double err = inst_rate - pll->rate_scalar;
    pll->integrator += pll->ki * err * dt_s;
    if (pll->integrator < -0.005) pll->integrator = -0.005;
    if (pll->integrator >  0.005) pll->integrator =  0.005;

    double next_scalar = pll->rate_scalar + (pll->kp * err + pll->integrator) * dt_s;
    if (isnan(next_scalar) || next_scalar < 0.99) next_scalar = 0.99;
    if (next_scalar > 1.01) next_scalar = 1.01;

    pll->rate_scalar  = next_scalar;
    pll->last_host_ns = host_ns;
    pll->last_sample  = sample_frames;
}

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
                    uint32_t hw_device_count) {
    if (!snap) return;

    uint64_t s = atomic_load_explicit(&snap->seq, memory_order_relaxed);
    atomic_store_explicit(&snap->seq, s + 1ULL, memory_order_release);

    snap->magic                 = CA_CLOCK_MAGIC;
    snap->version               = CA_PROTO_VERSION;
    snap->host_time_ticks       = host_ticks;
    snap->host_time_ns          = host_ns;
    snap->sample_time           = sample_frames;
    snap->nominal_sample_rate   = pll ? pll->nominal_rate : (double)CA_DEFAULT_HW_RATE;
    snap->rate_scalar           = pll ? pll->rate_scalar : 1.0;
    snap->zero_timestamp_host   = pll ? pll->zero_host_ticks : host_ticks;
    snap->zero_timestamp_sample = pll ? pll->zero_sample : 0ULL;
    snap->period_frames         = period_frames;
    snap->device_latency_frames = latency_frames;
    snap->safety_offset_frames  = safety_offset_frames;
    snap->hw_running            = hw_running;
    snap->xrun_count            = xrun_count;
    snap->mix_cycles            = mix_cycles;
    snap->hw_device_count       = hw_device_count;

    atomic_store_explicit(&snap->seq, s + 2ULL, memory_order_release);
}
