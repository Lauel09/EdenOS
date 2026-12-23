/* SPDX-License-Identifier: MPL-2.0 */
/*
 * CGEventScrollMath.h -- Pure-C scroll-wheel state, scaling, and field
 * getter/setter math shared by Frameworks/CoreGraphics/CGEvent.m and the
 * host ASan/UBSan unit tests.
 */

#ifndef EDEN_COREGRAPHICS_CGEVENT_SCROLL_MATH_H
#define EDEN_COREGRAPHICS_CGEVENT_SCROLL_MATH_H

#include <math.h>
#include <stdint.h>
#include <string.h>

#define CG_SCROLL_FIXED_SCALE 65536.0
#define CG_SCROLL_FIXED_UNIT 65536LL
#define CG_SCROLL_DEFAULT_PPL 10.0
#define CG_SCROLL_SET_DELTA_PPL 8.0

enum {
    CG_SCROLL_UNIT_PIXEL = 0u,
    CG_SCROLL_UNIT_LINE = 1u,
};

enum {
    CG_SCROLL_FIELD_DELTA_AXIS1 = 11u,
    CG_SCROLL_FIELD_DELTA_AXIS2 = 12u,
    CG_SCROLL_FIELD_DELTA_AXIS3 = 13u,
    CG_SCROLL_FIELD_INSTANT_MOUSER = 14u,
    CG_SCROLL_FIELD_IS_CONTINUOUS = 88u,
    CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS1 = 93u,
    CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS2 = 94u,
    CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS3 = 95u,
    CG_SCROLL_FIELD_POINT_DELTA_AXIS1 = 96u,
    CG_SCROLL_FIELD_POINT_DELTA_AXIS2 = 97u,
    CG_SCROLL_FIELD_POINT_DELTA_AXIS3 = 98u,
    CG_SCROLL_FIELD_SCROLL_PHASE = 99u,
    CG_SCROLL_FIELD_SCROLL_COUNT = 100u,
    CG_SCROLL_FIELD_MOMENTUM_PHASE = 123u,
    CG_SCROLL_FIELD_MOMENTUM_OPTION_PHASE = 173u,
    CG_SCROLL_FIELD_ACCEL_DELTA_AXIS2 = 175u,
    CG_SCROLL_FIELD_ACCEL_DELTA_AXIS1 = 176u,
    CG_SCROLL_FIELD_RAW_DELTA_AXIS2 = 177u,
    CG_SCROLL_FIELD_RAW_DELTA_AXIS1 = 178u,
};

typedef struct cg_scroll_state {
    uint32_t units;
    int64_t delta[3];
    int64_t fixed_pt[3];
    double point_delta[3];
    int64_t is_continuous;
    int64_t scroll_phase;
    int64_t momentum_phase;
    int64_t momentum_option_phase;
    int64_t scroll_count;
    int64_t instant_mouser;
    int64_t accel_delta[2];
    int64_t raw_delta[2];
    double pixels_per_line;
} cg_scroll_state_t;

static inline void cg_scroll_state_reset(cg_scroll_state_t *s, double pixels_per_line) {
    if (s == NULL)
        return;
    memset(s, 0, sizeof(*s));
    s->pixels_per_line = (pixels_per_line > 0.0) ? pixels_per_line : CG_SCROLL_DEFAULT_PPL;
}

static inline void cg_scroll_state_set_pixels_per_line(cg_scroll_state_t *s,
                                                       double pixels_per_line) {
    if (s != NULL && pixels_per_line > 0.0)
        s->pixels_per_line = pixels_per_line;
}

/*
 * Initialize scroll-wheel deltas from CGEventCreateScrollWheelEvent inputs.
 * Host macOS probe:
 * - UnitLine wheel1=1: Delta=1, FixedPt=65536 (1.0), Point=10 (10.0), IsContinuous=0
 * - UnitLine wheel1=3: Delta=3, FixedPt=196608 (3.0), Point=30 (30.0), IsContinuous=0
 * - UnitPixel wheel1=25: Delta=2, FixedPt=163840 (2.5), Point=25 (25.0), IsContinuous=1
 * - UnitPixel wheel1=-5: Delta=-1, FixedPt=-32768 (-0.5), Point=-5 (-5.0), IsContinuous=1
 */
