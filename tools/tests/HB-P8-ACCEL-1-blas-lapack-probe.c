/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-ACCEL-1-blas-lapack-probe.c -- Host-vs-EdenOS parity probe for
 * Accelerate.framework / vecLib.framework / libBLAS.dylib / libLAPACK.dylib.
 *
 * Compiles and runs identically on stock macOS (Apple Accelerate) and EdenOS
 * in all 3 ABI modes:
 *   1. Legacy LP64:  (default, no extra -D flags)
 *   2. NEWLAPACK:    -DACCELERATE_NEW_LAPACK
 *   3. ILP64:        -DACCELERATE_NEW_LAPACK -DACCELERATE_LAPACK_ILP64
 */

#include <Accelerate/Accelerate.h>
#include <complex.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(ACCELERATE_NEW_LAPACK)
typedef __LAPACK_int lapack_int_t;
#if defined(ACCELERATE_LAPACK_ILP64)
#define ABI_MODE_NAME "NEWLAPACK_ILP64"
#define EXPECTED_INT_BYTES 8
#else
#define ABI_MODE_NAME "NEWLAPACK_LP64"
#define EXPECTED_INT_BYTES 4
#endif
#else
typedef __CLPK_integer lapack_int_t;
#define ABI_MODE_NAME "LEGACY_LP64"
#define EXPECTED_INT_BYTES 4
#endif

static int g_pass = 0;
static int g_fail = 0;

static void report(const char *name, int ok, const char *detail) {
    if (ok) {
        g_pass++;
        printf("PASS [%s] %s (%s)\n", ABI_MODE_NAME, name, detail);
    } else {
        g_fail++;
        printf("FAIL [%s] %s (%s)\n", ABI_MODE_NAME, name, detail);
    }
}

/* ---- 1. Integer width check ---- */
static void test_abi_int_size(void) {
    char buf[128];
    int sz = (int)sizeof(lapack_int_t);
    snprintf(buf, sizeof(buf), "sizeof(int_t)=%d expected=%d", sz, EXPECTED_INT_BYTES);
    report("abi_int_size", sz == EXPECTED_INT_BYTES, buf);
}

