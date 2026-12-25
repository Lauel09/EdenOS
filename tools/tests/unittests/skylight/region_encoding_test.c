/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Region wire encoding/decoding tests from Docs/specs/windowserver-compositing.md §1. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../../CoreServices/SkyLightServer/SLRegionWire.h"

typedef struct {
    int32_t x, y, w, h;
} rect_in_t;

static void expect_words(const uint8_t *bytes, size_t len, const uint32_t *words, size_t nwords) {
    assert(bytes != NULL);
    assert(len == nwords * 4u);
    for (size_t i = 0; i < nwords; i++)
        assert(sl_region_wire_rd32(bytes + i * 4u) == words[i]);
}

static void expect_rects_words(const rect_in_t *rects, int n, const uint32_t *words,
                               size_t nwords) {
    sl_region_wire_rect_t *wr = NULL;
    if (n > 0) {
        wr = (sl_region_wire_rect_t *)malloc((size_t)n * sizeof(*wr));
        assert(wr != NULL);
        for (int i = 0; i < n; i++) {
            wr[i].x0 = rects[i].x;
            wr[i].y0 = rects[i].y;
            wr[i].x1 = rects[i].x + rects[i].w;
            wr[i].y1 = rects[i].y + rects[i].h;
        }
    }
    uint8_t *bytes = NULL;
    size_t len = 0;
    assert(sl_region_wire_encode(wr, n, &bytes, &len) == 1);
    expect_words(bytes, len, words, nwords);
    free(bytes);
    free(wr);
}

static void expect_parse_words(const uint32_t *words, size_t nwords) {
    uint8_t *bytes = (uint8_t *)malloc(nwords * 4u);
    assert(bytes != NULL);
    for (size_t i = 0; i < nwords; i++)
        sl_region_wire_wr32(bytes + i * 4u, words[i]);
    sl_region_wire_rect_t *rects = NULL;
    int count = -1;
    int32_t bounds[4] = {-1, -1, -1, -1};
    assert(sl_region_wire_parse(bytes, nwords * 4u, &rects, &count, bounds) == 1);
    free(rects);
    free(bytes);
}

static void expect_reject_bytes(const uint8_t *bytes, size_t len) {
    uint8_t *copy = (uint8_t *)malloc(len ? len : 1u);
    assert(copy != NULL);
    if (len > 0)
        memcpy(copy, bytes, len);
    sl_region_wire_rect_t *rects = NULL;
    int count = 7;
    int32_t bounds[4] = {1, 2, 3, 4};
    assert(sl_region_wire_parse(copy, len, &rects, &count, bounds) == 0);
    assert(rects == NULL && count == 0);
    free(copy);
}

static void expect_reject_words(const uint32_t *words, size_t nwords) {
    uint8_t *bytes = (uint8_t *)malloc(nwords * 4u);
    assert(bytes != NULL);
    for (size_t i = 0; i < nwords; i++)
        sl_region_wire_wr32(bytes + i * 4u, words[i]);
    expect_reject_bytes(bytes, nwords * 4u);
    free(bytes);
}

