/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_shared_coremedia_test.c
 * Host-vs-EdenOS differential parity oracle for CoreMedia.framework:
 *   - CMTime (Make, MakeWithEpoch, MakeWithSeconds, GetSeconds, ConvertScale,
 *     Add, Subtract, Multiply, Compare, CopyAsDictionary, MakeFromDictionary)
 *   - CMTimeRange (Make, FromTimeToTime, GetEnd, GetIntersection, GetUnion,
 *     ContainsTime, ContainsTimeRange, Equal)
 *   - CMSampleBuffer (Create, CreateForImageBuffer, CreateReadyWithImageBuffer,
 *     DataIsReady, SetDataReady, IsValid, Invalidate, GetNumSamples,
 *     GetTotalSampleSize, GetPresentationTimeStamp, GetDuration,
 *     GetOutputDuration, GetDataBuffer, GetImageBuffer,
 *     GetSampleAttachmentsArray, ResetDecoderBeforeDecoding)
 *   - CMAttachment (CMSetAttachment, CMGetAttachment, CMRemoveAttachment,
 *     CMCopyDictionaryOfAttachments, CMPropagateAttachments)
 *
 * Strictly macOS-clean: compiles and passes 100% on host macOS first.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreMedia/CoreMedia.h>
#include <CoreVideo/CoreVideo.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void record_check(const char *key, const char *val, bool ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %s ok=%d\n", key, val, ok ? 1 : 0);
}

static void fmt_time(char *buf, size_t cap, CMTime t) {
    snprintf(buf, cap, "v=%" PRId64 ",ts=%" PRId32 ",fl=0x%x,ep=%" PRId64, t.value, t.timescale,
             (unsigned)t.flags, t.epoch);
}

static void fmt_range(char *buf, size_t cap, CMTimeRange r) {
    char s[96];
    char d[96];
    fmt_time(s, sizeof(s), r.start);
    fmt_time(d, sizeof(d), r.duration);
    snprintf(buf, cap, "start={%s},dur={%s}", s, d);
}

static void fmt_double(char *buf, size_t cap, double x) {
    if (isnan(x)) {
        snprintf(buf, cap, "nan");
    } else if (isinf(x)) {
        snprintf(buf, cap, "%sinf", x > 0 ? "+" : "-");
    } else {
        if (x == 0.0) {
            x = 0.0; /* normalize -0.0 */
        }
        snprintf(buf, cap, "%.6f", x);
    }
}

static void test_cmtime_make(void) {
    char buf[160];

    CMTime t_norm = CMTimeMake(300, 600);
    fmt_time(buf, sizeof(buf), t_norm);
    record_check("cmtime_make_normal", buf,
                 CMTIME_IS_NUMERIC(t_norm) && t_norm.value == 300 && t_norm.timescale == 600 &&
                     t_norm.epoch == 0);

    CMTime t_ts0 = CMTimeMake(42, 0);
    fmt_time(buf, sizeof(buf), t_ts0);
    record_check("cmtime_make_ts0", buf, true);

    CMTime t_negts = CMTimeMake(100, -600);
    fmt_time(buf, sizeof(buf), t_negts);
    record_check("cmtime_make_neg_ts", buf, true);

    CMTime t_negts_negv = CMTimeMake(-100, -600);
    fmt_time(buf, sizeof(buf), t_negts_negv);
    record_check("cmtime_make_neg_both", buf, true);

    CMTime t_ts_min = CMTimeMake(10, INT32_MIN);
    fmt_time(buf, sizeof(buf), t_ts_min);
    record_check("cmtime_make_ts_int32min", buf, true);

    CMTime t_epoch = CMTimeMakeWithEpoch(90000, 90000, 3);
    fmt_time(buf, sizeof(buf), t_epoch);
    record_check("cmtime_make_epoch", buf,
                 CMTIME_IS_NUMERIC(t_epoch) && t_epoch.value == 90000 &&
                     t_epoch.timescale == 90000 && t_epoch.epoch == 3);

    CMTime t_epoch_ts0 = CMTimeMakeWithEpoch(5, 0, 2);
    fmt_time(buf, sizeof(buf), t_epoch_ts0);
    record_check("cmtime_make_epoch_ts0", buf, true);

    CMTime t_epoch_negts = CMTimeMakeWithEpoch(7, -10, 4);
    fmt_time(buf, sizeof(buf), t_epoch_negts);
    record_check("cmtime_make_epoch_negts", buf, true);
}

