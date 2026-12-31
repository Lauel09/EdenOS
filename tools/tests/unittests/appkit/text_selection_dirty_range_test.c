/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * text_selection_dirty_range_test.c -- Host ASan/UBSan test for the pure C
 * symmetric-difference dirty selection range helper used by NSTextView.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "NSTextSelectionDirtyRange.h"

static int g_pass = 0;
static int g_fail = 0;

static void check(const char *name, int cond) {
    if (cond) {
        g_pass++;
        printf("PASS %s\n", name);
    } else {
        g_fail++;
        printf("FAIL %s\n", name);
    }
}

static eden_text_range_t mk(size_t loc, size_t len) {
    eden_text_range_t r;
    r.location = loc;
    r.length = len;
    return r;
}

static int eq(eden_text_range_t a, size_t loc, size_t len) {
    return a.location == loc && a.length == len;
}

int main(void) {
    eden_text_range_t out[2];
    size_t n;

    /* NULL output pointer is safe. */
    n = eden_text_selection_dirty_ranges(mk(0, 5), mk(0, 10), NULL);
    check("null-out-safe", n == 0);

    /* Both empty. */
    n = eden_text_selection_dirty_ranges(mk(0, 0), mk(5, 0), out);
    check("both-empty", n == 0);

    /* One empty -> returns the non-empty range. */
    n = eden_text_selection_dirty_ranges(mk(3, 0), mk(10, 4), out);
    check("old-empty", n == 1 && eq(out[0], 10, 4));

    n = eden_text_selection_dirty_ranges(mk(7, 8), mk(2, 0), out);
    check("new-empty", n == 1 && eq(out[0], 7, 8));

    /* Identical ranges -> no dirty ranges. */
    n = eden_text_selection_dirty_ranges(mk(10, 20), mk(10, 20), out);
    check("identical", n == 0);

    /* Extending forward (same start, larger end). */
    n = eden_text_selection_dirty_ranges(mk(10, 5), mk(10, 8), out);
    check("extend-forward", n == 1 && eq(out[0], 15, 3));

    /* Shrinking forward (same start, smaller end). */
    n = eden_text_selection_dirty_ranges(mk(10, 8), mk(10, 5), out);
    check("shrink-forward", n == 1 && eq(out[0], 15, 3));

    /* Extending backward (smaller start, same end). */
    n = eden_text_selection_dirty_ranges(mk(10, 5), mk(6, 9), out);
    check("extend-backward", n == 1 && eq(out[0], 6, 4));

    /* Shrinking backward (larger start, same end). */
    n = eden_text_selection_dirty_ranges(mk(6, 9), mk(10, 5), out);
    check("shrink-backward", n == 1 && eq(out[0], 6, 4));

    /* Disjoint (ordered and reversed). */
    n = eden_text_selection_dirty_ranges(mk(2, 3), mk(10, 4), out);
    check("disjoint-ordered", n == 2 && eq(out[0], 2, 3) && eq(out[1], 10, 4));

    n = eden_text_selection_dirty_ranges(mk(10, 4), mk(2, 3), out);
    check("disjoint-reversed", n == 2 && eq(out[0], 2, 3) && eq(out[1], 10, 4));

    /* Adjacent touching ranges (no overlap) -> both returned. */
    n = eden_text_selection_dirty_ranges(mk(0, 5), mk(5, 5), out);
    check("adjacent", n == 2 && eq(out[0], 0, 5) && eq(out[1], 5, 5));

    /* Shifted overlapping window (both endpoints moved). */
    n = eden_text_selection_dirty_ranges(mk(5, 10), mk(8, 12), out);
    check("overlap-shifted", n == 2 && eq(out[0], 5, 3) && eq(out[1], 15, 5));

    /* Nested range (inner inside outer). */
    n = eden_text_selection_dirty_ranges(mk(0, 20), mk(5, 10), out);
    check("nested", n == 2 && eq(out[0], 0, 5) && eq(out[1], 15, 5));

    /* Overflow safety near SIZE_MAX. */
    n = eden_text_selection_dirty_ranges(mk(SIZE_MAX - 2, 10), mk(SIZE_MAX - 2, 10), out);
    check("overflow-identical", n == 0);

    n = eden_text_selection_dirty_ranges(mk(SIZE_MAX - 5, 10), mk(SIZE_MAX - 2, 10), out);
    check("overflow-prefix", n == 1 && eq(out[0], SIZE_MAX - 5, 3));

    printf("TEXT_SELECTION_DIRTY_RANGE_PASS=%d FAIL=%d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