static void test_measured_encodings(void) {
    /* Exact byte examples from the spec table and bullet list. */
    const uint32_t empty[] = {0x80000000u, 2u, 0x7fffffffu};
    expect_rects_words(NULL, 0, empty, 3);
    expect_parse_words(empty, 3);

    const rect_in_t one[] = {{0, 0, 10, 10}};
    const uint32_t one_w[] = {0x80000000u, 2u, 0u, 4u, 0u, 10u, 10u, 2u, 0x7fffffffu};
    expect_rects_words(one, 1, one_w, 9);
    expect_parse_words(one_w, 9);

    const rect_in_t adj_x[] = {{0, 0, 10, 10}, {10, 0, 10, 10}};
    const uint32_t adj_x_w[] = {0x80000000u, 2u, 0u, 4u, 0u, 20u, 10u, 2u, 0x7fffffffu};
    expect_rects_words(adj_x, 2, adj_x_w, 9);

    const rect_in_t touch_y[] = {{0, 0, 10, 10}, {0, 10, 10, 10}};
    const uint32_t touch_y_w[] = {0x80000000u, 2u, 0u, 4u, 0u, 10u, 20u, 2u, 0x7fffffffu};
    expect_rects_words(touch_y, 2, touch_y_w, 9);

    const rect_in_t overlap_y[] = {{0, 0, 10, 10}, {0, 5, 20, 10}};
    const uint32_t overlap_y_w[] = {0x80000000u, 2u, 0u,  4u,  0u, 10u,        5u,
                                    4u,          0u, 20u, 15u, 2u, 0x7fffffffu};
    expect_rects_words(overlap_y, 2, overlap_y_w, 13);
    expect_parse_words(overlap_y_w, 13);

    const rect_in_t gap_x[] = {{0, 0, 10, 10}, {20, 0, 10, 10}};
    const uint32_t gap_x_w[] = {0x80000000u, 2u, 0u, 6u, 0u, 10u, 20u, 30u, 10u, 2u, 0x7fffffffu};
    expect_rects_words(gap_x, 2, gap_x_w, 11);
    expect_parse_words(gap_x_w, 11);

    const rect_in_t gap_y[] = {{0, 0, 10, 10}, {0, 20, 10, 10}};
    const uint32_t gap_y_w[] = {0x80000000u, 2u, 0u, 4u,  0u,  10u, 10u,        2u,
                                20u,         4u, 0u, 10u, 30u, 2u,  0x7fffffffu};
    expect_rects_words(gap_y, 2, gap_y_w, 15);
    expect_parse_words(gap_y_w, 15);

    const rect_in_t scattered[] = {{20, 10, 10, 10}, {0, 0, 10, 10}, {5, 20, 10, 10}};
    const uint32_t scattered_w[] = {0x80000000u, 2u,  0u, 4u, 0u,  10u, 10u, 4u,         20u,
                                    30u,         20u, 4u, 5u, 15u, 30u, 2u,  0x7fffffffu};
    expect_rects_words(scattered, 3, scattered_w, 17);
    expect_parse_words(scattered_w, 17);

    const rect_in_t overlap2[] = {{0, 0, 10, 10}, {5, 5, 10, 10}};
    const uint32_t overlap2_w[] = {0x80000000u, 2u,  0u, 4u, 0u,  10u, 5u, 4u,         0u,
                                   15u,         10u, 4u, 5u, 15u, 15u, 2u, 0x7fffffffu};
    expect_rects_words(overlap2, 2, overlap2_w, 17);
    expect_parse_words(overlap2_w, 17);
}

static void test_accepted_empty_bands_and_negative_coords(void) {
    /* Leading empty band. */
    const uint32_t lead[] = {0x80000000u, 2u, 0u, 2u, 10u, 4u, 0u, 10u, 20u, 2u, 0x7fffffffu};
    expect_parse_words(lead, 11);
    /* Trailing empty band. */
    const uint32_t trail[] = {0x80000000u, 2u, 0u, 4u, 0u, 10u, 10u, 2u, 20u, 2u, 0x7fffffffu};
    expect_parse_words(trail, 11);
    /* Leading and trailing empty bands. */
    const uint32_t both[] = {0x80000000u, 2u,  0u, 2u,  10u, 4u,         0u,
                             10u,         20u, 2u, 30u, 2u,  0x7fffffffu};
    expect_parse_words(both, 13);
    /* Negative coordinates: (-20,-5,10,10). */
    const uint32_t neg[] = {0x80000000u, 2u, 0xfffffffbu, 4u,         0xffffffecu,
                            0xfffffff6u, 5u, 2u,          0x7fffffffu};
    expect_parse_words(neg, 9);
    const rect_in_t nr[] = {{-20, -5, 10, 10}};
    expect_rects_words(nr, 1, neg, 9);
}

static void test_rejections(void) {
    const uint8_t good[] = {0x00, 0x00, 0x00, 0x80, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                            0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0a, 0x00, 0x00, 0x00,
                            0x0a, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0x7f};

    /* Byte length 13 and byte length 8. */
    uint8_t odd_len[13];
    memcpy(odd_len, good, 12);
    odd_len[12] = 0;
    expect_reject_bytes(odd_len, sizeof(odd_len));
    expect_reject_bytes(good, 8);
    expect_reject_bytes(good, 0);

    /* Wrong magic and wrong version. */
    uint32_t bad_magic[] = {0x80000001u, 2u, 0u, 4u, 0u, 10u, 10u, 2u, 0x7fffffffu};
    expect_reject_words(bad_magic, 9);
    uint32_t bad_ver[] = {0x80000000u, 3u, 0u, 4u, 0u, 10u, 10u, 2u, 0x7fffffffu};
    expect_reject_words(bad_ver, 9);

    /* Odd count and count larger than remaining words. */
    uint32_t odd_count[] = {0x80000000u, 2u, 0u, 3u, 0u, 10u, 10u, 2u, 0x7fffffffu};
    expect_reject_words(odd_count, 9);
    uint32_t big_count[] = {0x80000000u, 2u, 0u, 6u, 0u, 10u, 10u, 2u, 0x7fffffffu};
    expect_reject_words(big_count, 9);

    /* yNext == y (normal band and empty band). */
    uint32_t same_y[] = {0x80000000u, 2u, 0u, 4u, 0u, 10u, 0u, 2u, 0x7fffffffu};
    expect_reject_words(same_y, 9);
    uint32_t same_y_empty[] = {0x80000000u, 2u, 0u, 2u, 0u, 2u, 0x7fffffffu};
    expect_reject_words(same_y_empty, 7);

    /* A single explicit empty band is rejected; empty region uses the empty header. */
    uint32_t only_empty[] = {0x80000000u, 2u, 0u, 2u, 10u, 2u, 0x7fffffffu};
    expect_reject_words(only_empty, 7);

    /* x1 == x0. */
    uint32_t zero_w[] = {0x80000000u, 2u, 0u, 4u, 5u, 5u, 10u, 2u, 0x7fffffffu};
    expect_reject_words(zero_w, 9);

    /* Trailing extra word after terminator / after empty terminator. */
    uint32_t extra_word[] = {0x80000000u, 2u, 0u, 4u, 0u, 10u, 10u, 2u, 0x7fffffffu, 0u};
    expect_reject_words(extra_word, 10);
    uint32_t empty_extra[] = {0x80000000u, 2u, 0x7fffffffu, 0u};
    expect_reject_words(empty_extra, 4);

    /* Missing end marker. */
    uint32_t no_end[] = {0x80000000u, 2u, 0u, 4u, 0u, 10u, 10u};
    expect_reject_words(no_end, 7);
    uint32_t no_end2[] = {0x80000000u, 2u, 0u, 4u, 0u, 10u, 10u, 2u, 20u};
    expect_reject_words(no_end2, 9);

    /* Every truncated prefix of a valid stream is rejected without overread. */
    for (size_t len = 0; len < sizeof(good); len++)
        expect_reject_bytes(good, len);
}

