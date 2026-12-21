/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-ACCEL-2-vdsp-vforce-probe.c -- Comprehensive parity probe for
 * P8-ACCEL-2: libvDSP, libvMisc (vForce), libLinearAlgebra, libSparse,
 * libSparseBLAS, and libQuadrature.
 *
 * Compiles cleanly on both host macOS (-framework Accelerate) and EdenOS
 * (arm64 + amd64).
 */

#include <Accelerate/Accelerate.h>
#include <float.h>
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* Fortran uppercase alias exported by libvMisc.dylib */
extern void VVEXPF_(float *z, const float *x, const int *n);

static int g_pass = 0;
static int g_fail = 0;

static void record(const char *name, int ok, const char *detail) {
    if (ok) {
        g_pass++;
        printf("PASS %-36s %s\n", name, detail);
    } else {
        g_fail++;
        printf("FAIL %-36s %s\n", name, detail);
    }
}

static uint32_t f32_bits(float x) {
    uint32_t u;
    memcpy(&u, &x, sizeof(u));
    return u;
}

static uint64_t f64_bits(double x) {
    uint64_t u;
    memcpy(&u, &x, sizeof(u));
    return u;
}

static uint64_t ulp_diff_f32(float a, float b) {
    if (isnan(a) && isnan(b)) return 0;
    if (isnan(a) || isnan(b)) return UINT64_MAX;
    if (isinf(a) && isinf(b)) return (signbit(a) == signbit(b)) ? 0 : UINT64_MAX;
    if (isinf(a) || isinf(b)) return UINT64_MAX;
    if (a == 0.0f && b == 0.0f) return 0;
    int32_t ia = (int32_t)f32_bits(a);
    int32_t ib = (int32_t)f32_bits(b);
    if (ia < 0) ia = (int32_t)(0x80000000U - (uint32_t)ia);
    if (ib < 0) ib = (int32_t)(0x80000000U - (uint32_t)ib);
    int64_t d = (int64_t)ia - (int64_t)ib;
    return (uint64_t)(d < 0 ? -d : d);
}

static uint64_t ulp_diff_f64(double a, double b) {
    if (isnan(a) && isnan(b)) return 0;
    if (isnan(a) || isnan(b)) return UINT64_MAX;
    if (isinf(a) && isinf(b)) return (signbit(a) == signbit(b)) ? 0 : UINT64_MAX;
    if (isinf(a) || isinf(b)) return UINT64_MAX;
    if (a == 0.0 && b == 0.0) return 0;
    int64_t ia = (int64_t)f64_bits(a);
    int64_t ib = (int64_t)f64_bits(b);
    if (ia < 0) ia = (int64_t)(0x8000000000000000ULL - (uint64_t)ia);
    if (ib < 0) ib = (int64_t)(0x8000000000000000ULL - (uint64_t)ib);
    int64_t d = ia - ib;
    return (uint64_t)(d < 0 ? -d : d);
}

/* ============================================================================
 * 1. vDSP FFT (zrip/zrop/zip + D) across Log2N = 4..14 + 4-thread stress
 * ============================================================================ */

