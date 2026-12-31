/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * NSTextSelectionDirtyRange.h -- Pure C helper computing the minimal dirty
 * character/glyph ranges (symmetric difference) between two selections.
 */
#ifndef EDEN_TEXT_SELECTION_DIRTY_RANGE_H
#define EDEN_TEXT_SELECTION_DIRTY_RANGE_H

#include <stddef.h>
#include <stdint.h>

typedef struct eden_text_range {
    size_t location;
    size_t length;
} eden_text_range_t;

/*
 * Computes up to two disjoint non-empty ranges representing the symmetric
 * difference (a \ b) U (b \ a) between selection ranges a and b.
 *
 * Returns the number of output ranges written to out[0..1] (0, 1, or 2):
 *   - 0 when both ranges are equal or both are empty.
 *   - 1 when one range is empty, or when they share a start or end endpoint
 *       (extending/shrinking drag).
 *   - 2 when they are disjoint and non-empty, or when both endpoints moved.
 */
static inline size_t eden_text_selection_dirty_ranges(eden_text_range_t a,
                                                      eden_text_range_t b,
                                                      eden_text_range_t out[2]) {
    if (out == NULL) {
        return 0;
    }

    int a_empty = (a.length == 0);
    int b_empty = (b.length == 0);

    if (a_empty && b_empty) {
        return 0;
    }
    if (a_empty) {
        out[0] = b;
        return 1;
    }
    if (b_empty) {
        out[0] = a;
        return 1;
    }

    /* Saturating end calculation to prevent overflow. */
    size_t a_start = a.location;
    size_t a_end = (a.length > SIZE_MAX - a.location) ? SIZE_MAX : (a.location + a.length);
    size_t b_start = b.location;
    size_t b_end = (b.length > SIZE_MAX - b.location) ? SIZE_MAX : (b.location + b.length);

    if (a_start == b_start && a_end == b_end) {
        return 0;
    }

    /* Disjoint (or adjacent without overlap): return both ranges ordered. */
    if (a_end <= b_start) {
        out[0] = a;
        out[1] = b;
        return 2;
    }
    if (b_end <= a_start) {
        out[0] = b;
        out[1] = a;
        return 2;
    }

    /* Overlapping: return non-empty prefix and suffix delta ranges. */
    size_t count = 0;
    size_t min_start = (a_start < b_start) ? a_start : b_start;
    size_t max_start = (a_start > b_start) ? a_start : b_start;
    if (max_start > min_start) {
        out[count].location = min_start;
        out[count].length = max_start - min_start;
        count++;
    }

    size_t min_end = (a_end < b_end) ? a_end : b_end;
    size_t max_end = (a_end > b_end) ? a_end : b_end;
    if (max_end > min_end) {
        out[count].location = min_end;
        out[count].length = max_end - min_end;
        count++;
    }

    return count;
}

#endif /* EDEN_TEXT_SELECTION_DIRTY_RANGE_H */