static void test_capacity_limits_observed(void) {
    /* 510 x-runs in one band (count 1022) accepted; 511 runs (count 1024) rejected. */
    for (int runs = 510; runs <= 511; runs++) {
        size_t nwords = 3u + (size_t)(2 + 2 * runs) + 2u;
        uint32_t *w = (uint32_t *)malloc(nwords * 4u);
        assert(w != NULL);
        w[0] = 0x80000000u;
        w[1] = 2u;
        w[2] = 0u;
        w[3] = (uint32_t)(2 + 2 * runs);
        for (int r = 0; r < runs; r++) {
            w[4 + 2 * r] = (uint32_t)(r * 2);
            w[5 + 2 * r] = (uint32_t)(r * 2 + 1);
        }
        w[4 + 2 * runs] = 10u;
        w[5 + 2 * runs] = 2u;
        w[6 + 2 * runs] = 0x7fffffffu;
        uint8_t *bytes = (uint8_t *)malloc(nwords * 4u);
        assert(bytes != NULL);
        for (size_t i = 0; i < nwords; i++)
            sl_region_wire_wr32(bytes + i * 4u, w[i]);
        sl_region_wire_rect_t *rects = NULL;
        int count = 0;
        int ok = sl_region_wire_parse(bytes, nwords * 4u, &rects, &count, NULL);
        if (runs == 510) {
            assert(ok == 1 && count == 510);
        } else {
            assert(ok == 0 && rects == NULL && count == 0);
        }
        free(rects);
        free(bytes);
        free(w);
    }

    /* 2,000 bands with one run per band parsed identically (size and bounds). */
    enum { NB = 2000 };
    size_t nwords = 5u + (size_t)NB * 4u; /* 8,005 words / 32,020 bytes */
    uint32_t *w = (uint32_t *)malloc(nwords * 4u);
    assert(w != NULL);
    w[0] = 0x80000000u;
    w[1] = 2u;
    w[2] = 0u;
    size_t p = 3u;
    for (int b = 0; b < NB; b++) {
        w[p++] = 4u;
        w[p++] = (uint32_t)b;
        w[p++] = (uint32_t)(b + 1);
        w[p++] = (uint32_t)(b + 1);
    }
    w[p++] = 2u;
    w[p++] = 0x7fffffffu;
    assert(p == nwords);
    uint8_t *bytes = (uint8_t *)malloc(nwords * 4u);
    assert(bytes != NULL);
    for (size_t i = 0; i < nwords; i++)
        sl_region_wire_wr32(bytes + i * 4u, w[i]);
    sl_region_wire_rect_t *rects = NULL;
    int count = 0;
    int32_t bounds[4];
    assert(sl_region_wire_parse(bytes, nwords * 4u, &rects, &count, bounds) == 1);
    assert(count == NB);
    assert(bounds[0] == 0 && bounds[1] == 0 && bounds[2] == NB && bounds[3] == NB);
    free(rects);
    free(bytes);
    free(w);
}

int main(void) {
    test_measured_encodings();
    test_accepted_empty_bands_and_negative_coords();
    test_rejections();
    test_capacity_limits_observed();
    printf("PASS region_encoding_test\n");
    return 0;
}