static void test_cmtime_seconds(void) {
    char buf[160];
    char dbuf[64];

    CMTime t_exact = CMTimeMakeWithSeconds(1.5, 600);
    fmt_time(buf, sizeof(buf), t_exact);
    record_check("cmtime_secs_exact", buf,
                 CMTIME_IS_NUMERIC(t_exact) && t_exact.value == 900 && t_exact.timescale == 600);

    CMTime t_round = CMTimeMakeWithSeconds(1.0 / 3.0, 100);
    fmt_time(buf, sizeof(buf), t_round);
    record_check("cmtime_secs_rounded", buf,
                 CMTIME_IS_NUMERIC(t_round) && t_round.value == 33 && t_round.timescale == 100);

    CMTime t_neg = CMTimeMakeWithSeconds(-2.5, 10);
    fmt_time(buf, sizeof(buf), t_neg);
    record_check("cmtime_secs_neg", buf,
                 CMTIME_IS_NUMERIC(t_neg) && t_neg.value == -25 && t_neg.timescale == 10);

    CMTime t_nan = CMTimeMakeWithSeconds(NAN, 600);
    fmt_time(buf, sizeof(buf), t_nan);
    record_check("cmtime_secs_nan", buf, true);

    CMTime t_pinf = CMTimeMakeWithSeconds(INFINITY, 600);
    fmt_time(buf, sizeof(buf), t_pinf);
    record_check("cmtime_secs_posinf", buf, CMTIME_IS_POSITIVE_INFINITY(t_pinf));

    CMTime t_ninf = CMTimeMakeWithSeconds(-INFINITY, 600);
    fmt_time(buf, sizeof(buf), t_ninf);
    record_check("cmtime_secs_neginf", buf, CMTIME_IS_NEGATIVE_INFINITY(t_ninf));

    CMTime t_ts0 = CMTimeMakeWithSeconds(1.5, 0);
    fmt_time(buf, sizeof(buf), t_ts0);
    record_check("cmtime_secs_ts0", buf, true);

    CMTime t_tsneg = CMTimeMakeWithSeconds(1.5, -600);
    fmt_time(buf, sizeof(buf), t_tsneg);
    record_check("cmtime_secs_tsneg", buf, true);

    CMTime t_ovf_pos = CMTimeMakeWithSeconds(1e20, 1000000);
    fmt_time(buf, sizeof(buf), t_ovf_pos);
    record_check("cmtime_secs_ovf_pos", buf, true);

    CMTime t_ovf_neg = CMTimeMakeWithSeconds(-1e20, 1000000);
    fmt_time(buf, sizeof(buf), t_ovf_neg);
    record_check("cmtime_secs_ovf_neg", buf, true);

    fmt_double(dbuf, sizeof(dbuf), CMTimeGetSeconds(CMTimeMake(3, 2)));
    record_check("cmtime_getsecs_numeric", dbuf, strcmp(dbuf, "1.500000") == 0);

    fmt_double(dbuf, sizeof(dbuf), CMTimeGetSeconds(kCMTimeInvalid));
    record_check("cmtime_getsecs_invalid", dbuf, strcmp(dbuf, "nan") == 0);

    fmt_double(dbuf, sizeof(dbuf), CMTimeGetSeconds(kCMTimeIndefinite));
    record_check("cmtime_getsecs_indef", dbuf, strcmp(dbuf, "nan") == 0);

    fmt_double(dbuf, sizeof(dbuf), CMTimeGetSeconds(kCMTimePositiveInfinity));
    record_check("cmtime_getsecs_posinf", dbuf, strcmp(dbuf, "+inf") == 0);

    fmt_double(dbuf, sizeof(dbuf), CMTimeGetSeconds(kCMTimeNegativeInfinity));
    record_check("cmtime_getsecs_neginf", dbuf, strcmp(dbuf, "-inf") == 0);
}