/* ---- 2. GEMM: sgemm, dgemm, cgemm, zgemm + Fortran dgemm_ ---- */
static void test_gemm(void) {
    /* A (2x3) * B (3x2) = C (2x2), row-major */
    const float Af[6] = {1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f};
    const float Bf[6] = {7.0f, 8.0f, 9.0f, 10.0f, 11.0f, 12.0f};
    float Cf[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    /* 2.0 * (A*B) + 0.5 * C_init; A*B = [[58, 64], [139, 154]] */
    const float Cf_ref[4] = {116.5f, 128.5f, 278.5f, 308.5f};
    cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans,
                2, 2, 3, 2.0f, Af, 3, Bf, 2, 0.5f, Cf, 2);
    double err_s = 0.0, norm_s = 0.0;
    for (int i = 0; i < 4; i++) {
        double d = (double)Cf[i] - (double)Cf_ref[i];
        err_s += d * d;
        norm_s += (double)Cf_ref[i] * (double)Cf_ref[i];
    }
    double rel_s = sqrt(err_s / norm_s);
    char buf[128];
    snprintf(buf, sizeof(buf), "rel_err=%.3e", rel_s);
    report("cblas_sgemm", rel_s <= 1e-5, buf);

    const double Ad[6] = {1.0, 2.0, 3.0, 4.0, 5.0, 6.0};
    const double Bd[6] = {7.0, 8.0, 9.0, 10.0, 11.0, 12.0};
    double Cd[4] = {1.0, 1.0, 1.0, 1.0};
    const double Cd_ref[4] = {116.5, 128.5, 278.5, 308.5};
    cblas_dgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans,
                2, 2, 3, 2.0, Ad, 3, Bd, 2, 0.5, Cd, 2);
    double err_d = 0.0, norm_d = 0.0;
    for (int i = 0; i < 4; i++) {
        double d = Cd[i] - Cd_ref[i];
        err_d += d * d;
        norm_d += Cd_ref[i] * Cd_ref[i];
    }
    double rel_d = sqrt(err_d / norm_d);
    snprintf(buf, sizeof(buf), "rel_err=%.3e", rel_d);
    report("cblas_dgemm", rel_d <= 1e-12, buf);

    /* Complex cgemm (2x2 * 2x2) */
    float Ac[8] = {1.0f, 2.0f,  3.0f, -1.0f,
                   0.0f, 1.0f,  2.0f,  2.0f};
    float Bc[8] = {2.0f, -1.0f, 1.0f,  0.0f,
                   0.0f,  3.0f, -1.0f, 1.0f};
    float Cc[8] = {0};
    float alpha_c[2] = {1.0f, 0.0f};
    float beta_c[2]  = {0.0f, 0.0f};
    cblas_cgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans,
                2, 2, 2, (const void *)alpha_c, (const void *)Ac, 2,
                (const void *)Bc, 2, (const void *)beta_c, (void *)Cc, 2);
    /* Analytic:
       C00 = (1+2i)(2-i) + (3-i)(3i) = (4+3i) + (3+9i) = 7+12i
       C01 = (1+2i)(1)   + (3-i)(-1+i) = (1+2i) + (-2+4i) = -1+6i
       C10 = (i)(2-i)    + (2+2i)(3i) = (1+2i) + (-6+6i) = -5+8i
       C11 = (i)(1)      + (2+2i)(-1+i) = i + (-4+0i) = -4+i */
    const float Cc_ref[8] = {7.0f, 12.0f, -1.0f, 6.0f, -5.0f, 8.0f, -4.0f, 1.0f};
    double err_c = 0.0, norm_c = 0.0;
    for (int i = 0; i < 8; i++) {
        double d = (double)Cc[i] - (double)Cc_ref[i];
        err_c += d * d;
        norm_c += (double)Cc_ref[i] * (double)Cc_ref[i];
    }
    double rel_c = sqrt(err_c / norm_c);
    snprintf(buf, sizeof(buf), "rel_err=%.3e", rel_c);
    report("cblas_cgemm", rel_c <= 1e-5, buf);

    /* Complex zgemm (2x2 * 2x2) */
    double Az[8] = {1.0, 2.0,  3.0, -1.0,
                    0.0, 1.0,  2.0,  2.0};
    double Bz[8] = {2.0, -1.0, 1.0,  0.0,
                    0.0,  3.0, -1.0, 1.0};
    double Cz[8] = {0};
    double alpha_z[2] = {1.0, 0.0};
    double beta_z[2]  = {0.0, 0.0};
    cblas_zgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans,
                2, 2, 2, (const void *)alpha_z, (const void *)Az, 2,
                (const void *)Bz, 2, (const void *)beta_z, (void *)Cz, 2);
    const double Cz_ref[8] = {7.0, 12.0, -1.0, 6.0, -5.0, 8.0, -4.0, 1.0};
    double err_z = 0.0, norm_z = 0.0;
    for (int i = 0; i < 8; i++) {
        double d = Cz[i] - Cz_ref[i];
        err_z += d * d;
        norm_z += Cz_ref[i] * Cz_ref[i];
    }
    double rel_z = sqrt(err_z / norm_z);
    snprintf(buf, sizeof(buf), "rel_err=%.3e", rel_z);
    report("cblas_zgemm", rel_z <= 1e-12, buf);

#if defined(ACCELERATE_NEW_LAPACK)
    /* Fortran dgemm_ (col-major): A (2x2) * B (2x2) */
    char trans = 'N';
    lapack_int_t m = 2, n = 2, k = 2, lda = 2, ldb = 2, ldc = 2;
    double alpha = 1.0, beta = 0.0;
    double Afm[4] = {1.0, 3.0, 2.0, 4.0}; /* [[1,2],[3,4]] col-major */
    double Bfm[4] = {5.0, 7.0, 6.0, 8.0}; /* [[5,6],[7,8]] col-major */
    double Cfm[4] = {0};
    dgemm_(&trans, &trans, &m, &n, &k, &alpha, Afm, &lda, Bfm, &ldb, &beta, Cfm, &ldc);
    /* [[19, 22], [43, 50]] col-major = {19, 43, 22, 50} */
    const double Cfm_ref[4] = {19.0, 43.0, 22.0, 50.0};
    double ef = 0.0, nf = 0.0;
    for (int i = 0; i < 4; i++) { ef += (Cfm[i] - Cfm_ref[i]) * (Cfm[i] - Cfm_ref[i]); nf += Cfm_ref[i] * Cfm_ref[i]; }
    double rel_f = sqrt(ef / nf);
    snprintf(buf, sizeof(buf), "rel_err=%.3e", rel_f);
    report("fortran_dgemm", rel_f <= 1e-12, buf);