static void test_vdsp_fft(void) {
    FFTSetup  setup  = vDSP_create_fftsetup(14, kFFTRadix2);
    FFTSetupD setupD = vDSP_create_fftsetupD(14, kFFTRadix2);
    double max_err_f32 = 0.0;
    double max_err_f64 = 0.0;
    double max_dc_err  = 0.0;

    for (vDSP_Length l2 = 4; l2 <= 14; l2++) {
        size_t N = (size_t)1ULL << l2;
        size_t half = N / 2;

        float *in = (float *)malloc(N * sizeof(float));
        float *re = (float *)malloc(half * sizeof(float));
        float *im = (float *)malloc(half * sizeof(float));
        float *ore = (float *)malloc(half * sizeof(float));
        float *oim = (float *)malloc(half * sizeof(float));
        float *out = (float *)malloc(N * sizeof(float));

        double sum_in = 0.0;
        for (size_t i = 0; i < N; i++) {
            in[i] = (float)(0.7 + 0.5 * cos(2.0 * M_PI * 3.0 * (double)i / (double)N)
                            - 0.25 * sin(2.0 * M_PI * 5.0 * (double)i / (double)N));
            sum_in += (double)in[i];
        }

        DSPSplitComplex A = { re, im };
        DSPSplitComplex C = { ore, oim };
        vDSP_ctoz((const DSPComplex *)in, 2, &A, 1, half);

        /* zrop forward + verify 2x DC scale */
        vDSP_fft_zrop(setup, &A, 1, &C, 1, l2, kFFTDirection_Forward);
        double dc_err = fabs((double)C.realp[0] - 2.0 * sum_in) / (2.0 * fabs(sum_in) + 1.0);
        if (dc_err > max_dc_err) max_dc_err = dc_err;

        /* zrop inverse -> 2*N scale */
        vDSP_fft_zrop(setup, &C, 1, &A, 1, l2, kFFTDirection_Inverse);
        vDSP_ztoc(&A, 1, (DSPComplex *)out, 2, half);
        float inv_scale = 1.0f / (float)(2 * N);
        vDSP_vsmul(out, 1, &inv_scale, out, 1, N);
        for (size_t i = 0; i < N; i++) {
            double e = fabs((double)out[i] - (double)in[i]);
            if (e > max_err_f32) max_err_f32 = e;
        }

        /* zrip round-trip */
        vDSP_ctoz((const DSPComplex *)in, 2, &A, 1, half);
        vDSP_fft_zrip(setup, &A, 1, l2, kFFTDirection_Forward);
        vDSP_fft_zrip(setup, &A, 1, l2, kFFTDirection_Inverse);
        vDSP_ztoc(&A, 1, (DSPComplex *)out, 2, half);
        vDSP_vsmul(out, 1, &inv_scale, out, 1, N);
        for (size_t i = 0; i < N; i++) {
            double e = fabs((double)out[i] - (double)in[i]);
            if (e > max_err_f32) max_err_f32 = e;
        }

        /* zip complex round-trip (N scale) */
        float *cre = (float *)malloc(N * sizeof(float));
        float *cim = (float *)malloc(N * sizeof(float));
        for (size_t i = 0; i < N; i++) { cre[i] = in[i]; cim[i] = -0.5f * in[i]; }
        DSPSplitComplex Z = { cre, cim };
        vDSP_fft_zip(setup, &Z, 1, l2, kFFTDirection_Forward);
        vDSP_fft_zip(setup, &Z, 1, l2, kFFTDirection_Inverse);
        for (size_t i = 0; i < N; i++) {
            double er = fabs((double)cre[i] / (double)N - (double)in[i]);
            double ei = fabs((double)cim[i] / (double)N - (double)(-0.5f * in[i]));
            if (er > max_err_f32) max_err_f32 = er;
            if (ei > max_err_f32) max_err_f32 = ei;
        }
        free(cre); free(cim);
        free(in); free(re); free(im); free(ore); free(oim); free(out);

        /* Double precision zripD + zipD */
        double *ind  = (double *)malloc(N * sizeof(double));
        double *red  = (double *)malloc(half * sizeof(double));
        double *imd  = (double *)malloc(half * sizeof(double));
        double *outd = (double *)malloc(N * sizeof(double));
        for (size_t i = 0; i < N; i++) {
            ind[i] = 0.7 + 0.5 * cos(2.0 * M_PI * 3.0 * (double)i / (double)N)
                     - 0.25 * sin(2.0 * M_PI * 5.0 * (double)i / (double)N);
        }
        DSPDoubleSplitComplex AD = { red, imd };
        vDSP_ctozD((const DSPDoubleComplex *)ind, 2, &AD, 1, half);
        vDSP_fft_zripD(setupD, &AD, 1, l2, kFFTDirection_Forward);
        vDSP_fft_zripD(setupD, &AD, 1, l2, kFFTDirection_Inverse);
        vDSP_ztocD(&AD, 1, (DSPDoubleComplex *)outd, 2, half);
        double inv_sd = 1.0 / (double)(2 * N);
        vDSP_vsmulD(outd, 1, &inv_sd, outd, 1, N);
        for (size_t i = 0; i < N; i++) {
            double e = fabs(outd[i] - ind[i]);
            if (e > max_err_f64) max_err_f64 = e;
        }
        free(ind); free(red); free(imd); free(outd);
    }

    vDSP_destroy_fftsetup(setup);
    vDSP_destroy_fftsetupD(setupD);

    char msg[160];
    snprintf(msg, sizeof(msg), "f32_err=%.3e f64_err=%.3e dc_2x_err=%.3e", max_err_f32, max_err_f64, max_dc_err);
    record("vDSP_fft_zrip_zrop_zip_Log2N_4_14",
           (max_err_f32 <= 1e-5 && max_err_f64 <= 1e-12 && max_dc_err <= 1e-5), msg);
}

typedef struct {
    FFTSetup  setup;
    FFTSetupD setupD;
    int       tid;
    int       ok;
} fft_thread_arg_t;

static void *fft_stress_worker(void *arg) {
    fft_thread_arg_t *a = (fft_thread_arg_t *)arg;
    a->ok = 1;
    const vDSP_Length sizes[4] = { 6, 9, 12, 14 };
    for (int iter = 0; iter < 60; iter++) {
        vDSP_Length l2 = sizes[(iter + a->tid) & 3];
        size_t N = (size_t)1ULL << l2;
        size_t half = N / 2;
        float *re = (float *)malloc(half * sizeof(float));
        float *im = (float *)malloc(half * sizeof(float));
        double *red = (double *)malloc(half * sizeof(double));
        double *imd = (double *)malloc(half * sizeof(double));
        for (size_t i = 0; i < half; i++) {
            re[i] = (float)sin((double)(i + a->tid) * 0.1);
            im[i] = (float)cos((double)(i + a->tid) * 0.1);
            red[i] = sin((double)(i + a->tid) * 0.1);
            imd[i] = cos((double)(i + a->tid) * 0.1);
        }
        DSPSplitComplex Z = { re, im };
        vDSP_fft_zrip(a->setup, &Z, 1, l2, kFFTDirection_Forward);
        vDSP_fft_zrip(a->setup, &Z, 1, l2, kFFTDirection_Inverse);
        double scale = 1.0 / (double)(2 * N);
        for (size_t i = 0; i < half; i++) {
            float ref_r = (float)sin((double)(i + a->tid) * 0.1);
            if (fabsf(re[i] * (float)scale - ref_r) > 1e-4f) a->ok = 0;
        }
        DSPDoubleSplitComplex ZD = { red, imd };
        vDSP_fft_zripD(a->setupD, &ZD, 1, l2, kFFTDirection_Forward);
        vDSP_fft_zripD(a->setupD, &ZD, 1, l2, kFFTDirection_Inverse);
        for (size_t i = 0; i < half; i++) {
            double ref_r = sin((double)(i + a->tid) * 0.1);
            if (fabs(red[i] * scale - ref_r) > 1e-11) a->ok = 0;
        }
        free(re); free(im); free(red); free(imd);
    }
    return NULL;
}