static void test_cmtime_convert_scale(void) {
    char buf[160];

    /* Exact conversion: 3/6 -> 1/2 (no rounding) */
    CMTime t_ex = CMTimeConvertScale(CMTimeMake(3, 6), 2, kCMTimeRoundingMethod_Default);
    fmt_time(buf, sizeof(buf), t_ex);
    record_check("cmtime_cvt_exact", buf,
                 t_ex.value == 1 && t_ex.timescale == 2 && !CMTIME_HAS_BEEN_ROUNDED(t_ex));

    /* Inexact positive: 5/6 -> scale 2 (exact 1.6666...) */
    CMTime t_pos = CMTimeMake(5, 6);
    CMTime t_neg = CMTimeMake(-5, 6);

    CMTime c_half_p = CMTimeConvertScale(t_pos, 2, kCMTimeRoundingMethod_RoundHalfAwayFromZero);
    fmt_time(buf, sizeof(buf), c_half_p);
    record_check("cmtime_cvt_half_pos", buf,
                 c_half_p.value == 2 && CMTIME_HAS_BEEN_ROUNDED(c_half_p));

    CMTime c_half_n = CMTimeConvertScale(t_neg, 2, kCMTimeRoundingMethod_RoundHalfAwayFromZero);
    fmt_time(buf, sizeof(buf), c_half_n);
    record_check("cmtime_cvt_half_neg", buf,
                 c_half_n.value == -2 && CMTIME_HAS_BEEN_ROUNDED(c_half_n));

    CMTime c_tz_p = CMTimeConvertScale(t_pos, 2, kCMTimeRoundingMethod_RoundTowardZero);
    fmt_time(buf, sizeof(buf), c_tz_p);
    record_check("cmtime_cvt_tz_pos", buf, c_tz_p.value == 1 && CMTIME_HAS_BEEN_ROUNDED(c_tz_p));

    CMTime c_tz_n = CMTimeConvertScale(t_neg, 2, kCMTimeRoundingMethod_RoundTowardZero);
    fmt_time(buf, sizeof(buf), c_tz_n);
    record_check("cmtime_cvt_tz_neg", buf, c_tz_n.value == -1 && CMTIME_HAS_BEEN_ROUNDED(c_tz_n));

    CMTime c_afz_p =
        CMTimeConvertScale(CMTimeMake(1, 6), 2, kCMTimeRoundingMethod_RoundAwayFromZero);
    fmt_time(buf, sizeof(buf), c_afz_p);
    record_check("cmtime_cvt_afz_pos", buf, c_afz_p.value == 1 && CMTIME_HAS_BEEN_ROUNDED(c_afz_p));

    CMTime c_afz_n =
        CMTimeConvertScale(CMTimeMake(-1, 6), 2, kCMTimeRoundingMethod_RoundAwayFromZero);
    fmt_time(buf, sizeof(buf), c_afz_n);
    record_check("cmtime_cvt_afz_neg", buf,
                 c_afz_n.value == -1 && CMTIME_HAS_BEEN_ROUNDED(c_afz_n));

    CMTime c_pinf_p =
        CMTimeConvertScale(CMTimeMake(1, 6), 2, kCMTimeRoundingMethod_RoundTowardPositiveInfinity);
    fmt_time(buf, sizeof(buf), c_pinf_p);
    record_check("cmtime_cvt_pinf_pos", buf,
                 c_pinf_p.value == 1 && CMTIME_HAS_BEEN_ROUNDED(c_pinf_p));

    CMTime c_pinf_n =
        CMTimeConvertScale(CMTimeMake(-5, 6), 2, kCMTimeRoundingMethod_RoundTowardPositiveInfinity);
    fmt_time(buf, sizeof(buf), c_pinf_n);
    record_check("cmtime_cvt_pinf_neg", buf,
                 c_pinf_n.value == -1 && CMTIME_HAS_BEEN_ROUNDED(c_pinf_n));

    CMTime c_ninf_p =
        CMTimeConvertScale(CMTimeMake(5, 6), 2, kCMTimeRoundingMethod_RoundTowardNegativeInfinity);
    fmt_time(buf, sizeof(buf), c_ninf_p);
    record_check("cmtime_cvt_ninf_pos", buf,
                 c_ninf_p.value == 1 && CMTIME_HAS_BEEN_ROUNDED(c_ninf_p));

    CMTime c_ninf_n =
        CMTimeConvertScale(CMTimeMake(-1, 6), 2, kCMTimeRoundingMethod_RoundTowardNegativeInfinity);
    fmt_time(buf, sizeof(buf), c_ninf_n);
    record_check("cmtime_cvt_ninf_neg", buf,
                 c_ninf_n.value == -1 && CMTIME_HAS_BEEN_ROUNDED(c_ninf_n));

    /* QuickTime rounding: shrink timescale (6 -> 2, 5/6 = 1.666...) vs expand timescale (3 -> 5, 1/3 = 1.666...) */
    CMTime c_qt_shrink_p = CMTimeConvertScale(CMTimeMake(5, 6), 2, kCMTimeRoundingMethod_QuickTime);
    fmt_time(buf, sizeof(buf), c_qt_shrink_p);
    record_check("cmtime_cvt_qt_shrink_pos", buf, true);

    CMTime c_qt_shrink_n =
        CMTimeConvertScale(CMTimeMake(-5, 6), 2, kCMTimeRoundingMethod_QuickTime);
    fmt_time(buf, sizeof(buf), c_qt_shrink_n);
    record_check("cmtime_cvt_qt_shrink_neg", buf, true);

    CMTime c_qt_expand_p = CMTimeConvertScale(CMTimeMake(1, 3), 5, kCMTimeRoundingMethod_QuickTime);
    fmt_time(buf, sizeof(buf), c_qt_expand_p);
    record_check("cmtime_cvt_qt_expand_pos", buf, true);

    CMTime c_qt_expand_n =
        CMTimeConvertScale(CMTimeMake(-1, 3), 5, kCMTimeRoundingMethod_QuickTime);
    fmt_time(buf, sizeof(buf), c_qt_expand_n);
    record_check("cmtime_cvt_qt_expand_neg", buf, true);

    /* QuickTime exact midpoint when expanding: 1/2 -> scale 3 (exact 1.5) */
    CMTime c_qt_expand_half =
        CMTimeConvertScale(CMTimeMake(1, 2), 3, kCMTimeRoundingMethod_QuickTime);
    fmt_time(buf, sizeof(buf), c_qt_expand_half);
    record_check("cmtime_cvt_qt_expand_half", buf, true);

    /* Invalid / special inputs */
    CMTime c_badts = CMTimeConvertScale(CMTimeMake(5, 6), 0, kCMTimeRoundingMethod_Default);
    fmt_time(buf, sizeof(buf), c_badts);
    record_check("cmtime_cvt_bad_ts0", buf, true);

    CMTime c_indef = CMTimeConvertScale(kCMTimeIndefinite, 600, kCMTimeRoundingMethod_Default);
    fmt_time(buf, sizeof(buf), c_indef);
    record_check("cmtime_cvt_indef", buf, CMTIME_IS_INDEFINITE(c_indef));
}