#endif
}

/* ---- 3. Complex dot products + f2c hidden-pointer ABI check ---- */
static void test_complex_dot(void) {
    /* x = [1+2i, 3-4i, -2+5i], y = [2-1i, -1+3i, 4+2i]
     * conj(x) . y = (1-2i)(2-i) + (3+4i)(-1+3i) + (-2-5i)(4+2i)
     *             = (0-5i) + (-15+5i) + (2-24i) = -13 - 24i
     * x . y       = (1+2i)(2-i) + (3-4i)(-1+3i) + (-2+5i)(4+2i)
     *             = (4+3i) + (9+13i) + (-18+16i) = -5 + 32i
     */
    const float xf[6] = {1.0f, 2.0f, 3.0f, -4.0f, -2.0f, 5.0f};
    const float yf[6] = {2.0f, -1.0f, -1.0f, 3.0f, 4.0f, 2.0f};
    const double xd[6] = {1.0, 2.0, 3.0, -4.0, -2.0, 5.0};
    const double yd[6] = {2.0, -1.0, -1.0, 3.0, 4.0, 2.0};
    float cf[2] = {0}, uf[2] = {0};
    double cd[2] = {0}, ud[2] = {0};
    char buf[128];

    cblas_cdotc_sub(3, (const void *)xf, 1, (const void *)yf, 1, (void *)cf);
    cblas_cdotu_sub(3, (const void *)xf, 1, (const void *)yf, 1, (void *)uf);
    double ec = hypot(cf[0] - (-13.0), cf[1] - (-24.0));
    double eu = hypot(uf[0] - (-5.0),  uf[1] - (32.0));
    snprintf(buf, sizeof(buf), "cdotc=(%.1f,%.1f) cdotu=(%.1f,%.1f)", cf[0], cf[1], uf[0], uf[1]);
    report("cblas_cdot_sub", ec <= 1e-5 && eu <= 1e-5, buf);

    cblas_zdotc_sub(3, (const void *)xd, 1, (const void *)yd, 1, (void *)cd);
    cblas_zdotu_sub(3, (const void *)xd, 1, (const void *)yd, 1, (void *)ud);
    double ezd = hypot(cd[0] - (-13.0), cd[1] - (-24.0));
    double ezu = hypot(ud[0] - (-5.0),  ud[1] - (32.0));
    snprintf(buf, sizeof(buf), "zdotc=(%.1f,%.1f) zdotu=(%.1f,%.1f)", cd[0], cd[1], ud[0], ud[1]);
    report("cblas_zdot_sub", ezd <= 1e-12 && ezu <= 1e-12, buf);

#if defined(ACCELERATE_NEW_LAPACK)
    volatile uint64_t canary_lo = 0xDEADBEEFCAFEBABEULL;
    __LAPACK_float_complex ret_cc = 0, ret_cu = 0;
    __LAPACK_double_complex ret_zc = 0, ret_zu = 0;
    volatile uint64_t canary_hi = 0x123456789ABCDEF0ULL;

    lapack_int_t n3 = 3, inc1 = 1;
    const __LAPACK_float_complex xfc[3] = {
        1.0f + 2.0f * I, 3.0f - 4.0f * I, -2.0f + 5.0f * I
    };
    const __LAPACK_float_complex yfc[3] = {
        2.0f - 1.0f * I, -1.0f + 3.0f * I, 4.0f + 2.0f * I
    };
    const __LAPACK_double_complex xdc[3] = {
        1.0 + 2.0 * I, 3.0 - 4.0 * I, -2.0 + 5.0 * I
    };
    const __LAPACK_double_complex ydc[3] = {
        2.0 - 1.0 * I, -1.0 + 3.0 * I, 4.0 + 2.0 * I
    };

    cdotc_(&ret_cc, &n3, xfc, &inc1, yfc, &inc1);
    cdotu_(&ret_cu, &n3, xfc, &inc1, yfc, &inc1);
    zdotc_(&ret_zc, &n3, xdc, &inc1, ydc, &inc1);
    zdotu_(&ret_zu, &n3, xdc, &inc1, ydc, &inc1);

    int canaries_ok = (canary_lo == 0xDEADBEEFCAFEBABEULL &&
                       canary_hi == 0x123456789ABCDEF0ULL);
    double err_fcc = hypot((double)crealf(ret_cc) - (-13.0), (double)cimagf(ret_cc) - (-24.0));
    double err_fcu = hypot((double)crealf(ret_cu) - (-5.0),  (double)cimagf(ret_cu) - (32.0));
    double err_fzc = hypot(creal(ret_zc) - (-13.0), cimag(ret_zc) - (-24.0));
    double err_fzu = hypot(creal(ret_zu) - (-5.0),  cimag(ret_zu) - (32.0));

    snprintf(buf, sizeof(buf), "cc=(%.1f,%.1f) zc=(%.1f,%.1f) canaries=%d",
             (double)crealf(ret_cc), (double)cimagf(ret_cc),
             creal(ret_zc), cimag(ret_zc), canaries_ok);
    report("fortran_complex_dot_f2c_abi",
           canaries_ok && err_fcc <= 1e-5 && err_fcu <= 1e-5 && err_fzc <= 1e-12 && err_fzu <= 1e-12,
           buf);
#endif
}