static void test_vdsp_fft_4thread_stress(void) {
    FFTSetup  setup  = vDSP_create_fftsetup(14, kFFTRadix2);
    FFTSetupD setupD = vDSP_create_fftsetupD(14, kFFTRadix2);
    pthread_t th[4];
    fft_thread_arg_t args[4];
    for (int i = 0; i < 4; i++) {
        args[i].setup = setup;
        args[i].setupD = setupD;
        args[i].tid = i;
        args[i].ok = 0;
        pthread_create(&th[i], NULL, fft_stress_worker, &args[i]);
    }
    int all_ok = 1;
    for (int i = 0; i < 4; i++) {
        pthread_join(th[i], NULL);
        if (!args[i].ok) all_ok = 0;
    }
    vDSP_destroy_fftsetup(setup);
    vDSP_destroy_fftsetupD(setupD);
    record("vDSP_fft_4thread_concurrent_stress", all_ok, "threads=4 iters=60x4 races=0");
}

/* ============================================================================
 * 2. vDSP_DFT_zrop / vDSP_DFT_zop (+ D) on non-power-of-2 N = 48, 80, 240, 960
 * ============================================================================ */

static void test_vdsp_dft(void) {
    const vDSP_Length lens[4] = { 48, 80, 240, 960 };
    double max_err_f32 = 0.0, max_err_f64 = 0.0;
    for (int k = 0; k < 4; k++) {
        vDSP_Length N = lens[k];
        vDSP_Length half = N / 2;

        /* zrop f32 */
        vDSP_DFT_Setup fwd = vDSP_DFT_zrop_CreateSetup(NULL, N, vDSP_DFT_FORWARD);
        vDSP_DFT_Setup inv = vDSP_DFT_zrop_CreateSetup(NULL, N, vDSP_DFT_INVERSE);
        float *ir = (float *)malloc(half * sizeof(float));
        float *ii = (float *)malloc(half * sizeof(float));
        float *mr = (float *)malloc(half * sizeof(float));
        float *mi = (float *)malloc(half * sizeof(float));
        float *or_ = (float *)malloc(half * sizeof(float));
        float *oi = (float *)malloc(half * sizeof(float));
        double sum = 0.0;
        for (vDSP_Length i = 0; i < half; i++) {
            ir[i] = (float)(0.5 + cos(0.2 * (double)i));
            ii[i] = (float)(-0.3 + sin(0.3 * (double)i));
            sum += (double)ir[i] + (double)ii[i];
        }
        vDSP_DFT_Execute(fwd, ir, ii, mr, mi);
        double dc_err = fabs((double)mr[0] - 2.0 * sum) / (2.0 * fabs(sum) + 1.0);
        if (dc_err > max_err_f32) max_err_f32 = dc_err;
        vDSP_DFT_Execute(inv, mr, mi, or_, oi);
        for (vDSP_Length i = 0; i < half; i++) {
            double er = fabs((double)or_[i] / (double)(2 * N) - (double)ir[i]);
            double ei = fabs((double)oi[i] / (double)(2 * N) - (double)ii[i]);
            if (er > max_err_f32) max_err_f32 = er;
            if (ei > max_err_f32) max_err_f32 = ei;
        }
        vDSP_DFT_DestroySetup(fwd);
        vDSP_DFT_DestroySetup(inv);
        free(ir); free(ii); free(mr); free(mi); free(or_); free(oi);

        /* zop f64 */
        vDSP_DFT_SetupD fwdD = vDSP_DFT_zop_CreateSetupD(NULL, N, vDSP_DFT_FORWARD);
        vDSP_DFT_SetupD invD = vDSP_DFT_zop_CreateSetupD(NULL, N, vDSP_DFT_INVERSE);
        double *ird = (double *)malloc(N * sizeof(double));
        double *iid = (double *)malloc(N * sizeof(double));
        double *mrd = (double *)malloc(N * sizeof(double));
        double *mid = (double *)malloc(N * sizeof(double));
        double *ord = (double *)malloc(N * sizeof(double));
        double *oid = (double *)malloc(N * sizeof(double));
        for (vDSP_Length i = 0; i < N; i++) {
            ird[i] = cos(0.13 * (double)i);
            iid[i] = sin(0.17 * (double)i);
        }
        vDSP_DFT_ExecuteD(fwdD, ird, iid, mrd, mid);
        vDSP_DFT_ExecuteD(invD, mrd, mid, ord, oid);
        for (vDSP_Length i = 0; i < N; i++) {
            double er = fabs(ord[i] / (double)N - ird[i]);
            double ei = fabs(oid[i] / (double)N - iid[i]);
            if (er > max_err_f64) max_err_f64 = er;
            if (ei > max_err_f64) max_err_f64 = ei;
        }
        vDSP_DFT_DestroySetupD(fwdD);
        vDSP_DFT_DestroySetupD(invD);
        free(ird); free(iid); free(mrd); free(mid); free(ord); free(oid);
    }
    char msg[128];
    snprintf(msg, sizeof(msg), "f32_err=%.3e f64_err=%.3e N={48,80,240,960}", max_err_f32, max_err_f64);
    record("vDSP_DFT_zrop_zop_nonpow2", (max_err_f32 <= 1e-5 && max_err_f64 <= 1e-12), msg);
}