static void test_cmtime_arith_and_compare(void) {
    char buf[160];

    /* Mixed timescales: 1/2 + 1/3 = 5/6 */
    CMTime sum = CMTimeAdd(CMTimeMake(1, 2), CMTimeMake(1, 3));
    fmt_time(buf, sizeof(buf), sum);
    record_check("cmtime_add_mixed", buf, sum.value == 5 && sum.timescale == 6);

    /* Mixed timescales subtract: 1/2 - 1/3 = 1/6 */
    CMTime diff = CMTimeSubtract(CMTimeMake(1, 2), CMTimeMake(1, 3));
    fmt_time(buf, sizeof(buf), diff);
    record_check("cmtime_sub_mixed", buf, diff.value == 1 && diff.timescale == 6);

    /* Epochs: same epoch vs different epochs */
    CMTime add_same_ep = CMTimeAdd(CMTimeMakeWithEpoch(1, 10, 2), CMTimeMakeWithEpoch(3, 10, 2));
    fmt_time(buf, sizeof(buf), add_same_ep);
    record_check("cmtime_add_same_epoch", buf, true);

    CMTime add_diff_ep = CMTimeAdd(CMTimeMakeWithEpoch(1, 10, 1), CMTimeMakeWithEpoch(3, 10, 2));
    fmt_time(buf, sizeof(buf), add_diff_ep);
    record_check("cmtime_add_diff_epoch", buf, true);

    CMTime sub_diff_ep =
        CMTimeSubtract(CMTimeMakeWithEpoch(5, 10, 2), CMTimeMakeWithEpoch(1, 10, 1));
    fmt_time(buf, sizeof(buf), sub_diff_ep);
    record_check("cmtime_sub_diff_epoch", buf, true);

    /* Special values in Add / Subtract */
    CMTime add_pinf_ninf = CMTimeAdd(kCMTimePositiveInfinity, kCMTimeNegativeInfinity);
    fmt_time(buf, sizeof(buf), add_pinf_ninf);
    record_check("cmtime_add_pinf_ninf", buf, CMTIME_IS_INVALID(add_pinf_ninf));

    CMTime sub_pinf_pinf = CMTimeSubtract(kCMTimePositiveInfinity, kCMTimePositiveInfinity);
    fmt_time(buf, sizeof(buf), sub_pinf_pinf);
    record_check("cmtime_sub_pinf_pinf", buf, CMTIME_IS_INVALID(sub_pinf_pinf));

    CMTime add_indef = CMTimeAdd(CMTimeMake(1, 10), kCMTimeIndefinite);
    fmt_time(buf, sizeof(buf), add_indef);
    record_check("cmtime_add_indef", buf, CMTIME_IS_INDEFINITE(add_indef));

    CMTime add_inv = CMTimeAdd(CMTimeMake(1, 10), kCMTimeInvalid);
    fmt_time(buf, sizeof(buf), add_inv);
    record_check("cmtime_add_invalid", buf, CMTIME_IS_INVALID(add_inv));

    /* Multiply */
    CMTime mul_norm = CMTimeMultiply(CMTimeMake(5, 30), 6);
    fmt_time(buf, sizeof(buf), mul_norm);
    record_check("cmtime_mul_norm", buf, mul_norm.value == 30 && mul_norm.timescale == 30);

    CMTime mul_inf0 = CMTimeMultiply(kCMTimePositiveInfinity, 0);
    fmt_time(buf, sizeof(buf), mul_inf0);
    record_check("cmtime_mul_inf_zero", buf, true);

    CMTime mul_inf_neg = CMTimeMultiply(kCMTimePositiveInfinity, -2);
    fmt_time(buf, sizeof(buf), mul_inf_neg);
    record_check("cmtime_mul_inf_neg", buf, CMTIME_IS_NEGATIVE_INFINITY(mul_inf_neg));

    /* Compare */
    int32_t cmp_eq = CMTimeCompare(CMTimeMake(1, 2), CMTimeMake(300, 600));
    int32_t cmp_lt = CMTimeCompare(CMTimeMake(1, 3), CMTimeMake(1, 2));
    int32_t cmp_gt = CMTimeCompare(CMTimeMake(2, 3), CMTimeMake(1, 2));
    int32_t cmp_ep = CMTimeCompare(CMTimeMakeWithEpoch(100, 1, 0), CMTimeMakeWithEpoch(1, 1, 1));
    snprintf(buf, sizeof(buf), "eq=%d,lt=%d,gt=%d,ep=%d", cmp_eq, cmp_lt, cmp_gt, cmp_ep);
    record_check("cmtime_compare_numeric", buf,
                 cmp_eq == 0 && cmp_lt == -1 && cmp_gt == 1 && cmp_ep == -1);

    int32_t cmp_ni_num = CMTimeCompare(kCMTimeNegativeInfinity, CMTimeMake(-999, 1));
    int32_t cmp_num_pi = CMTimeCompare(CMTimeMake(999, 1), kCMTimePositiveInfinity);
    int32_t cmp_pi_ind = CMTimeCompare(kCMTimePositiveInfinity, kCMTimeIndefinite);
    int32_t cmp_ind_inv = CMTimeCompare(kCMTimeIndefinite, kCMTimeInvalid);
    int32_t cmp_num_ind = CMTimeCompare(CMTimeMake(0, 1), kCMTimeIndefinite);
    int32_t cmp_num_inv = CMTimeCompare(CMTimeMake(0, 1), kCMTimeInvalid);
    int32_t cmp_pi_inv = CMTimeCompare(kCMTimePositiveInfinity, kCMTimeInvalid);
    int32_t cmp_inv_inv = CMTimeCompare(kCMTimeInvalid, kCMTimeInvalid);
    int32_t cmp_ind_ind = CMTimeCompare(kCMTimeIndefinite, kCMTimeIndefinite);
    snprintf(buf, sizeof(buf),
             "ni_num=%d,num_pi=%d,pi_ind=%d,ind_inv=%d,num_ind=%d,num_inv=%d,pi_inv=%d,inv_inv=%d,"
             "ind_ind=%d",
             cmp_ni_num, cmp_num_pi, cmp_pi_ind, cmp_ind_inv, cmp_num_ind, cmp_num_inv, cmp_pi_inv,
             cmp_inv_inv, cmp_ind_ind);
    record_check("cmtime_compare_special", buf, true);
}

