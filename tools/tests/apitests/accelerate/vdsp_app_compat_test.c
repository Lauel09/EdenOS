/* SPDX-License-Identifier: MPL-2.0 */
/*
 * vdsp_app_compat_test.c
 * Host-vs-EdenOS differential parity test for APP-FF-ACCELERATE-1:
 *   vDSP_measqv, vDSP_vsmsa (firefox)
 *   vDSP_deq22D, vDSP_svesq, vDSP_vsma (vscodium)
 * plus double/single companion variants.
 */

#include <Accelerate/Accelerate.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_cond(const char *name, int ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
}

static int near_f(float a, float b, float eps) {
    return fabsf(a - b) <= eps;
}

static int near_d(double a, double b, double eps) {
    return fabs(a - b) <= eps;
}

static void test_measqv_and_svesq(void) {
    const float a[8] = {1.5f, -2.5f, 3.0f, -4.0f, 0.5f, 2.0f, -1.0f, 3.5f};
    float out = 123.0f;

    /* N = 0 */
    vDSP_measqv(a, 1, &out, 0);
    check_cond("measqv_n0_nan", isnan(out) != 0);

    out = 123.0f;
    vDSP_svesq(a, 1, &out, 0);
    check_cond("svesq_n0_zero", out == 0.0f);

    /* N = 1 */
    out = -1.0f;
    vDSP_measqv(a, 1, &out, 1);
    check_cond("measqv_n1", near_f(out, 2.25f, 1e-6f));

    out = -1.0f;
    vDSP_svesq(a, 1, &out, 1);
    check_cond("svesq_n1", near_f(out, 2.25f, 1e-6f));

    /* Unit stride, N = 8 */
    /* squares: 2.25 + 6.25 + 9 + 16 + 0.25 + 4 + 1 + 12.25 = 51.0 */
    out = 0.0f;
    vDSP_svesq(a, 1, &out, 8);
    check_cond("svesq_unit_n8", near_f(out, 51.0f, 1e-5f));
    printf("CHECK svesq_unit_n8_val: %.5f\n", out);

    out = 0.0f;
    vDSP_measqv(a, 1, &out, 8);
    check_cond("measqv_unit_n8", near_f(out, 51.0f / 8.0f, 1e-5f));
    printf("CHECK measqv_unit_n8_val: %.5f\n", out);

    /* Non-unit stride IA = 2, N = 4: indices 0,2,4,6 -> 2.25 + 9 + 0.25 + 1 = 12.5 */
    out = 0.0f;
    vDSP_svesq(a, 2, &out, 4);
    check_cond("svesq_stride2", near_f(out, 12.5f, 1e-5f));

    out = 0.0f;
    vDSP_measqv(a, 2, &out, 4);
    check_cond("measqv_stride2", near_f(out, 12.5f / 4.0f, 1e-5f));

    /* Negative stride IA = -1, N = 4 from &a[7]: 12.25 + 1 + 4 + 0.25 = 17.5 */
    out = 0.0f;
    vDSP_svesq(&a[7], -1, &out, 4);
    check_cond("svesq_neg_stride1", near_f(out, 17.5f, 1e-5f));

    out = 0.0f;
    vDSP_measqv(&a[7], -1, &out, 4);
    check_cond("measqv_neg_stride1", near_f(out, 17.5f / 4.0f, 1e-5f));

    /* Negative stride IA = -2, N = 4 from &a[7]: indices 7,5,3,1 -> 12.25 + 4 + 16 + 6.25 = 38.5 */
    out = 0.0f;
    vDSP_svesq(&a[7], -2, &out, 4);
    check_cond("svesq_neg_stride2", near_f(out, 38.5f, 1e-5f));

    out = 0.0f;
    vDSP_measqv(&a[7], -2, &out, 4);
    check_cond("measqv_neg_stride2", near_f(out, 38.5f / 4.0f, 1e-5f));

    /* Double-precision companions */
    const double da[4] = {1.25, -2.5, 3.75, -0.5};
    double dout = 99.0;
    vDSP_measqvD(da, 1, &dout, 0);
    check_cond("measqvD_n0_nan", isnan(dout) != 0);

    dout = 99.0;
    vDSP_svesqD(da, 1, &dout, 4);
    /* 1.5625 + 6.25 + 14.0625 + 0.25 = 22.125 */
    check_cond("svesqD_unit_n4", near_d(dout, 22.125, 1e-12));

    dout = 99.0;
    vDSP_measqvD(da, 1, &dout, 4);
    check_cond("measqvD_unit_n4", near_d(dout, 22.125 / 4.0, 1e-12));
}