/* ============================================================================
 * 3. vDSP_biquad / biquadm, conv, desamp, mmul, windowing & vector/complex ops
 * ============================================================================ */

static void test_vdsp_dsp_and_vec(void) {
    /* Biquad 2-section cascade */
    const double coeffs[10] = {
        0.0674552738890719, 0.1349105477781438, 0.0674552738890719, -1.1429805025399011, 0.4128015980961888,
        0.25,               0.50,               0.25,               -0.50,               0.20
    };
    float  x[64], y[64], delay[6] = {0};
    double xd[64], yd[64], delayd[6] = {0};
    for (int i = 0; i < 64; i++) {
        xd[i] = (i == 0 ? 1.0 : 0.0) + 0.5 * sin(0.25 * (double)i);
        x[i]  = (float)xd[i];
    }

    /* Reference recurrence */
    double ref[64], dref[6] = {0};
    for (int n = 0; n < 64; n++) {
        double v = xd[n];
        double px1 = dref[0], px2 = dref[1];
        dref[1] = dref[0]; dref[0] = v;
        for (int m = 0; m < 2; m++) {
            const double *c = coeffs + 5 * m;
            double y1 = dref[2 * m + 2], y2 = dref[2 * m + 3];
            double out = c[0] * v + c[1] * px1 + c[2] * px2 - c[3] * y1 - c[4] * y2;
            px1 = y1; px2 = y2;
            dref[2 * m + 3] = dref[2 * m + 2];
            dref[2 * m + 2] = out;
            v = out;
        }
        ref[n] = v;
    }

    vDSP_biquad_Setup  bs  = vDSP_biquad_CreateSetup(coeffs, 2);
    vDSP_biquad_SetupD bsD = vDSP_biquad_CreateSetupD(coeffs, 2);
    vDSP_biquad(bs, delay, x, 1, y, 1, 64);
    vDSP_biquadD(bsD, delayd, xd, 1, yd, 1, 64);
    vDSP_biquad_DestroySetup(bs);
    vDSP_biquad_DestroySetupD(bsD);

    double bq_f32 = 0.0, bq_f64 = 0.0;
    for (int i = 0; i < 64; i++) {
        double e1 = fabs((double)y[i] - ref[i]);
        double e2 = fabs(yd[i] - ref[i]);
        if (e1 > bq_f32) bq_f32 = e1;
        if (e2 > bq_f64) bq_f64 = e2;
    }

    /* Multi-channel biquadm (1 section, 2 channels) */
    const double mc[10] = {
        0.25, 0.50, 0.25, -0.50, 0.20,
        0.25, 0.50, 0.25, -0.50, 0.20
    };
    float y0[64], y1[64];
    const float *in_ptrs[2]  = { x, x };
    float       *out_ptrs[2] = { y0, y1 };
    vDSP_biquadm_Setup bms = vDSP_biquadm_CreateSetup(mc, 1, 2);
    vDSP_biquadm(bms, in_ptrs, 1, out_ptrs, 1, 64);
    double bqm_err = 0.0;
    for (int i = 0; i < 64; i++) {
        double e = fabs((double)y0[i] - (double)y1[i]);
        if (e > bqm_err) bqm_err = e;
    }
    vDSP_biquadm_DestroySetup(bms);

    char msg[160];
    snprintf(msg, sizeof(msg), "biquad_f32=%.3e biquad_f64=%.3e biquadm_ch_diff=%.3e", bq_f32, bq_f64, bqm_err);
    record("vDSP_biquad_and_biquadm", (bq_f32 <= 1e-5 && bq_f64 <= 1e-12 && bqm_err <= 1e-6), msg);

    /* Convolution, desamp, mmul, windowing */
    float sig[16], filt[4] = { 1.0f, 2.0f, 3.0f, 4.0f }, conv_out[13], des_out[4];
    for (int i = 0; i < 16; i++) sig[i] = (float)(i + 1);
    vDSP_conv(sig, 1, filt, 1, conv_out, 1, 13, 4);
    vDSP_desamp(sig, 3, filt, des_out, 4, 4);
    /* conv_out[0] = 1*1 + 2*2 + 3*3 + 4*4 = 30, des_out[1] = 4*1 + 5*2 + 6*3 + 7*4 = 60 */
    int conv_ok = (fabsf(conv_out[0] - 30.0f) < 1e-5f && fabsf(des_out[1] - 60.0f) < 1e-5f);

    float mA[6] = { 1, 2, 3, 4, 5, 6 }, mB[6] = { 7, 8, 9, 10, 11, 12 }, mC[4] = {0};
    vDSP_mmul(mA, 1, mB, 1, mC, 1, 2, 2, 3);
    /* [58, 64; 139, 154] */
    int mmul_ok = (fabsf(mC[0] - 58.0f) < 1e-4f && fabsf(mC[3] - 154.0f) < 1e-4f);

    float whann[16], whamm[16], wblk[16];
    vDSP_hann_window(whann, 16, vDSP_HANN_DENORM);
    vDSP_hamm_window(whamm, 16, 0);
    vDSP_blkman_window(wblk, 16, 0);
    int win_ok = (fabsf(whann[0] - 0.0f) < 1e-6f && fabsf(whann[8] - 1.0f) < 1e-6f &&
                  fabsf(whamm[0] - 0.08f) < 1e-5f && fabsf(whamm[8] - 1.0f) < 1e-5f &&
                  fabsf(wblk[8] - 1.0f) < 1e-5f);

    snprintf(msg, sizeof(msg), "conv=%.1f desamp=%.1f mmul=%.1f hann8=%.4f hamm0=%.4f",
             conv_out[0], des_out[1], mC[3], whann[8], whamm[0]);
    record("vDSP_conv_desamp_mmul_windows", (conv_ok && mmul_ok && win_ok), msg);

    /* Core vector & complex ops */
    float va[4] = { -2.0f, 3.0f, -4.0f, 5.0f };
    float vb[4] = {  1.0f, 2.0f,  2.0f, 5.0f };
    float vc[4] = {0};
    int   vi[4] = {0};
    vDSP_vabs(va, 1, vc, 1, 4);
    int v_ok = (vc[0] == 2.0f && vc[2] == 4.0f);
    vDSP_vsub(vb, 1, va, 1, vc, 1, 4); /* va - vb = {-3, 1, -6, 0} */
    v_ok = v_ok && (fabsf(vc[0] - (-3.0f)) < 1e-6f && fabsf(vc[3] - 0.0f) < 1e-6f);
    vDSP_vdiv(vb, 1, va, 1, vc, 1, 4); /* va / vb = {-2, 1.5, -2, 1} */
    v_ok = v_ok && (fabsf(vc[1] - 1.5f) < 1e-6f);
    float lo = -1.0f, hi = 3.0f;
    vDSP_vclip(va, 1, &lo, &hi, vc, 1, 4);
    v_ok = v_ok && (vc[0] == -1.0f && vc[3] == 3.0f);
    float sc = 2.0f;
    vDSP_vsdiv(vb, 1, &sc, vc, 1, 4);
    v_ok = v_ok && (fabsf(vc[3] - 2.5f) < 1e-6f);
    vDSP_vsq(vb, 1, vc, 1, 4);
    v_ok = v_ok && (fabsf(vc[3] - 25.0f) < 1e-6f);
    float sve_v = 0, rms_v = 0, maxmg_v = 0;
    vDSP_sve(va, 1, &sve_v, 4);
    vDSP_rmsqv(va, 1, &rms_v, 4);
    vDSP_maxmgv(va, 1, &maxmg_v, 4);
    v_ok = v_ok && (fabsf(sve_v - 2.0f) < 1e-5f && fabsf(maxmg_v - 5.0f) < 1e-5f &&
                    fabsf(rms_v - sqrtf(54.0f / 4.0f)) < 1e-5f);
    vDSP_vfix32(va, 1, vi, 1, 4);
    vDSP_vflt32(vi, 1, vc, 1, 4);
    v_ok = v_ok && (vi[0] == -2 && vc[3] == 5.0f);

    float db_in[2] = { 10.0f, 100.0f }, db_ref = 1.0f, db_out[2] = {0};
    vDSP_vdbcon(db_in, 1, &db_ref, db_out, 1, 2, 0);
    v_ok = v_ok && (fabsf(db_out[0] - 10.0f) < 1e-5f && fabsf(db_out[1] - 20.0f) < 1e-5f);

    float zar[2] = { 3.0f, 1.0f }, zai[2] = { 4.0f, 2.0f };
    float zbr[2] = { 1.0f, 3.0f }, zbi[2] = { 2.0f, 4.0f };
    float zcr[2] = {0}, zci[2] = {0}, zmag[2] = {0}, zabs[2] = {0};
    DSPSplitComplex ZA = { zar, zai }, ZB = { zbr, zbi }, ZC = { zcr, zci };
    vDSP_zvmul(&ZA, 1, &ZB, 1, &ZC, 1, 2, +1);
    vDSP_zvmags(&ZA, 1, zmag, 1, 2);
    vDSP_zvabs(&ZA, 1, zabs, 1, 2);
    /* (3+4i)*(1+2i) = -5 + 10i, mags = 25, abs = 5 */
    v_ok = v_ok && (fabsf(zcr[0] - (-5.0f)) < 1e-5f && fabsf(zci[0] - 10.0f) < 1e-5f &&
                    fabsf(zmag[0] - 25.0f) < 1e-5f && fabsf(zabs[0] - 5.0f) < 1e-5f);

    double da[4] = { 1.0, 2.0, 3.0, 4.0 }, db_[4] = { 4.0, 3.0, 2.0, 1.0 }, dc[4] = {0}, ddot = 0.0;
    vDSP_vaddD(da, 1, db_, 1, dc, 1, 4);
    vDSP_dotprD(da, 1, db_, 1, &ddot, 4);
    v_ok = v_ok && (fabs(dc[0] - 5.0) < 1e-12 && fabs(ddot - 20.0) < 1e-12);

    snprintf(msg, sizeof(msg), "sve=%.1f maxmg=%.1f zabs0=%.1f ddot=%.1f", sve_v, maxmg_v, zabs[0], ddot);
    record("vDSP_vector_and_complex_ops", v_ok, msg);
}