static void test_cmtime_dictionary(void) {
    char buf[160];

    CMTime orig = CMTimeMakeWithEpoch(123456, 90000, 7);
    orig.flags |= kCMTimeFlags_HasBeenRounded;
    CFDictionaryRef d = CMTimeCopyAsDictionary(orig, kCFAllocatorDefault);
    CMTime back = CMTimeMakeFromDictionary(d);
    fmt_time(buf, sizeof(buf), back);
    record_check("cmtime_dict_roundtrip", buf,
                 d != NULL && back.value == orig.value && back.timescale == orig.timescale &&
                     back.flags == orig.flags && back.epoch == orig.epoch);
    if (d)
        CFRelease(d);

    CFDictionaryRef d_inv = CMTimeCopyAsDictionary(kCMTimeInvalid, kCFAllocatorDefault);
    CMTime back_inv = d_inv ? CMTimeMakeFromDictionary(d_inv) : kCMTimeInvalid;
    snprintf(buf, sizeof(buf), "has_dict=%d,is_inv=%d", d_inv != NULL ? 1 : 0,
             CMTIME_IS_INVALID(back_inv) ? 1 : 0);
    record_check("cmtime_dict_invalid", buf, true);
    if (d_inv)
        CFRelease(d_inv);

    CFDictionaryRef d_indef = CMTimeCopyAsDictionary(kCMTimeIndefinite, kCFAllocatorDefault);
    CMTime back_indef = d_indef ? CMTimeMakeFromDictionary(d_indef) : kCMTimeInvalid;
    snprintf(buf, sizeof(buf), "has_dict=%d,is_indef=%d", d_indef != NULL ? 1 : 0,
             CMTIME_IS_INDEFINITE(back_indef) ? 1 : 0);
    record_check("cmtime_dict_indef", buf, d_indef != NULL && CMTIME_IS_INDEFINITE(back_indef));
    if (d_indef)
        CFRelease(d_indef);

    CMTime from_null = CMTimeMakeFromDictionary(NULL);
    fmt_time(buf, sizeof(buf), from_null);
    record_check("cmtime_dict_from_null", buf, CMTIME_IS_INVALID(from_null));
}

static void test_cmtimerange(void) {
    char buf[256];

    CMTimeRange r1 = CMTimeRangeMake(CMTimeMake(10, 10), CMTimeMake(30, 10));     /* [1.0, 4.0) */
    CMTimeRange r2 = CMTimeRangeMake(CMTimeMake(20, 10), CMTimeMake(40, 10));     /* [2.0, 6.0) */
    CMTimeRange r_disj = CMTimeRangeMake(CMTimeMake(50, 10), CMTimeMake(10, 10)); /* [5.0, 6.0) */
    CMTimeRange r_empty = CMTimeRangeMake(CMTimeMake(20, 10), kCMTimeZero);

    CMTime end1 = CMTimeRangeGetEnd(r1);
    fmt_time(buf, sizeof(buf), end1);
    record_check("cmtr_get_end", buf, CMTimeCompare(end1, CMTimeMake(40, 10)) == 0);

    CMTimeRange neg_dur = CMTimeRangeMake(CMTimeMake(10, 10), CMTimeMake(-5, 10));
    snprintf(buf, sizeof(buf), "valid=%d,invalid=%d", CMTIMERANGE_IS_VALID(neg_dur) ? 1 : 0,
             CMTIMERANGE_IS_INVALID(neg_dur) ? 1 : 0);
    record_check("cmtr_make_neg_dur", buf, true);

    CMTimeRange inter_ov = CMTimeRangeGetIntersection(r1, r2);
    fmt_range(buf, sizeof(buf), inter_ov);
    record_check("cmtr_inter_overlap", buf,
                 CMTimeCompare(inter_ov.start, CMTimeMake(20, 10)) == 0 &&
                     CMTimeCompare(inter_ov.duration, CMTimeMake(20, 10)) == 0);

    CMTimeRange inter_disj = CMTimeRangeGetIntersection(r1, r_disj);
    snprintf(buf, sizeof(buf), "valid=%d,empty=%d,sv=%" PRId64 ",dv=%" PRId64,
             CMTIMERANGE_IS_VALID(inter_disj) ? 1 : 0, CMTIMERANGE_IS_EMPTY(inter_disj) ? 1 : 0,
             inter_disj.start.value, inter_disj.duration.value);
    record_check("cmtr_inter_disjoint", buf, true);

    CMTimeRange uni_ov = CMTimeRangeGetUnion(r1, r2);
    fmt_range(buf, sizeof(buf), uni_ov);
    record_check("cmtr_union_overlap", buf,
                 CMTimeCompare(uni_ov.start, CMTimeMake(10, 10)) == 0 &&
                     CMTimeCompare(uni_ov.duration, CMTimeMake(50, 10)) == 0);

    CMTimeRange uni_empty = CMTimeRangeGetUnion(r1, r_empty);
    snprintf(buf, sizeof(buf), "eq_r1=%d", CMTimeRangeEqual(uni_empty, r1) ? 1 : 0);
    record_check("cmtr_union_empty", buf, true);

    Boolean ct_start = CMTimeRangeContainsTime(r1, CMTimeMake(10, 10));
    Boolean ct_mid = CMTimeRangeContainsTime(r1, CMTimeMake(25, 10));
    Boolean ct_end = CMTimeRangeContainsTime(r1, CMTimeMake(40, 10));
    Boolean ct_before = CMTimeRangeContainsTime(r1, CMTimeMake(5, 10));
    Boolean ct_empty_eq = CMTimeRangeContainsTime(r_empty, CMTimeMake(20, 10));
    snprintf(buf, sizeof(buf), "start=%d,mid=%d,end=%d,before=%d,empty_eq=%d", ct_start ? 1 : 0,
             ct_mid ? 1 : 0, ct_end ? 1 : 0, ct_before ? 1 : 0, ct_empty_eq ? 1 : 0);
    record_check("cmtr_contains_time", buf, true);

    CMTimeRange r_sub = CMTimeRangeMake(CMTimeMake(15, 10), CMTimeMake(25, 10)); /* [1.5, 4.0) */
    Boolean ctr_sub = CMTimeRangeContainsTimeRange(r1, r_sub);
    Boolean ctr_self = CMTimeRangeContainsTimeRange(r1, r1);
    Boolean ctr_ov = CMTimeRangeContainsTimeRange(r1, r2);
    Boolean ctr_empty_in = CMTimeRangeContainsTimeRange(r1, r_empty);
    Boolean ctr_empty_at_end =
        CMTimeRangeContainsTimeRange(r1, CMTimeRangeMake(CMTimeMake(40, 10), kCMTimeZero));
    snprintf(buf, sizeof(buf), "sub=%d,self=%d,ov=%d,empty_in=%d,empty_end=%d", ctr_sub ? 1 : 0,
             ctr_self ? 1 : 0, ctr_ov ? 1 : 0, ctr_empty_in ? 1 : 0, ctr_empty_at_end ? 1 : 0);
    record_check("cmtr_contains_range", buf, true);

    CMTimeRange r1_scaled = CMTimeRangeMake(CMTimeMake(100, 100), CMTimeMake(300, 100));
    Boolean eq_scaled = CMTimeRangeEqual(r1, r1_scaled);
    Boolean eq_diff = CMTimeRangeEqual(r1, r2);
    Boolean eq_inv = CMTimeRangeEqual(kCMTimeRangeInvalid, kCMTimeRangeInvalid);
    snprintf(buf, sizeof(buf), "scaled=%d,diff=%d,inv=%d", eq_scaled ? 1 : 0, eq_diff ? 1 : 0,
             eq_inv ? 1 : 0);
    record_check("cmtr_equal", buf, true);
}