static void test_vsma_and_vsmsa(void) {
    const float a[8] = {1.0f, -2.0f, 3.0f, -4.0f, 5.0f, -6.0f, 7.0f, -8.0f};
    const float c[8] = {0.5f, 1.5f, -2.5f, 3.5f, -4.5f, 5.5f, -6.5f, 7.5f};
    float d[8];
    const float scale = -2.25f;
    const float bias = 1.75f;

    /* N = 0 leaves output untouched */
    for (int i = 0; i < 8; i++)
        d[i] = 77.0f;
    vDSP_vsma(a, 1, &scale, c, 1, d, 1, 0);
    vDSP_vsmsa(a, 1, &scale, &bias, d, 1, 0);
    check_cond("vsma_vsmsa_n0_untouched", d[0] == 77.0f && d[7] == 77.0f);

    /* N = 1 */
    vDSP_vsma(a, 1, &scale, c, 1, d, 1, 1);
    check_cond("vsma_n1", near_f(d[0], a[0] * scale + c[0], 1e-6f) && d[1] == 77.0f);

    vDSP_vsmsa(a, 1, &scale, &bias, d, 1, 1);
    check_cond("vsmsa_n1", near_f(d[0], a[0] * scale + bias, 1e-6f) && d[1] == 77.0f);

    /* Unit stride N = 8 */
    vDSP_vsma(a, 1, &scale, c, 1, d, 1, 8);
    int ok = 1;
    for (int i = 0; i < 8; i++) {
        if (!near_f(d[i], a[i] * scale + c[i], 1e-5f))
            ok = 0;
    }
    check_cond("vsma_unit_n8", ok);
    printf("CHECK vsma_unit_n8_last: %.5f\n", d[7]);

    vDSP_vsmsa(a, 1, &scale, &bias, d, 1, 8);
    ok = 1;
    for (int i = 0; i < 8; i++) {
        if (!near_f(d[i], a[i] * scale + bias, 1e-5f))
            ok = 0;
    }
    check_cond("vsmsa_unit_n8", ok);
    printf("CHECK vsmsa_unit_n8_last: %.5f\n", d[7]);

    /* Non-unit + negative strides */
    for (int i = 0; i < 8; i++)
        d[i] = 0.0f;
    vDSP_vsma(&a[6], -2, &scale, &c[1], 2, &d[7], -2, 4);
    ok = 1;
    for (int i = 0; i < 4; i++) {
        float exp = a[6 - 2 * i] * scale + c[1 + 2 * i];
        if (!near_f(d[7 - 2 * i], exp, 1e-5f))
            ok = 0;
        if (d[6 - 2 * i] != 0.0f)
            ok = 0;
    }
    check_cond("vsma_mixed_neg_strides", ok);

    for (int i = 0; i < 8; i++)
        d[i] = 0.0f;
    vDSP_vsmsa(&a[7], -2, &scale, &bias, &d[0], 2, 4);
    ok = 1;
    for (int i = 0; i < 4; i++) {
        float exp = a[7 - 2 * i] * scale + bias;
        if (!near_f(d[2 * i], exp, 1e-5f))
            ok = 0;
        if (d[2 * i + 1] != 0.0f)
            ok = 0;
    }
    check_cond("vsmsa_mixed_neg_strides", ok);

    /* In-place aliasing including scalar inside output buffer */
    float alias_v[4] = {1.0f, 2.0f, 3.0f, 4.0f};
    const float add_v[4] = {10.0f, 20.0f, 30.0f, 40.0f};
    vDSP_vsma(alias_v, 1, &alias_v[0], add_v, 1, alias_v, 1, 4);
    check_cond("vsma_inplace_alias_scalar",
               near_f(alias_v[0], 11.0f, 1e-6f) && near_f(alias_v[1], 22.0f, 1e-6f) &&
                   near_f(alias_v[2], 33.0f, 1e-6f) && near_f(alias_v[3], 44.0f, 1e-6f));

    float alias_s[4] = {2.0f, 3.0f, 4.0f, 5.0f};
    vDSP_vsmsa(alias_s, 1, &alias_s[0], &alias_s[1], alias_s, 1, 4);
    check_cond("vsmsa_inplace_alias_scalars",
               near_f(alias_s[0], 7.0f, 1e-6f) && near_f(alias_s[1], 9.0f, 1e-6f) &&
                   near_f(alias_s[2], 11.0f, 1e-6f) && near_f(alias_s[3], 13.0f, 1e-6f));

    /* Double-precision companions */
    const double da[4] = {1.5, -2.5, 3.5, -4.5};
    const double dc[4] = {0.25, -0.5, 0.75, -1.0};
    double dd[4] = {0.0, 0.0, 0.0, 0.0};
    const double ds = 2.5;
    const double db = -1.25;
    vDSP_vsmaD(da, 1, &ds, dc, 1, dd, 1, 4);
    ok = 1;
    for (int i = 0; i < 4; i++) {
        if (!near_d(dd[i], da[i] * ds + dc[i], 1e-12))
            ok = 0;
    }
    check_cond("vsmaD_unit_n4", ok);

    vDSP_vsmsaD(da, 1, &ds, &db, dd, 1, 4);
    ok = 1;
    for (int i = 0; i < 4; i++) {
        if (!near_d(dd[i], da[i] * ds + db, 1e-12))
            ok = 0;
    }
    check_cond("vsmsaD_unit_n4", ok);
}