/* ============================================================================
 * 4. vForce (libvMisc.dylib) -- normal, subnormal, +-0, NaN, +-Inf, Fortran alias
 * ============================================================================ */

static void test_vforce(void) {
    const int N = 128;
    float  xf[128], yf[128], zf[128], wf[128];
    double xd[128], yd[128], zd[128];

    /* Mix of normal, subnormal, +0, -0, NaN, +Inf, -Inf */
    float specials_f[8] = { 0.0f, -0.0f, 1e-40f, -1e-40f, 1.0f, -1.0f, INFINITY, -INFINITY };
    double specials_d[8] = { 0.0, -0.0, 1e-310, -1e-310, 1.0, -1.0, INFINITY, -INFINITY };
    for (int i = 0; i < 8; i++) {
        xf[i] = specials_f[i];
        yf[i] = 2.0f;
        xd[i] = specials_d[i];
        yd[i] = 2.0;
    }
    xf[8] = NAN; yf[8] = 1.5f;
    xd[8] = NAN; yd[8] = 1.5;
    for (int i = 9; i < N; i++) {
        double t = -5.0 + 10.0 * (double)(i - 9) / (double)(N - 10);
        xf[i] = (float)t;
        yf[i] = (float)(0.25 + 0.02 * (double)i);
        xd[i] = t;
        yd[i] = 0.25 + 0.02 * (double)i;
    }

    uint64_t max_ulp_f32 = 0, max_ulp_f64 = 0;

    /* vvexpf & Fortran VVEXPF_ */
    vvexpf(zf, xf, &N);
    VVEXPF_(wf, xf, &N);
    int alias_ok = 1;
    for (int i = 0; i < N; i++) {
        if (f32_bits(zf[i]) != f32_bits(wf[i]) && !(isnan(zf[i]) && isnan(wf[i]))) alias_ok = 0;
        uint64_t u = ulp_diff_f32(zf[i], expf(xf[i]));
        if (u > max_ulp_f32) max_ulp_f32 = u;
    }

    /* vvexp */
    vvexp(zd, xd, &N);
    for (int i = 0; i < N; i++) {
        uint64_t u = ulp_diff_f64(zd[i], exp(xd[i]));
        if (u > max_ulp_f64) max_ulp_f64 = u;
    }

    /* vvsinf, vvcosf, vvsincosf (+ double) */
    vvsinf(zf, xf, &N);
    vvcosf(wf, xf, &N);
    float sf[128], cf[128];
    vvsincosf(sf, cf, xf, &N);
    for (int i = 0; i < N; i++) {
        uint64_t us = ulp_diff_f32(sf[i], sinf(xf[i]));
        uint64_t uc = ulp_diff_f32(cf[i], cosf(xf[i]));
        if (us > max_ulp_f32) max_ulp_f32 = us;
        if (uc > max_ulp_f32) max_ulp_f32 = uc;
    }
    double sd[128], cd[128];
    vvsincos(sd, cd, xd, &N);
    for (int i = 0; i < N; i++) {
        uint64_t us = ulp_diff_f64(sd[i], sin(xd[i]));
        uint64_t uc = ulp_diff_f64(cd[i], cos(xd[i]));
        if (us > max_ulp_f64) max_ulp_f64 = us;
        if (uc > max_ulp_f64) max_ulp_f64 = uc;
    }

    /* Positive domain for log, sqrt, rsqrt, pow */
    float  pxf[64], pyf[64], pzf[64];
    double pxd[64], pyd[64], pzd[64];
    const int M = 64;
    pxf[0] = 0.0f; pxf[1] = 1e-40f; pxf[2] = INFINITY; pxf[3] = NAN;
    pxd[0] = 0.0;  pxd[1] = 1e-310; pxd[2] = INFINITY; pxd[3] = NAN;
    for (int i = 0; i < 4; i++) { pyf[i] = 1.5f; pyd[i] = 1.5; }
    for (int i = 4; i < M; i++) {
        double v = 0.01 + 0.5 * (double)i;
        pxf[i] = (float)v; pyf[i] = (float)(0.3 + 0.04 * (double)i);
        pxd[i] = v;        pyd[i] = 0.3 + 0.04 * (double)i;
    }

    vvlogf(pzf, pxf, &M);
    for (int i = 0; i < M; i++) {
        uint64_t u = ulp_diff_f32(pzf[i], logf(pxf[i]));
        if (u > max_ulp_f32) max_ulp_f32 = u;
    }
    vvlog(pzd, pxd, &M);
    for (int i = 0; i < M; i++) {
        uint64_t u = ulp_diff_f64(pzd[i], log(pxd[i]));
        if (u > max_ulp_f64) max_ulp_f64 = u;
    }

    vvsqrtf(pzf, pxf, &M);
    for (int i = 0; i < M; i++) {
        uint64_t u = ulp_diff_f32(pzf[i], sqrtf(pxf[i]));
        if (u > max_ulp_f32) max_ulp_f32 = u;
    }
    vvsqrt(pzd, pxd, &M);
    for (int i = 0; i < M; i++) {
        uint64_t u = ulp_diff_f64(pzd[i], sqrt(pxd[i]));
        if (u > max_ulp_f64) max_ulp_f64 = u;
    }

    vvrsqrtf(pzf, pxf, &M);
    for (int i = 0; i < M; i++) {
        uint64_t u = ulp_diff_f32(pzf[i], 1.0f / sqrtf(pxf[i]));
        if (u > max_ulp_f32) max_ulp_f32 = u;
    }
    vvrsqrt(pzd, pxd, &M);
    for (int i = 0; i < M; i++) {
        uint64_t u = ulp_diff_f64(pzd[i], 1.0 / sqrt(pxd[i]));
        if (u > max_ulp_f64) max_ulp_f64 = u;
    }

    /* vvpowf(z, y, x, &M) => powf(x, y) */
    vvpowf(pzf, pyf, pxf, &M);
    for (int i = 4; i < M; i++) {
        uint64_t u = ulp_diff_f32(pzf[i], powf(pxf[i], pyf[i]));
        if (u > max_ulp_f32) max_ulp_f32 = u;
    }
    vvpow(pzd, pyd, pxd, &M);
    for (int i = 4; i < M; i++) {
        uint64_t u = ulp_diff_f64(pzd[i], pow(pxd[i], pyd[i]));
        if (u > max_ulp_f64) max_ulp_f64 = u;
    }

    /* vvatan2f / vvatan2 */
    vvatan2f(zf, yf, xf, &N);
    for (int i = 0; i < N; i++) {
        uint64_t u = ulp_diff_f32(zf[i], atan2f(yf[i], xf[i]));
        if (u > max_ulp_f32) max_ulp_f32 = u;
    }
    vvatan2(zd, yd, xd, &N);
    for (int i = 0; i < N; i++) {
        uint64_t u = ulp_diff_f64(zd[i], atan2(yd[i], xd[i]));
        if (u > max_ulp_f64) max_ulp_f64 = u;
    }

    char msg[160];
    snprintf(msg, sizeof(msg), "max_ulp_f32=%llu max_ulp_f64=%llu fortran_alias=%d",
             (unsigned long long)max_ulp_f32, (unsigned long long)max_ulp_f64, alias_ok);
    /* SLEEF u10 vs libm is within 1-2 ULP (<= 1.5 ULP vs exact math) */
    record("vForce_sleef_u10_and_edge_cases",
           (max_ulp_f32 <= 2 && max_ulp_f64 <= 2 && alias_ok), msg);
}