/* ---- 4. LAPACK LU (dgetrf_ + dgetrs_) ---- */
static void test_lapack_lu(void) {
    lapack_int_t n = 4, nrhs = 1, lda = 4, ldb = 4, info = -99;
    lapack_int_t ipiv[4] = {0};
    /* Column-major 4x4 diagonally dominant matrix */
    const double A_orig[16] = {
        10.0,  2.0,  1.0,  0.5,
         1.0,  8.0, -1.0,  2.0,
         2.0, -1.0,  9.0,  1.0,
        -0.5,  1.0,  2.0,  7.0
    };
    double A[16];
    memcpy(A, A_orig, sizeof(A));
    const double x_true[4] = {1.0, -2.0, 3.0, -4.0};
    double b[4] = {0};
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++)
            b[i] += A_orig[i + j * 4] * x_true[j];

    dgetrf_(&n, &n, A, &lda, ipiv, &info);
    lapack_int_t info2 = -99;
    char trans = 'N';
    if (info == 0) {
        dgetrs_(&trans, &n, &nrhs, A, &lda, ipiv, b, &ldb, &info2);
    }
    double err = 0.0, nrm = 0.0;
    for (int i = 0; i < 4; i++) {
        double d = b[i] - x_true[i];
        err += d * d;
        nrm += x_true[i] * x_true[i];
    }
    double rel = sqrt(err / nrm);
    char buf[128];
    snprintf(buf, sizeof(buf), "info=%ld/%ld rel_err=%.3e", (long)info, (long)info2, rel);
    report("lapack_dgetrf_dgetrs", info == 0 && info2 == 0 && rel <= 1e-12, buf);
}

/* ---- 5. LAPACK Cholesky (dpotrf_) ---- */
static void test_lapack_cholesky(void) {
    lapack_int_t n = 4, lda = 4, info = -99;
    char uplo = 'L';
    /* Symmetric positive definite 4x4 */
    const double A_orig[16] = {
        16.0,  4.0,  2.0,  1.0,
         4.0, 10.0,  3.0,  2.0,
         2.0,  3.0,  9.0,  1.0,
         1.0,  2.0,  1.0,  8.0
    };
    double L[16];
    memcpy(L, A_orig, sizeof(L));
    dpotrf_(&uplo, &n, L, &lda, &info);
    /* Zero upper triangle */
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < j; i++)
            L[i + j * 4] = 0.0;
    /* Reconstruct L * L^T */
    double err = 0.0, nrm = 0.0;
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            double s = 0.0;
            for (int k = 0; k < 4; k++) s += L[i + k * 4] * L[j + k * 4];
            double d = s - A_orig[i + j * 4];
            err += d * d;
            nrm += A_orig[i + j * 4] * A_orig[i + j * 4];
        }
    }
    double rel = sqrt(err / nrm);
    char buf[128];
    snprintf(buf, sizeof(buf), "info=%ld rel_err=%.3e", (long)info, rel);
    report("lapack_dpotrf", info == 0 && rel <= 1e-12, buf);
}

