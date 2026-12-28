/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockAnim.h"

#include <math.h>
#include <string.h>
#include <time.h>

uint64_t dock_anim_now_ns(void) {
    struct timespec ts;
#if defined(CLOCK_UPTIME_RAW)
    clock_gettime(CLOCK_UPTIME_RAW, &ts);
#else
    clock_gettime(CLOCK_MONOTONIC, &ts);
#endif
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

void dock_anim_init(dock_anim_state_t *a) {
    if (!a)
        return;
    memset(a, 0, sizeof(*a));
}

void dock_anim_set_hover(dock_anim_state_t *a, bool active, double axis_pos_px, uint64_t now_ns) {
    if (!a)
        return;
    a->mag_target = active ? 1.0 : 0.0;
    if (active) {
        if (!a->pointer_valid) {
            a->pointer_valid = 1;
            a->pointer_current = axis_pos_px;
        }
        a->pointer_target = axis_pos_px;
    }
    if (a->last_step_ns == 0 || now_ns < a->last_step_ns)
        a->last_step_ns = now_ns;
    if (a->next_frame_ns == 0 || a->next_frame_ns > now_ns)
        a->next_frame_ns = now_ns;
}

void dock_anim_shift_pointer(dock_anim_state_t *a, double delta_px) {
    if (!a || !a->pointer_valid || fabs(delta_px) < 1e-6)
        return;
    a->pointer_current += delta_px;
    a->pointer_target += delta_px;
}

void dock_anim_cancel_hover(dock_anim_state_t *a) {
    if (!a)
        return;
    a->mag_current = 0.0;
    a->mag_target = 0.0;
    a->pointer_valid = 0;
    a->pointer_current = 0.0;
    a->pointer_target = 0.0;
}

void dock_anim_start_bounce(dock_anim_state_t *a, const char *name, const char *path,
                            uint64_t now_ns) {
    if (!a)
        return;
    a->bounce_active = 1;
    a->bounce_stopping = 0;
    a->bounce_start_ns = now_ns;
    a->bounce_offset_pt = 0.0;
    a->bounce_name[0] = '\0';
    a->bounce_path[0] = '\0';
    if (name) {
        strncpy(a->bounce_name, name, sizeof(a->bounce_name) - 1);
        a->bounce_name[sizeof(a->bounce_name) - 1] = '\0';
    }
    if (path) {
        strncpy(a->bounce_path, path, sizeof(a->bounce_path) - 1);
        a->bounce_path[sizeof(a->bounce_path) - 1] = '\0';
    }
    if (a->last_step_ns == 0 || now_ns < a->last_step_ns)
        a->last_step_ns = now_ns;
    a->next_frame_ns = now_ns;
}

void dock_anim_stop_bounce(dock_anim_state_t *a, bool immediate) {
    if (!a || !a->bounce_active)
        return;
    if (immediate) {
        a->bounce_active = 0;
        a->bounce_stopping = 0;
        a->bounce_offset_pt = 0.0;
        return;
    }
    a->bounce_stopping = 1;
}

bool dock_anim_is_active(const dock_anim_state_t *a) {
    if (!a)
        return false;
    if (a->bounce_active)
        return true;
    if (fabs(a->mag_current - a->mag_target) > DOCK_ANIM_EPSILON)
        return true;
    if (a->pointer_valid && a->mag_target > 0.0 &&
        fabs(a->pointer_current - a->pointer_target) > 0.25)
        return true;
    return false;
}

bool dock_anim_step(dock_anim_state_t *a, uint64_t now_ns, bool *out_bounce_finished) {
    if (out_bounce_finished)
        *out_bounce_finished = false;
    if (!a)
        return false;

    double dt = 0.0;
    if (a->last_step_ns != 0 && now_ns > a->last_step_ns) {
        dt = (double)(now_ns - a->last_step_ns) / 1e9;
        /* Clamp large pauses (e.g. VM suspend/resume) so springs stay stable. */
        if (dt > 0.1)
            dt = 0.1;
    }
    a->last_step_ns = now_ns;

    bool changed = false;

    /* 1. Hover magnification envelope (interruptible exponential ease). */
    double mag_diff = a->mag_target - a->mag_current;
    if (fabs(mag_diff) > DOCK_ANIM_EPSILON) {
        double tau =
            (a->mag_target > a->mag_current) ? DOCK_ANIM_MAG_TAU_IN_SEC : DOCK_ANIM_MAG_TAU_OUT_SEC;
        double alpha = (dt > 0.0) ? (1.0 - exp(-dt / tau)) : 0.0;
        double next_mag = a->mag_current + mag_diff * alpha;
        if (fabs(a->mag_target - next_mag) <= DOCK_ANIM_EPSILON)
            next_mag = a->mag_target;
        if (next_mag < 0.0)
            next_mag = 0.0;
        if (next_mag > 1.0)
            next_mag = 1.0;
        if (fabs(next_mag - a->mag_current) > 1e-6) {
            a->mag_current = next_mag;
            changed = true;
        }
    } else if (a->mag_current != a->mag_target) {
        a->mag_current = a->mag_target;
        changed = true;
    }

    if (a->mag_current == 0.0 && a->mag_target == 0.0) {
        a->pointer_valid = 0;
    }

    /* 2. Pointer primary-axis smoothing (fast exponential follow). */
    if (a->pointer_valid) {
        double ptr_diff = a->pointer_target - a->pointer_current;
        if (fabs(ptr_diff) > 0.25) {
            double alpha = (dt > 0.0) ? (1.0 - exp(-dt / DOCK_ANIM_POINTER_TAU_SEC)) : 0.0;
            double next_ptr = a->pointer_current + ptr_diff * alpha;
            if (fabs(a->pointer_target - next_ptr) <= 0.25)
                next_ptr = a->pointer_target;
            if (fabs(next_ptr - a->pointer_current) > 1e-4) {
                a->pointer_current = next_ptr;
                changed = true;
            }
        } else if (a->pointer_current != a->pointer_target) {
            a->pointer_current = a->pointer_target;
            changed = true;
        }
    }

    /* 3. Parabolic gravity launch bounce (finishes current hop cleanly on stop). */
    if (a->bounce_active) {
        double elapsed_s =
            (now_ns >= a->bounce_start_ns) ? ((double)(now_ns - a->bounce_start_ns) / 1e9) : 0.0;
        if (elapsed_s >= DOCK_ANIM_BOUNCE_TIMEOUT_SEC)
            a->bounce_stopping = 1;

        double period = DOCK_ANIM_BOUNCE_PERIOD_SEC;
        double prev_cycles = floor(fmax(0.0, elapsed_s - dt) / period);
        double cur_cycles = floor(elapsed_s / period);
        double u = fmod(elapsed_s, period) / period;

        if (a->bounce_stopping &&
            ((cur_cycles > prev_cycles && elapsed_s > 0.0) || u < 0.04 || u > 0.96 ||
             elapsed_s >= DOCK_ANIM_BOUNCE_TIMEOUT_SEC + period)) {
            a->bounce_active = 0;
            a->bounce_stopping = 0;
            if (a->bounce_offset_pt != 0.0) {
                a->bounce_offset_pt = 0.0;
                changed = true;
            }
            if (out_bounce_finished)
                *out_bounce_finished = true;
        } else {
            /* Parabolic gravity arc: 4 * u * (1 - u) peaks at 1.0 when u = 0.5. */
            double arc = 4.0 * u * (1.0 - u);
            double next_off = -DOCK_ANIM_BOUNCE_HEIGHT_PT * arc;
            if (fabs(next_off - a->bounce_offset_pt) > 0.05) {
                a->bounce_offset_pt = next_off;
                changed = true;
            }
        }
    }

    if (dock_anim_is_active(a)) {
        a->next_frame_ns = now_ns + DOCK_ANIM_FRAME_NS;
    } else {
        a->next_frame_ns = 0;
    }
    return changed;
}

double dock_anim_next_timeout_sec(const dock_anim_state_t *a, uint64_t now_ns) {
    if (!a || !dock_anim_is_active(a))
        return DOCK_ANIM_IDLE_SEC;
    if (a->next_frame_ns == 0 || now_ns >= a->next_frame_ns)
        return 0.0;
    double rem = (double)(a->next_frame_ns - now_ns) / 1e9;
    if (rem > DOCK_ANIM_FRAME_SEC)
        rem = DOCK_ANIM_FRAME_SEC;
    return rem;
}