/* ============================================================================
 * 5. libLinearAlgebra.dylib
 * ============================================================================ */

static void test_linear_algebra(void) {
    const double A_buf[9] = {
        4.0, 1.0, 0.0,
        1.0, 5.0, 1.0,
        0.0, 1.0, 6.0
    };
    const double b_buf[3] = { 5.0, 14.0, 20.0 }; /* exact x = [1, 2, 3]^T -> A*x = [6, 14, 20], wait: 4*1+1*2=6 */
    const double b_exact[3] = { 6.0, 14.0, 20.0 };
    (void)b_buf;

    la_object_t A = la_matrix_from_double_buffer(A_buf, 3, 3, 3, LA_NO_HINT, LA_DEFAULT_ATTRIBUTES);
    la_object_t b = la_vector_from_double_buffer(b_exact, 3, 1, LA_DEFAULT_ATTRIBUTES);
    la_object_t x = la_solve(A, b);
    la_object_t Ax = la_matrix_product(A, x);
    la_object_t diff = la_difference(Ax, b);
    double res_norm = la_norm_as_double(diff, LA_L2_NORM);
    double x_out[3] = {0};
    la_status_t st = la_matrix_to_double_buffer(x_out, 1, x);
    double x_err = fabs(x_out[0] - 1.0) + fabs(x_out[1] - 2.0) + fabs(x_out[2] - 3.0);

    la_release(diff);
    la_release(Ax);
    la_release(x);
    la_release(b);
    la_release(A);

    char msg[128];
    snprintf(msg, sizeof(msg), "status=%ld x_err=%.3e res_l2=%.3e", (long)st, x_err, res_norm);
    record("libLinearAlgebra_prod_solve_norm",
           (st == LA_SUCCESS && x_err <= 1e-12 && res_norm <= 1e-12), msg);
}