static inline int cg_scroll_state_init(cg_scroll_state_t *s, uint32_t units, double pixels_per_line,
                                       uint32_t wheel_count, const int32_t *wheel) {
    if (s == NULL || wheel == NULL || wheel_count == 0u)
        return 0;
    cg_scroll_state_reset(s, pixels_per_line);
    s->units = units;
    s->is_continuous = (units == CG_SCROLL_UNIT_PIXEL) ? 1 : 0;

    uint32_t active = (wheel_count > 3u) ? 3u : wheel_count;
    for (uint32_t i = 0u; i < 3u; i++) {
        int32_t v = (i < active) ? wheel[i] : 0;
        if (units == CG_SCROLL_UNIT_LINE) {
            s->delta[i] = (int64_t)v;
            s->fixed_pt[i] = (int64_t)v * CG_SCROLL_FIXED_UNIT;
            s->point_delta[i] = (double)v * s->pixels_per_line;
        } else {
            double lines = (double)v / s->pixels_per_line;
            int64_t d = (int64_t)lines;
            if (d == 0 && v != 0)
                d = (v > 0) ? 1 : -1;
            s->delta[i] = d;
            s->fixed_pt[i] = (int64_t)llround(lines * CG_SCROLL_FIXED_SCALE);
            s->point_delta[i] = (double)v;
        }
    }
    return 1;
}

/* Map a scroll-wheel axis field to its axis index (0..2), or -1 if unrelated. */
static inline int cg_scroll_field_axis(uint32_t field) {
    switch (field) {
    case CG_SCROLL_FIELD_DELTA_AXIS1:
    case CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS1:
    case CG_SCROLL_FIELD_POINT_DELTA_AXIS1:
        return 0;
    case CG_SCROLL_FIELD_DELTA_AXIS2:
    case CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS2:
    case CG_SCROLL_FIELD_POINT_DELTA_AXIS2:
        return 1;
    case CG_SCROLL_FIELD_DELTA_AXIS3:
    case CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS3:
    case CG_SCROLL_FIELD_POINT_DELTA_AXIS3:
        return 2;
    default:
        return -1;
    }
}

static inline int cg_scroll_state_get_int(const cg_scroll_state_t *s, uint32_t field,
                                          int64_t *out_val) {
    if (out_val != NULL)
        *out_val = 0;
    if (s == NULL || out_val == NULL)
        return 0;
    switch (field) {
    case CG_SCROLL_FIELD_IS_CONTINUOUS:
        *out_val = s->is_continuous ? 1 : 0;
        return 1;
    case CG_SCROLL_FIELD_SCROLL_PHASE:
        *out_val = s->scroll_phase;
        return 1;
    case CG_SCROLL_FIELD_MOMENTUM_PHASE:
        *out_val = s->momentum_phase;
        return 1;
    case CG_SCROLL_FIELD_MOMENTUM_OPTION_PHASE:
        *out_val = s->momentum_option_phase;
        return 1;
    case CG_SCROLL_FIELD_SCROLL_COUNT:
        *out_val = s->scroll_count;
        return 1;
    case CG_SCROLL_FIELD_INSTANT_MOUSER:
        *out_val = s->instant_mouser;
        return 1;
    case CG_SCROLL_FIELD_ACCEL_DELTA_AXIS1:
        *out_val = s->accel_delta[0];
        return 1;
    case CG_SCROLL_FIELD_ACCEL_DELTA_AXIS2:
        *out_val = s->accel_delta[1];
        return 1;
    case CG_SCROLL_FIELD_RAW_DELTA_AXIS1:
        *out_val = s->raw_delta[0];
        return 1;
    case CG_SCROLL_FIELD_RAW_DELTA_AXIS2:
        *out_val = s->raw_delta[1];
        return 1;
    default:
        break;
    }
    int axis = cg_scroll_field_axis(field);
    if (axis < 0)
        return 0;
    switch (field) {
    case CG_SCROLL_FIELD_DELTA_AXIS1:
    case CG_SCROLL_FIELD_DELTA_AXIS2:
    case CG_SCROLL_FIELD_DELTA_AXIS3:
        *out_val = s->delta[axis];
        return 1;
    case CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS1:
    case CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS2:
    case CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS3:
        *out_val = s->fixed_pt[axis];
        return 1;
    case CG_SCROLL_FIELD_POINT_DELTA_AXIS1:
    case CG_SCROLL_FIELD_POINT_DELTA_AXIS2:
    case CG_SCROLL_FIELD_POINT_DELTA_AXIS3:
        *out_val = (int64_t)llround(s->point_delta[axis]);
        return 1;
    default:
        return 0;
    }
}