/* ---- 6. LAPACK SVD (dgesdd_) ---- */
static void test_lapack_svd(void) {
    lapack_int_t m = 4, n = 3, lda = 4, ldu = 4, ldvt = 3, info = -99;
    char jobz = 'A';
    const double A_orig[12] = {
        1.0,  4.0,  7.0, 10.0,
        2.0,  5.0,  8.0, 11.0,
        3.0,  6.0, 10.0, 14.0
    };
    double A[12], S[3], U[16], VT[9];
    lapack_int_t iwork[8 * 3];
    memcpy(A, A_orig, sizeof(A));

    double wkopt = 0.0;
    lapack_int_t lwork = -1;
    dgesdd_(&jobz, &m, &n, A, &lda, S, U, &ldu, VT, &ldvt, &wkopt, &lwork, iwork, &info);
    lwork = (lapack_int_t)wkopt;
    if (lwork < 1) lwork = 256;
    double *work = (double *)malloc((size_t)lwork * sizeof(double));
    dgesdd_(&jobz, &m, &n, A, &lda, S, U, &ldu, VT, &ldvt, work, &lwork, iwork, &info);
    free(work);

    /* Reconstruct U * diag(S) * VT */
    double err = 0.0, nrm = 0.0;
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 3; j++) {
            double s = 0.0;
            for (int k = 0; k < 3; k++) s += U[i + k * 4] * S[k] * VT[k + j * 3];
            double d = s - A_orig[i + j * 4];
            err += d * d;
            nrm += A_orig[i + j * 4] * A_orig[i + j * 4];
        }
    }
    double rel = sqrt(err / nrm);
    int mono = (S[0] >= S[1] && S[1] >= S[2] && S[2] >= 0.0);
    char buf[128];
    snprintf(buf, sizeof(buf), "info=%ld S=[%.4f,%.4f,%.4f] rel_err=%.3e",
             (long)info, S[0], S[1], S[2], rel);
    report("lapack_dgesdd", info == 0 && mono && rel <= 1e-12, buf);
}

/* ---- 7. LAPACK Symmetric Eigensolver (dsyevd_) ---- */
static void test_lapack_eig(void) {
    lapack_int_t n = 4, lda = 4, info = -99;
    char jobz = 'V', uplo = 'U';
    const double A_orig[16] = {
         5.0,  2.0, -1.0,  0.5,
         2.0,  6.0,  1.5, -1.0,
        -1.0,  1.5,  7.0,  2.0,
         0.5, -1.0,  2.0,  4.0
    };
    double V[16], W[4];
    memcpy(V, A_orig, sizeof(V));

    double wkopt = 0.0;
    lapack_int_t iwkopt = 0, lwork = -1, liwork = -1;
    dsyevd_(&jobz, &uplo, &n, V, &lda, W, &wkopt, &lwork, &iwkopt, &liwork, &info);
    lwork = (lapack_int_t)wkopt;
    liwork = iwkopt;
    if (lwork < 1) lwork = 256;
    if (liwork < 1) liwork = 64;
    double *work = (double *)malloc((size_t)lwork * sizeof(double));
    lapack_int_t *iwork = (lapack_int_t *)malloc((size_t)liwork * sizeof(lapack_int_t));
    dsyevd_(&jobz, &uplo, &n, V, &lda, W, work, &lwork, iwork, &liwork, &info);
    free(work);
    free(iwork);

    /* Check ||A*V - V*diag(W)||_F / ||A||_F */
    double err = 0.0, nrm = 0.0;
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            double av = 0.0;
            for (int k = 0; k < 4; k++) av += A_orig[i + k * 4] * V[k + j * 4];
            double vw = V[i + j * 4] * W[j];
            double d = av - vw;
            err += d * d;
            nrm += A_orig[i + j * 4] * A_orig[i + j * 4];
        }
    }
    double rel = sqrt(err / nrm);
    char buf[128];
    snprintf(buf, sizeof(buf), "info=%ld W=[%.4f,%.4f,%.4f,%.4f] rel_err=%.3e",
             (long)info, W[0], W[1], W[2], W[3], rel);
    report("lapack_dsyevd", info == 0 && rel <= 1e-12, buf);
}