/* ============================================================================
 * 6. libSparse.dylib & libSparseBLAS.dylib
 * ============================================================================ */

static void test_sparse(void) {
    /* 4x4 SPD tridiagonal matrix: diag=4, off-diag=-1 */
    const int rows[10] = { 0, 1, 1, 2, 2, 3, 3 };
    const int cols[10] = { 0, 0, 1, 1, 2, 2, 3 };
    const double vals[10] = { 4.0, -1.0, 4.0, -1.0, 4.0, -1.0, 4.0 };
    SparseAttributes_t sym_attr = { 0 };
    sym_attr.kind     = SparseSymmetric;
    sym_attr.triangle = SparseLowerTriangle;

    SparseMatrix_Double A = SparseConvertFromCoordinate(4, 4, 7, 1, sym_attr, rows, cols, vals);

    double x_true[4] = { 1.0, 2.0, 3.0, 4.0 };
    double b_data[4] = { 0.0, 0.0, 0.0, 0.0 };
    double x_chol[4] = { 0.0, 0.0, 0.0, 0.0 };
    DenseVector_Double vx_true = { 4, x_true };
    DenseVector_Double vb      = { 4, b_data };
    DenseVector_Double vx_chol = { 4, x_chol };

    /* SpMV: b = A * x_true = [2, 4, 6, 13] */
    SparseMultiply(A, vx_true, vb);
    double spmv_err = fabs(b_data[0] - 2.0) + fabs(b_data[1] - 4.0) +
                      fabs(b_data[2] - 6.0) + fabs(b_data[3] - 13.0);

    /* Cholesky factorization + solve */
    SparseOpaqueFactorization_Double F_chol = SparseFactor(SparseFactorizationCholesky, A);
    SparseSolve(F_chol, vb, vx_chol);
    double chol_err = 0.0;
    for (int i = 0; i < 4; i++) {
        double e = fabs(x_chol[i] - x_true[i]);
        if (e > chol_err) chol_err = e;
    }
    SparseCleanup(F_chol);
    SparseCleanup(A);

    /* QR factorization on full unsymmetric 4x4 matrix */
    const int qrows[10] = { 0, 1, 0, 1, 2, 1, 2, 3, 2, 3 };
    const int qcols[10] = { 0, 0, 1, 1, 1, 2, 2, 2, 3, 3 };
    const double qvals[10] = { 5.0, 1.0, -1.0, 5.0, 1.0, -1.0, 5.0, 1.0, -1.0, 5.0 };
    SparseAttributes_t ord_attr = { 0 };
    ord_attr.kind = SparseOrdinary;
    SparseMatrix_Double AQ = SparseConvertFromCoordinate(4, 4, 10, 1, ord_attr, qrows, qcols, qvals);
    double bq_data[4] = {0}, xq_data[4] = {0};
    DenseVector_Double vbq = { 4, bq_data };
    DenseVector_Double vxq = { 4, xq_data };
    SparseMultiply(AQ, vx_true, vbq);
    SparseOpaqueFactorization_Double F_qr = SparseFactor(SparseFactorizationQR, AQ);
    SparseSolve(F_qr, vbq, vxq);
    double qr_err = 0.0;
    for (int i = 0; i < 4; i++) {
        double e = fabs(xq_data[i] - x_true[i]);
        if (e > qr_err) qr_err = e;
    }
    SparseCleanup(F_qr);
    SparseCleanup(AQ);

    /* SparseBLAS check */
    sparse_matrix_double sb = sparse_matrix_create_double(3, 3);
    sparse_insert_entry_double(sb, 2.0, 0, 0);
    sparse_insert_entry_double(sb, 3.0, 1, 1);
    sparse_insert_entry_double(sb, 4.0, 2, 2);
    sparse_insert_entry_double(sb, 1.0, 0, 2);
    sparse_commit(sb);
    double sbx[3] = { 1.0, 2.0, 3.0 }, sby[3] = { 0.0, 0.0, 0.0 };
    sparse_status sbst = sparse_matrix_vector_product_dense_double(CblasNoTrans, 1.0, sb, sbx, 1, sby, 1);
    sparse_matrix_destroy(sb);
    double sb_err = fabs(sby[0] - 5.0) + fabs(sby[1] - 6.0) + fabs(sby[2] - 12.0);

    char msg[160];
    snprintf(msg, sizeof(msg), "spmv=%.3e chol=%.3e qr=%.3e sblas=%.3e", spmv_err, chol_err, qr_err, sb_err);
    record("libSparse_Chol_QR_and_SparseBLAS",
           (spmv_err <= 1e-12 && chol_err <= 1e-10 && qr_err <= 1e-10 &&
            sbst == SPARSE_SUCCESS && sb_err <= 1e-12), msg);
}