static inline int cg_scroll_state_set_int(cg_scroll_state_t *s, uint32_t field, int64_t value) {
    if (s == NULL)
        return 0;
    switch (field) {
    case CG_SCROLL_FIELD_IS_CONTINUOUS:
        s->is_continuous = value ? 1 : 0;
        s->units = value ? CG_SCROLL_UNIT_PIXEL : CG_SCROLL_UNIT_LINE;
        return 1;
    case CG_SCROLL_FIELD_SCROLL_PHASE:
        s->scroll_phase = value;
        return 1;
    case CG_SCROLL_FIELD_MOMENTUM_PHASE:
        s->momentum_phase = value;
        return 1;
    case CG_SCROLL_FIELD_MOMENTUM_OPTION_PHASE:
        s->momentum_option_phase = value;
        return 1;
    case CG_SCROLL_FIELD_SCROLL_COUNT:
        s->scroll_count = value;
        return 1;
    case CG_SCROLL_FIELD_INSTANT_MOUSER:
        s->instant_mouser = value;
        return 1;
    case CG_SCROLL_FIELD_ACCEL_DELTA_AXIS1:
        s->accel_delta[0] = value;
        return 1;
    case CG_SCROLL_FIELD_ACCEL_DELTA_AXIS2:
        s->accel_delta[1] = value;
        return 1;
    case CG_SCROLL_FIELD_RAW_DELTA_AXIS1:
        s->raw_delta[0] = value;
        return 1;
    case CG_SCROLL_FIELD_RAW_DELTA_AXIS2:
        s->raw_delta[1] = value;
        return 1;
    default:
        break;
    }
    int axis = cg_scroll_field_axis(field);
    if (axis < 0)
        return 0;
    switch (field) {
    case CG_SCROLL_FIELD_DELTA_AXIS1:
    case CG_SCROLL_FIELD_DELTA_AXIS2:
    case CG_SCROLL_FIELD_DELTA_AXIS3:
        s->delta[axis] = value;
        s->fixed_pt[axis] = value * CG_SCROLL_FIXED_UNIT;
        s->point_delta[axis] = (double)value * CG_SCROLL_SET_DELTA_PPL;
        return 1;
    case CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS1:
    case CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS2:
    case CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS3:
        s->fixed_pt[axis] = value;
        return 1;
    case CG_SCROLL_FIELD_POINT_DELTA_AXIS1:
    case CG_SCROLL_FIELD_POINT_DELTA_AXIS2:
    case CG_SCROLL_FIELD_POINT_DELTA_AXIS3:
        s->point_delta[axis] = (double)value;
        return 1;
    default:
        return 0;
    }
}

static inline int cg_scroll_state_get_double(const cg_scroll_state_t *s, uint32_t field,
                                             double *out_val) {
    if (out_val != NULL)
        *out_val = 0.0;
    if (s == NULL || out_val == NULL)
        return 0;
    switch (field) {
    case CG_SCROLL_FIELD_IS_CONTINUOUS:
        *out_val = s->is_continuous ? 1.0 : 0.0;
        return 1;
    case CG_SCROLL_FIELD_SCROLL_PHASE:
        *out_val = (double)s->scroll_phase;
        return 1;
    case CG_SCROLL_FIELD_MOMENTUM_PHASE:
        *out_val = (double)s->momentum_phase;
        return 1;
    case CG_SCROLL_FIELD_MOMENTUM_OPTION_PHASE:
        *out_val = (double)s->momentum_option_phase;
        return 1;
    case CG_SCROLL_FIELD_SCROLL_COUNT:
        *out_val = (double)s->scroll_count;
        return 1;
    case CG_SCROLL_FIELD_INSTANT_MOUSER:
        *out_val = (double)s->instant_mouser;
        return 1;
    case CG_SCROLL_FIELD_ACCEL_DELTA_AXIS1:
        *out_val = (double)s->accel_delta[0];
        return 1;
    case CG_SCROLL_FIELD_ACCEL_DELTA_AXIS2:
        *out_val = (double)s->accel_delta[1];
        return 1;
    case CG_SCROLL_FIELD_RAW_DELTA_AXIS1:
        *out_val = (double)s->raw_delta[0];
        return 1;
    case CG_SCROLL_FIELD_RAW_DELTA_AXIS2:
        *out_val = (double)s->raw_delta[1];
        return 1;
    default:
        break;
    }
    int axis = cg_scroll_field_axis(field);
    if (axis < 0)
        return 0;
    switch (field) {
    case CG_SCROLL_FIELD_DELTA_AXIS1:
    case CG_SCROLL_FIELD_DELTA_AXIS2:
    case CG_SCROLL_FIELD_DELTA_AXIS3:
        *out_val = (double)s->delta[axis];
        return 1;
    case CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS1:
    case CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS2:
    case CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS3:
        *out_val = (double)s->fixed_pt[axis] / CG_SCROLL_FIXED_SCALE;
        return 1;
    case CG_SCROLL_FIELD_POINT_DELTA_AXIS1:
    case CG_SCROLL_FIELD_POINT_DELTA_AXIS2:
    case CG_SCROLL_FIELD_POINT_DELTA_AXIS3:
        *out_val = s->point_delta[axis];
        return 1;
    default:
        return 0;
    }
}

