/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_ANIM_H
#define DOCK_ANIM_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 60 Hz frame pacing interval while any animation is active (16.667 ms). */
#define DOCK_ANIM_FRAME_NS 16666667ULL
#define DOCK_ANIM_FRAME_SEC (1.0 / 60.0)
#define DOCK_ANIM_IDLE_SEC 60.0

/* Hover magnification envelope time constants (seconds). */
#define DOCK_ANIM_MAG_TAU_IN_SEC 0.045
#define DOCK_ANIM_MAG_TAU_OUT_SEC 0.055
#define DOCK_ANIM_POINTER_TAU_SEC 0.018
#define DOCK_ANIM_EPSILON 0.002

/* Launch bounce physics (parabolic gravity hop), tracked per tile so several
 * apps can bounce simultaneously. */
#define DOCK_ANIM_BOUNCE_PERIOD_SEC 0.68
#define DOCK_ANIM_BOUNCE_HEIGHT_PT 20.0
#define DOCK_ANIM_BOUNCE_TIMEOUT_SEC 5.0
#define DOCK_ANIM_MAX_BOUNCES 16

typedef struct dock_bounce_entry {
    int active;
    int stopping;
    uint64_t start_ns;
    double offset_pt;
    char name[64];
    char path[256];
} dock_bounce_entry_t;

typedef struct dock_anim_state {
    uint64_t last_step_ns;
    uint64_t next_frame_ns;

    /* Hover magnification envelope [0.0 .. 1.0] */
    double mag_current;
    double mag_target;

    /* Smooth pointer position along the Dock's primary axis (backing pixels) */
    int pointer_valid;
    double pointer_current;
    double pointer_target;

    /* Per-tile launch bounces (interruptible: each finishes its hop cleanly to 0) */
    dock_bounce_entry_t bounces[DOCK_ANIM_MAX_BOUNCES];
} dock_anim_state_t;

/* Monotonic clock in nanoseconds (never jumps backward). */
uint64_t dock_anim_now_ns(void);

/* Initialize animation state to settled idle. */
void dock_anim_init(dock_anim_state_t *a);

/* Set hover target. Interruptible: smoothly eases from current mag_current
 * and pointer_current without snapping. Restarts the clock when starting
 * from rest and never forces a step faster than 60 Hz. */
void dock_anim_set_hover(dock_anim_state_t *a, bool active, double axis_pos_px, uint64_t now_ns);

/* Adjust smooth pointer position when the Dock window origin shifts along its
 * primary axis (e.g. a tile is added or removed while hovering). */
void dock_anim_shift_pointer(dock_anim_state_t *a, double delta_px);

/* Immediately clear hover (e.g. lock screen or overlay open) without bounce reset. */
void dock_anim_cancel_hover(dock_anim_state_t *a);

/* Start a launch bounce for the given app name/path without disturbing other
 * active app bounces. Restarts the clock when starting from rest. */
void dock_anim_start_bounce(dock_anim_state_t *a, const char *name, const char *path,
                            uint64_t now_ns);

/* Request bounce stop for a specific app (matching path or name). Finishes the
 * current hop cleanly down to baseline (0) when immediate=false. */
void dock_anim_stop_bounce_for(dock_anim_state_t *a, const char *name, const char *path,
                               bool immediate);

/* Request bounce stop for all active bounces. Pass immediate=true only on lock
 * screen or hard reset. */
void dock_anim_stop_bounce(dock_anim_state_t *a, bool immediate);

/* True when at least one app bounce is currently active. */
bool dock_anim_has_active_bounce(const dock_anim_state_t *a);

/* Current vertical bounce offset (points, <= 0.0) for the given tile name/path. */
double dock_anim_bounce_offset_for(const dock_anim_state_t *a, const char *name, const char *path);

/* Advance all active animations to now_ns using exact elapsed frame time dt.
 * Enforces the 60 Hz frame pacing gate (returns false if now_ns < next_frame_ns).
 * Returns true if any visual state changed and a redraw is needed.
 * Sets *out_bounce_finished = true on any frame a bounce completes. */
bool dock_anim_step(dock_anim_state_t *a, uint64_t now_ns, bool *out_bounce_finished);

/* True when any animation (hover zoom, pointer smoothing, or launch bounce)
 * has not yet settled to its target. */
bool dock_anim_is_active(const dock_anim_state_t *a);

/* Exact sleep timeout in seconds until the next 60 Hz frame, or DOCK_ANIM_IDLE_SEC
 * when completely idle. */
double dock_anim_next_timeout_sec(const dock_anim_state_t *a, uint64_t now_ns);

#ifdef __cplusplus
}
#endif

#endif /* DOCK_ANIM_H */