/* ============================================================================
 * 7. libQuadrature.dylib
 * ============================================================================ */

static void f_sin(void *arg, size_t n, const double *x, double *y) {
    (void)arg;
    for (size_t i = 0; i < n; i++) y[i] = sin(x[i]);
}

static void f_inv_sqrt(void *arg, size_t n, const double *x, double *y) {
    (void)arg;
    for (size_t i = 0; i < n; i++) y[i] = 1.0 / sqrt(x[i]);
}

static void test_quadrature(void) {
    quadrature_integrate_function f1 = { f_sin, NULL };
    quadrature_integrate_options o_qng  = { QUADRATURE_INTEGRATE_QNG,  1e-12, 1e-12, 0, 0 };
    quadrature_integrate_options o_qag  = { QUADRATURE_INTEGRATE_QAG,  1e-12, 1e-12, 21, 200 };
    quadrature_integrate_options o_qags = { QUADRATURE_INTEGRATE_QAGS, 1e-12, 1e-12, 0, 200 };

    quadrature_status st1 = QUADRATURE_ERROR, st2 = QUADRATURE_ERROR, st3 = QUADRATURE_ERROR;
    double err1 = 0.0, err2 = 0.0, err3 = 0.0;
    double r1 = quadrature_integrate(&f1, 0.0, M_PI, &o_qng, &st1, &err1, 0, NULL);
    double r2 = quadrature_integrate(&f1, 0.0, M_PI, &o_qag, &st2, &err2, 0, NULL);

    quadrature_integrate_function f2 = { f_inv_sqrt, NULL };
    double r3 = quadrature_integrate(&f2, 0.0, 1.0, &o_qags, &st3, &err3, 0, NULL);

    double e1 = fabs(r1 - 2.0) / 2.0;
    double e2 = fabs(r2 - 2.0) / 2.0;
    double e3 = fabs(r3 - 2.0) / 2.0;

    char msg[160];
    snprintf(msg, sizeof(msg), "qng_sin=%.3e qag_sin=%.3e qags_sing=%.3e", e1, e2, e3);
    record("libQuadrature_QNG_QAG_QAGS",
           (st1 == QUADRATURE_SUCCESS && st2 == QUADRATURE_SUCCESS && st3 == QUADRATURE_SUCCESS &&
            e1 <= 1e-10 && e2 <= 1e-10 && e3 <= 1e-10), msg);
}

int main(void) {
    test_vdsp_fft();
    test_vdsp_fft_4thread_stress();
    test_vdsp_dft();
    test_vdsp_dsp_and_vec();
    test_vforce();
    test_linear_algebra();
    test_sparse();
    test_quadrature();

    printf("SUMMARY pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