static inline int cg_scroll_state_set_double(cg_scroll_state_t *s, uint32_t field, double value) {
    if (s == NULL)
        return 0;
    switch (field) {
    case CG_SCROLL_FIELD_IS_CONTINUOUS:
        s->is_continuous = (value != 0.0) ? 1 : 0;
        s->units = (value != 0.0) ? CG_SCROLL_UNIT_PIXEL : CG_SCROLL_UNIT_LINE;
        return 1;
    case CG_SCROLL_FIELD_SCROLL_PHASE:
        s->scroll_phase = (int64_t)llround(value);
        return 1;
    case CG_SCROLL_FIELD_MOMENTUM_PHASE:
        s->momentum_phase = (int64_t)llround(value);
        return 1;
    case CG_SCROLL_FIELD_MOMENTUM_OPTION_PHASE:
        s->momentum_option_phase = (int64_t)llround(value);
        return 1;
    case CG_SCROLL_FIELD_SCROLL_COUNT:
        s->scroll_count = (int64_t)llround(value);
        return 1;
    case CG_SCROLL_FIELD_INSTANT_MOUSER:
        s->instant_mouser = (int64_t)llround(value);
        return 1;
    case CG_SCROLL_FIELD_ACCEL_DELTA_AXIS1:
        s->accel_delta[0] = (int64_t)llround(value);
        return 1;
    case CG_SCROLL_FIELD_ACCEL_DELTA_AXIS2:
        s->accel_delta[1] = (int64_t)llround(value);
        return 1;
    case CG_SCROLL_FIELD_RAW_DELTA_AXIS1:
        s->raw_delta[0] = (int64_t)llround(value);
        return 1;
    case CG_SCROLL_FIELD_RAW_DELTA_AXIS2:
        s->raw_delta[1] = (int64_t)llround(value);
        return 1;
    default:
        break;
    }
    int axis = cg_scroll_field_axis(field);
    if (axis < 0)
        return 0;
    switch (field) {
    case CG_SCROLL_FIELD_DELTA_AXIS1:
    case CG_SCROLL_FIELD_DELTA_AXIS2:
    case CG_SCROLL_FIELD_DELTA_AXIS3:
        s->delta[axis] = (int64_t)value;
        s->fixed_pt[axis] = (int64_t)llround(value * CG_SCROLL_FIXED_SCALE);
        s->point_delta[axis] = value * CG_SCROLL_SET_DELTA_PPL;
        return 1;
    case CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS1:
    case CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS2:
    case CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS3:
        s->fixed_pt[axis] = (int64_t)llround(value * CG_SCROLL_FIXED_SCALE);
        return 1;
    case CG_SCROLL_FIELD_POINT_DELTA_AXIS1:
    case CG_SCROLL_FIELD_POINT_DELTA_AXIS2:
    case CG_SCROLL_FIELD_POINT_DELTA_AXIS3:
        s->point_delta[axis] = value;
        return 1;
    default:
        return 0;
    }
}

#endif /* EDEN_COREGRAPHICS_CGEVENT_SCROLL_MATH_H */