/* ---- 8. LAPACK QR (dgeqrf_ + dorgqr_) ---- */
static void test_lapack_qr(void) {
    lapack_int_t m = 4, n = 3, lda = 4, info = -99, info2 = -99;
    const double A_orig[12] = {
        1.0, 2.0, 3.0, 4.0,
        2.0, 1.0, 0.0, 5.0,
       -1.0, 3.0, 2.0, 1.0
    };
    double Q[12], tau[3];
    memcpy(Q, A_orig, sizeof(Q));

    double wkopt = 0.0;
    lapack_int_t lwork = -1;
    dgeqrf_(&m, &n, Q, &lda, tau, &wkopt, &lwork, &info);
    lwork = (lapack_int_t)wkopt;
    if (lwork < 1) lwork = 128;
    double *work = (double *)malloc((size_t)lwork * sizeof(double));
    dgeqrf_(&m, &n, Q, &lda, tau, work, &lwork, &info);

    double R[9] = {0};
    for (int j = 0; j < 3; j++)
        for (int i = 0; i <= j; i++)
            R[i + j * 3] = Q[i + j * 4];

    dorgqr_(&m, &n, &n, Q, &lda, tau, work, &lwork, &info2);
    free(work);

    double err = 0.0, nrm = 0.0;
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 3; j++) {
            double s = 0.0;
            for (int k = 0; k < 3; k++) s += Q[i + k * 4] * R[k + j * 3];
            double d = s - A_orig[i + j * 4];
            err += d * d;
            nrm += A_orig[i + j * 4] * A_orig[i + j * 4];
        }
    }
    double rel = sqrt(err / nrm);
    char buf[128];
    snprintf(buf, sizeof(buf), "info=%ld/%ld rel_err=%.3e", (long)info, (long)info2, rel);
    report("lapack_dgeqrf_dorgqr", info == 0 && info2 == 0 && rel <= 1e-12, buf);
}

/* ---- 9. Apple BLAS extensions (appleblas_dgeadd, catlas_daxpby) ---- */
static void test_apple_blas_ext(void) {
    const double A[4] = {1.0, 2.0, 3.0, 4.0};
    const double B[4] = {10.0, 20.0, 30.0, 40.0};
    double C[4] = {0};
    /* C = 2*A + 0.5*B^T (row-major 2x2):
       A = [[1,2],[3,4]], B^T = [[10,30],[20,40]]
       C = [[2+5, 4+15], [6+10, 8+20]] = [[7, 19], [16, 28]] */
    appleblas_dgeadd(CblasRowMajor, CblasNoTrans, CblasTrans, 2, 2,
                     2.0, A, 2, 0.5, B, 2, C, 2);
    const double C_ref[4] = {7.0, 19.0, 16.0, 28.0};
    double err = 0.0;
    for (int i = 0; i < 4; i++) err += fabs(C[i] - C_ref[i]);

    double y[4] = {1.0, 2.0, 3.0, 4.0};
    const double x[4] = {10.0, 20.0, 30.0, 40.0};
    /* y = 2*x + 3*y = {23, 46, 69, 92} */
    catlas_daxpby(4, 2.0, x, 1, 3.0, y, 1);
    double err2 = fabs(y[0] - 23.0) + fabs(y[1] - 46.0) + fabs(y[2] - 69.0) + fabs(y[3] - 92.0);
    char buf[128];
    snprintf(buf, sizeof(buf), "geadd_err=%.3e axpby_err=%.3e", err, err2);
    report("apple_blas_extensions", err <= 1e-12 && err2 <= 1e-12, buf);
}