static void test_cmsamplebuffer_and_attachments(void) {
    char buf[256];

    /* 1. CMSampleBufferCreate with CMBlockBuffer, 3 samples, 1 timing entry, 3 size entries */
    CMBlockBufferRef bbuf = NULL;
    OSStatus st =
        CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, NULL, 100, kCFAllocatorDefault,
                                           NULL, 0, 100, kCMBlockBufferAssureMemoryNowFlag, &bbuf);
    CMSampleTimingInfo timing1 = {
        .duration = CMTimeMake(1001, 30000),
        .presentationTimeStamp = CMTimeMake(3003, 30000),
        .decodeTimeStamp = CMTimeMake(2002, 30000),
    };
    size_t sizes3[3] = {20, 30, 50};
    CMSampleBufferRef sb = NULL;
    OSStatus st_sb = CMSampleBufferCreate(kCFAllocatorDefault, bbuf, false, NULL, NULL, NULL, 3, 1,
                                          &timing1, 3, sizes3, &sb);

    Boolean valid0 = sb ? CMSampleBufferIsValid(sb) : false;
    Boolean ready0 = sb ? CMSampleBufferDataIsReady(sb) : false;
    OSStatus st_ready = sb ? CMSampleBufferSetDataReady(sb) : -1;
    Boolean ready1 = sb ? CMSampleBufferDataIsReady(sb) : false;
    CMItemCount nsamp = sb ? CMSampleBufferGetNumSamples(sb) : -1;
    size_t totsize = sb ? CMSampleBufferGetTotalSampleSize(sb) : 0;
    Boolean has_bb = sb ? (CMSampleBufferGetDataBuffer(sb) == bbuf) : false;
    Boolean has_ib = sb ? (CMSampleBufferGetImageBuffer(sb) != NULL) : false;
    CMTime pts = sb ? CMSampleBufferGetPresentationTimeStamp(sb) : kCMTimeInvalid;
    CMTime dur = sb ? CMSampleBufferGetDuration(sb) : kCMTimeInvalid;
    CMTime odur = sb ? CMSampleBufferGetOutputDuration(sb) : kCMTimeInvalid;

    snprintf(buf, sizeof(buf),
             "st_bb=%d,st_sb=%d,v=%d,r0=%d,st_r=%d,r1=%d,n=%ld,tot=%zu,bb=%d,ib=%d,pts=%" PRId64
             "/%" PRId32 ",dur=%" PRId64 "/%" PRId32 ",odur=%" PRId64 "/%" PRId32,
             (int)st, (int)st_sb, valid0 ? 1 : 0, ready0 ? 1 : 0, (int)st_ready, ready1 ? 1 : 0,
             (long)nsamp, totsize, has_bb ? 1 : 0, has_ib ? 1 : 0, pts.value, pts.timescale,
             dur.value, dur.timescale, odur.value, odur.timescale);
    record_check("cmsb_create_basic", buf,
                 st == noErr && st_sb == noErr && valid0 && !ready0 && st_ready == noErr &&
                     ready1 && nsamp == 3 && totsize == 100 && has_bb && !has_ib);

    /* Sample attachments array: createIfNecessary=false vs true */
    CFArrayRef att_before = sb ? CMSampleBufferGetSampleAttachmentsArray(sb, false) : NULL;
    CFArrayRef att_created = sb ? CMSampleBufferGetSampleAttachmentsArray(sb, true) : NULL;
    CFArrayRef att_after = sb ? CMSampleBufferGetSampleAttachmentsArray(sb, false) : NULL;
    CFIndex att_count = att_created ? CFArrayGetCount(att_created) : -1;
    bool set_reset_ok = false;
    if (att_created && att_count == 3) {
        CFMutableDictionaryRef d0 = (CFMutableDictionaryRef)CFArrayGetValueAtIndex(att_created, 0);
        if (d0) {
            CFDictionarySetValue(d0, kCMSampleBufferAttachmentKey_ResetDecoderBeforeDecoding,
                                 kCFBooleanTrue);
            CFTypeRef got =
                CFDictionaryGetValue(d0, kCMSampleBufferAttachmentKey_ResetDecoderBeforeDecoding);
            set_reset_ok = (got == kCFBooleanTrue);
        }
    }
    snprintf(buf, sizeof(buf), "before=%d,created=%d,same=%d,count=%ld,reset_ok=%d",
             att_before != NULL ? 1 : 0, att_created != NULL ? 1 : 0,
             (att_created && att_after == att_created) ? 1 : 0, (long)att_count,
             set_reset_ok ? 1 : 0);
    record_check("cmsb_sample_attachments", buf,
                 att_before == NULL && att_created != NULL && att_after == att_created &&
                     att_count == 3 && set_reset_ok);

    /* 2. CMSampleBufferCreate with 0 size entries (verify GetTotalSampleSize) */
    CMSampleBufferRef sb_nosize = NULL;
    OSStatus st_nosize = CMSampleBufferCreate(kCFAllocatorDefault, bbuf, true, NULL, NULL, NULL, 2,
                                              0, NULL, 0, NULL, &sb_nosize);
    size_t tot_nosize = sb_nosize ? CMSampleBufferGetTotalSampleSize(sb_nosize) : 9999;
    CMTime pts_notime = sb_nosize ? CMSampleBufferGetPresentationTimeStamp(sb_nosize) : kCMTimeZero;
    CMTime dur_notime = sb_nosize ? CMSampleBufferGetDuration(sb_nosize) : kCMTimeZero;
    CMTime odur_notime = sb_nosize ? CMSampleBufferGetOutputDuration(sb_nosize) : kCMTimeZero;
    snprintf(buf, sizeof(buf), "st=%d,tot=%zu,pts_fl=0x%x,dur_fl=0x%x,odur_fl=0x%x", (int)st_nosize,
             tot_nosize, (unsigned)pts_notime.flags, (unsigned)dur_notime.flags,
             (unsigned)odur_notime.flags);
    record_check("cmsb_no_sizes_no_timing", buf, true);

    /* 3. CMSampleBufferCreate with 0 samples + attachments array */
    CMSampleBufferRef sb_zero = NULL;
    OSStatus st_zero = CMSampleBufferCreate(kCFAllocatorDefault, NULL, true, NULL, NULL, NULL, 0, 0,
                                            NULL, 0, NULL, &sb_zero);
    CFArrayRef att_zero = sb_zero ? CMSampleBufferGetSampleAttachmentsArray(sb_zero, true) : NULL;
    CFIndex att_zero_cnt = att_zero ? CFArrayGetCount(att_zero) : -1;
    snprintf(buf, sizeof(buf), "st=%d,has_arr=%d,cnt=%ld", (int)st_zero, att_zero != NULL ? 1 : 0,
             (long)att_zero_cnt);
    record_check("cmsb_zero_samples_att", buf, true);

    /* 4. CMSampleBufferCreateForImageBuffer & CMSampleBufferCreateReadyWithImageBuffer */
    CVPixelBufferRef pb = NULL;
    CVReturn cvr =
        CVPixelBufferCreate(kCFAllocatorDefault, 16, 16, kCVPixelFormatType_32BGRA, NULL, &pb);
    CMVideoFormatDescriptionRef vfd = NULL;
    OSStatus st_vfd =
        pb ? CMVideoFormatDescriptionCreateForImageBuffer(kCFAllocatorDefault, pb, &vfd) : -1;
    CMSampleTimingInfo vtiming = {
        .duration = CMTimeMake(1, 60),
        .presentationTimeStamp = CMTimeMake(120, 60),
        .decodeTimeStamp = kCMTimeInvalid,
    };
    CMSampleBufferRef sb_img_nr = NULL;
    OSStatus st_img_nr =
        (pb && vfd) ? CMSampleBufferCreateForImageBuffer(kCFAllocatorDefault, pb, false, NULL, NULL,
                                                         vfd, &vtiming, &sb_img_nr)
                    : -1;
    CMSampleBufferRef sb_img_r = NULL;
    OSStatus st_img_r = (pb && vfd) ? CMSampleBufferCreateReadyWithImageBuffer(
                                          kCFAllocatorDefault, pb, vfd, &vtiming, &sb_img_r)
                                    : -1;

    snprintf(buf, sizeof(buf),
             "cv=%d,vfd=%d,st_nr=%d,nr_ready=%d,st_r=%d,r_ready=%d,ib=%d,bb=%d,n=%ld,odur=%" PRId64
             "/%" PRId32,
             (int)cvr, (int)st_vfd, (int)st_img_nr,
             (sb_img_nr && CMSampleBufferDataIsReady(sb_img_nr)) ? 1 : 0, (int)st_img_r,
             (sb_img_r && CMSampleBufferDataIsReady(sb_img_r)) ? 1 : 0,
             (sb_img_r && CMSampleBufferGetImageBuffer(sb_img_r) == pb) ? 1 : 0,
             (sb_img_r && CMSampleBufferGetDataBuffer(sb_img_r) != NULL) ? 1 : 0,
             sb_img_r ? (long)CMSampleBufferGetNumSamples(sb_img_r) : -1L,
             sb_img_r ? CMSampleBufferGetOutputDuration(sb_img_r).value : -1,
             sb_img_r ? CMSampleBufferGetOutputDuration(sb_img_r).timescale : -1);
    record_check("cmsb_image_buffer", buf,
                 cvr == kCVReturnSuccess && st_vfd == noErr && st_img_nr == noErr &&
                     st_img_r == noErr && sb_img_nr && !CMSampleBufferDataIsReady(sb_img_nr) &&
                     sb_img_r && CMSampleBufferDataIsReady(sb_img_r) &&
                     CMSampleBufferGetImageBuffer(sb_img_r) == pb &&
                     CMSampleBufferGetDataBuffer(sb_img_r) == NULL &&
                     CMSampleBufferGetNumSamples(sb_img_r) == 1);

    /* 5. CMAttachment: Set, Get, Remove, CopyDictionary (Prop vs NonProp), Propagate */
    if (sb && sb_img_r) {
        CFStringRef kProp = CFSTR("EdenTestPropKey");
        CFStringRef kNoProp = CFSTR("EdenTestNoPropKey");
        CFStringRef vProp = CFSTR("PropVal");
        CFStringRef vNoProp = CFSTR("NoPropVal");

        CMSetAttachment(sb, kProp, vProp, kCMAttachmentMode_ShouldPropagate);
        CMSetAttachment(sb, kNoProp, vNoProp, kCMAttachmentMode_ShouldNotPropagate);

        CMAttachmentMode m1 = 99;
        CMAttachmentMode m2 = 99;
        CFTypeRef g1 = CMGetAttachment(sb, kProp, &m1);
        CFTypeRef g2 = CMGetAttachment(sb, kNoProp, &m2);

        CFDictionaryRef dict_prop = CMCopyDictionaryOfAttachments(
            kCFAllocatorDefault, sb, kCMAttachmentMode_ShouldPropagate);
        CFDictionaryRef dict_noprop = CMCopyDictionaryOfAttachments(
            kCFAllocatorDefault, sb, kCMAttachmentMode_ShouldNotPropagate);
        CFIndex cnt_prop = dict_prop ? CFDictionaryGetCount(dict_prop) : -1;
        CFIndex cnt_noprop = dict_noprop ? CFDictionaryGetCount(dict_noprop) : -1;
        Boolean noprop_has_prop = dict_noprop ? CFDictionaryContainsKey(dict_noprop, kProp) : false;
        Boolean noprop_has_noprop =
            dict_noprop ? CFDictionaryContainsKey(dict_noprop, kNoProp) : false;

        snprintf(buf, sizeof(buf),
                 "g1=%d,m1=%u,g2=%d,m2=%u,cnt_p=%ld,cnt_np=%ld,np_has_p=%d,np_has_np=%d",
                 (g1 && CFEqual(g1, vProp)) ? 1 : 0, (unsigned)m1,
                 (g2 && CFEqual(g2, vNoProp)) ? 1 : 0, (unsigned)m2, (long)cnt_prop,
                 (long)cnt_noprop, noprop_has_prop ? 1 : 0, noprop_has_noprop ? 1 : 0);
        record_check("cmatt_set_get_copy", buf, true);

        if (dict_prop)
            CFRelease(dict_prop);
        if (dict_noprop)
            CFRelease(dict_noprop);

        /* Propagate from sb -> sb_img_r */
        CMPropagateAttachments(sb, sb_img_r);
        CMAttachmentMode pm = 99;
        CFTypeRef pg1 = CMGetAttachment(sb_img_r, kProp, &pm);
        CFTypeRef pg2 = CMGetAttachment(sb_img_r, kNoProp, NULL);
        snprintf(buf, sizeof(buf), "prop_copied=%d,prop_mode=%u,noprop_copied=%d",
                 (pg1 && CFEqual(pg1, vProp)) ? 1 : 0, (unsigned)pm, pg2 != NULL ? 1 : 0);
        record_check("cmatt_propagate", buf,
                     pg1 && CFEqual(pg1, vProp) && pm == kCMAttachmentMode_ShouldPropagate &&
                         pg2 == NULL);

        /* Remove one attachment & verify */
        CMRemoveAttachment(sb, kProp);
        CFTypeRef after_rm = CMGetAttachment(sb, kProp, NULL);
        CFTypeRef still_there = CMGetAttachment(sb, kNoProp, NULL);
        snprintf(buf, sizeof(buf), "rm_gone=%d,other_kept=%d", after_rm == NULL ? 1 : 0,
                 still_there != NULL ? 1 : 0);
        record_check("cmatt_remove", buf, after_rm == NULL && still_there != NULL);
    }

    /* 6. Invalidate & post-invalidate behavior */
    if (sb) {
        OSStatus st_inv = CMSampleBufferInvalidate(sb);
        Boolean valid_after = CMSampleBufferIsValid(sb);
        Boolean ready_after = CMSampleBufferDataIsReady(sb);
        OSStatus st_setready_after = CMSampleBufferSetDataReady(sb);
        CMItemCount n_after = CMSampleBufferGetNumSamples(sb);
        CMBlockBufferRef bb_after = CMSampleBufferGetDataBuffer(sb);
        snprintf(buf, sizeof(buf), "st_inv=%d,v=%d,r=%d,st_sr=%d,n=%ld,bb=%d", (int)st_inv,
                 valid_after ? 1 : 0, ready_after ? 1 : 0, (int)st_setready_after, (long)n_after,
                 bb_after != NULL ? 1 : 0);
        record_check("cmsb_invalidate", buf, true);
    }

    if (sb_img_nr)
        CFRelease(sb_img_nr);
    if (sb_img_r)
        CFRelease(sb_img_r);
    if (vfd)
        CFRelease(vfd);
    if (pb)
        CFRelease(pb);
    if (sb_zero)
        CFRelease(sb_zero);
    if (sb_nosize)
        CFRelease(sb_nosize);
    if (sb)
        CFRelease(sb);
    if (bbuf)
        CFRelease(bbuf);
}

int main(void) {
    test_cmtime_make();
    test_cmtime_seconds();
    test_cmtime_convert_scale();
    test_cmtime_arith_and_compare();
    test_cmtime_dictionary();
    test_cmtimerange();
    test_cmsamplebuffer_and_attachments();

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-SHARED-COREMEDIA-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