static void test_deq22(void) {
    /* Stable 2nd-order low-pass biquad coefficients [b0, b1, b2, a1, a2] */
    const double coeff[5] = {0.20657208, 0.41314417, 0.20657208, -0.36952738, 0.19581571};
    double in[18];
    double out[18];
    double ref[18];

    for (int i = 0; i < 18; i++) {
        in[i] = sin(0.35 * (double)i) + 0.5 * cos(0.9 * (double)i);
        out[i] = 999.0;
        ref[i] = 999.0;
    }
    out[0] = 0.125;
    out[1] = -0.25;
    ref[0] = out[0];
    ref[1] = out[1];

    /* N = 0 leaves everything untouched */
    vDSP_deq22D(in, 1, coeff, out, 1, 0);
    check_cond("deq22D_n0_untouched", out[0] == 0.125 && out[1] == -0.25 && out[2] == 999.0);

    /* N = 1 computes only out[2] */
    vDSP_deq22D(in, 1, coeff, out, 1, 1);
    ref[2] = in[2] * coeff[0] + in[1] * coeff[1] + in[0] * coeff[2] - ref[1] * coeff[3] -
             ref[0] * coeff[4];
    check_cond("deq22D_n1", near_d(out[2], ref[2], 1e-12) && out[3] == 999.0);

    /* Full 16-sample chain */
    for (int i = 2; i < 18; i++) {
        out[i] = 0.0;
        ref[i] = in[i] * coeff[0] + in[i - 1] * coeff[1] + in[i - 2] * coeff[2] -
                 ref[i - 1] * coeff[3] - ref[i - 2] * coeff[4];
    }
    vDSP_deq22D(in, 1, coeff, out, 1, 16);
    int ok = 1;
    for (int i = 0; i < 18; i++) {
        if (!near_d(out[i], ref[i], 1e-12))
            ok = 0;
    }
    check_cond("deq22D_unit_n16", ok);
    printf("CHECK deq22D_unit_n16_last: %.10f\n", out[17]);

    /* Multi-step chained filter (two blocks of 8 carrying 2-sample state) */
    double chain[18];
    memset(chain, 0, sizeof(chain));
    chain[0] = ref[0];
    chain[1] = ref[1];
    vDSP_deq22D(in, 1, coeff, chain, 1, 8);
    vDSP_deq22D(&in[8], 1, coeff, &chain[8], 1, 8);
    ok = 1;
    for (int i = 0; i < 18; i++) {
        if (!near_d(chain[i], ref[i], 1e-12))
            ok = 0;
    }
    check_cond("deq22D_multistep_chain", ok);

    /* Non-unit stride (IA = 2, IC = 2) */
    double in_s2[20];
    double out_s2[20];
    for (int i = 0; i < 20; i++) {
        in_s2[i] = -77.0;
        out_s2[i] = -88.0;
    }
    for (int i = 0; i < 10; i++)
        in_s2[2 * i] = in[i];
    out_s2[0] = ref[0];
    out_s2[2] = ref[1];
    vDSP_deq22D(in_s2, 2, coeff, out_s2, 2, 8);
    ok = 1;
    for (int i = 0; i < 10; i++) {
        if (!near_d(out_s2[2 * i], ref[i], 1e-12))
            ok = 0;
        if (out_s2[2 * i + 1] != -88.0)
            ok = 0;
    }
    check_cond("deq22D_stride2", ok);

    /* Negative stride (IA = -1, IC = -1) */
    double in_neg[10];
    double out_neg[10];
    for (int i = 0; i < 10; i++) {
        in_neg[9 - i] = in[i];
        out_neg[i] = 0.0;
    }
    out_neg[9] = ref[0];
    out_neg[8] = ref[1];
    vDSP_deq22D(&in_neg[9], -1, coeff, &out_neg[9], -1, 8);
    ok = 1;
    for (int i = 0; i < 10; i++) {
        if (!near_d(out_neg[9 - i], ref[i], 1e-12))
            ok = 0;
    }
    check_cond("deq22D_neg_stride1", ok);

    /* Single-precision companion vDSP_deq22 */
    float fin[10];
    float fcoeff[5];
    float fout[10];
    for (int i = 0; i < 10; i++) {
        fin[i] = (float)in[i];
        fout[i] = 0.0f;
    }
    for (int i = 0; i < 5; i++)
        fcoeff[i] = (float)coeff[i];
    fout[0] = (float)ref[0];
    fout[1] = (float)ref[1];
    vDSP_deq22(fin, 1, fcoeff, fout, 1, 8);
    ok = 1;
    for (int i = 0; i < 10; i++) {
        if (!near_f(fout[i], (float)ref[i], 1e-5f))
            ok = 0;
    }
    check_cond("deq22_float_n8", ok);
}

int main(void) {
    test_measqv_and_svesq();
    test_vsma_and_vsmsa();
    test_deq22();

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-FF-ACCELERATE-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