/* ---- 10. Legacy vDSP + vImage regression smoke checks ---- */
static void test_vdsp_vimage_smoke(void) {
    /* vDSP vector + FFT round-trip */
    float a[4] = {1.0f, 2.0f, 3.0f, 4.0f};
    float b[4] = {5.0f, 6.0f, 7.0f, 8.0f};
    float c[4] = {0};
    float dot = 0.0f;
    vDSP_vadd(a, 1, b, 1, c, 1, 4);
    vDSP_dotpr(a, 1, b, 1, &dot, 4);

    const vDSP_Length log2n = 6; /* N = 64 */
    const vDSP_Length N = 1UL << log2n;
    float sig[64], out[64], rp[32], ip[32];
    for (vDSP_Length i = 0; i < N; i++) sig[i] = sinf(2.0f * 3.14159265f * 3.0f * (float)i / (float)N);
    DSPSplitComplex sc = { rp, ip };
    vDSP_ctoz((const DSPComplex *)sig, 2, &sc, 1, N / 2);
    FFTSetup setup = vDSP_create_fftsetup(log2n, kFFTRadix2);
    vDSP_fft_zrip(setup, &sc, 1, log2n, kFFTDirection_Forward);
    vDSP_fft_zrip(setup, &sc, 1, log2n, kFFTDirection_Inverse);
    vDSP_ztoc(&sc, 1, (DSPComplex *)out, 2, N / 2);
    vDSP_destroy_fftsetup(setup);
    float scale = 1.0f / (float)(2 * N);
    vDSP_vsmul(out, 1, &scale, out, 1, N);
    double fft_err = 0.0;
    for (vDSP_Length i = 0; i < N; i++) {
        double d = fabs((double)out[i] - (double)sig[i]);
        if (d > fft_err) fft_err = d;
    }

    /* vImage premultiply + Lanczos scale */
    uint8_t src_px[16 * 16 * 4], premul_px[16 * 16 * 4], dst_px[8 * 8 * 4];
    for (int i = 0; i < 16 * 16; i++) {
        src_px[4 * i + 0] = 200;
        src_px[4 * i + 1] = 100;
        src_px[4 * i + 2] = 50;
        src_px[4 * i + 3] = 128;
    }
    vImage_Buffer sbuf = { src_px, 16, 16, 16 * 4 };
    vImage_Buffer pbuf = { premul_px, 16, 16, 16 * 4 };
    vImage_Buffer dbuf = { dst_px, 8, 8, 8 * 4 };
    vImage_Error e1 = vImagePremultiplyData_RGBA8888(&sbuf, &pbuf, kvImageNoFlags);
    vImage_Error e2 = vImageScale_ARGB8888(&pbuf, &dbuf, NULL, kvImageHighQualityResampling);

    int ok = (fabsf(c[0] - 6.0f) < 1e-5f && fabsf(c[3] - 12.0f) < 1e-5f &&
              fabsf(dot - 70.0f) < 1e-4f && fft_err < 1e-5 &&
              e1 == kvImageNoError && e2 == kvImageNoError &&
              abs((int)premul_px[0] - 100) <= 1 && abs((int)dst_px[0] - 100) <= 2);
    char buf[128];
    snprintf(buf, sizeof(buf), "dot=%.1f fft_err=%.2e premul0=%u scale0=%u",
             dot, fft_err, premul_px[0], dst_px[0]);
    report("vdsp_vimage_smoke", ok, buf);
}

int main(void) {
    printf("=== HB-P8-ACCEL-1 probe (%s) ===\n", ABI_MODE_NAME);
    test_abi_int_size();
    test_gemm();
    test_complex_dot();
    test_lapack_lu();
    test_lapack_cholesky();
    test_lapack_svd();
    test_lapack_eig();
    test_lapack_qr();
    test_apple_blas_ext();
    test_vdsp_vimage_smoke();
    printf("SUMMARY [%s] PASS=%d FAIL=%d\n", ABI_MODE_NAME, g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
