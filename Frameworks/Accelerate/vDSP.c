/* SPDX-License-Identifier: MPL-2.0 */
/*
 * vDSP.c -- Apple vDSP vector kernels and 1D real/complex FFT APIs backed by
 * upstream OpenBLAS (BSD-3-Clause) and PocketFFT (BSD-3-Clause).
 */

#include <Accelerate/vDSP.h>
#include <Accelerate/cblas.h>
#include <pocketfft/pocketfft.h>

#include <stdlib.h>
#include <string.h>

/* ---- Vector operations & reductions ---- */

void vDSP_vadd(const float *A, vDSP_Stride IA, const float *B, vDSP_Stride IB,
               float *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++) C[i * IC] = A[i * IA] + B[i * IB];
}

void vDSP_vmul(const float *A, vDSP_Stride IA, const float *B, vDSP_Stride IB,
               float *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++) C[i * IC] = A[i * IA] * B[i * IB];
}

void vDSP_vsmul(const float *A, vDSP_Stride IA, const float *B,
                float *C, vDSP_Stride IC, vDSP_Length N) {
    float s = *B;
    for (vDSP_Length i = 0; i < N; i++) C[i * IC] = A[i * IA] * s;
}

void vDSP_vsadd(const float *A, vDSP_Stride IA, const float *B,
                float *C, vDSP_Stride IC, vDSP_Length N) {
    float s = *B;
    for (vDSP_Length i = 0; i < N; i++) C[i * IC] = A[i * IA] + s;
}

void vDSP_dotpr(const float *A, vDSP_Stride IA, const float *B, vDSP_Stride IB,
                float *C, vDSP_Length N) {
    if (N == 0) { *C = 0.0f; return; }
    *C = cblas_sdot((int)N, A, (int)IA, B, (int)IB);
}

void vDSP_meanv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N) {
    double sum = 0.0;
    if (N == 0) { *C = 0.0f; return; }
    for (vDSP_Length i = 0; i < N; i++) sum += (double)A[i * IA];
    *C = (float)(sum / (double)N);
}

void vDSP_maxv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N) {
    if (N == 0) { *C = 0.0f; return; }
    float m = A[0];
    for (vDSP_Length i = 1; i < N; i++)
        if (A[i * IA] > m) m = A[i * IA];
    *C = m;
}

void vDSP_minv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N) {
    if (N == 0) { *C = 0.0f; return; }
    float m = A[0];
    for (vDSP_Length i = 1; i < N; i++)
        if (A[i * IA] < m) m = A[i * IA];
    *C = m;
}

void vDSP_vclr(float *A, vDSP_Stride IA, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++) A[i * IA] = 0.0f;
}

void vDSP_vfill(const float *A, float *C, vDSP_Stride IC, vDSP_Length N) {
    float v = *A;
    for (vDSP_Length i = 0; i < N; i++) C[i * IC] = v;
}

/* ---- Interleaved <-> Split-complex conversion ---- */

void vDSP_ctoz(const DSPComplex *C, vDSP_Stride IC,
               const DSPSplitComplex *Z, vDSP_Stride IZ, vDSP_Length N) {
    const float *src = (const float *)C;
    for (vDSP_Length i = 0; i < N; i++) {
        Z->realp[i * IZ] = src[i * IC];
        Z->imagp[i * IZ] = src[i * IC + 1];
    }
}

void vDSP_ztoc(const DSPSplitComplex *Z, vDSP_Stride IZ,
               DSPComplex *C, vDSP_Stride IC, vDSP_Length N) {
    float *dst = (float *)C;
    for (vDSP_Length i = 0; i < N; i++) {
        dst[i * IC]     = Z->realp[i * IZ];
        dst[i * IC + 1] = Z->imagp[i * IZ];
    }
}

void vDSP_ctozD(const DSPDoubleComplex *C, vDSP_Stride IC,
                const DSPDoubleSplitComplex *Z, vDSP_Stride IZ, vDSP_Length N) {
    const double *src = (const double *)C;
    for (vDSP_Length i = 0; i < N; i++) {
        Z->realp[i * IZ] = src[i * IC];
        Z->imagp[i * IZ] = src[i * IC + 1];
    }
}

void vDSP_ztocD(const DSPDoubleSplitComplex *Z, vDSP_Stride IZ,
                DSPDoubleComplex *C, vDSP_Stride IC, vDSP_Length N) {
    double *dst = (double *)C;
    for (vDSP_Length i = 0; i < N; i++) {
        dst[i * IC]     = Z->realp[i * IZ];
        dst[i * IC + 1] = Z->imagp[i * IZ];
    }
}

/* ---- PocketFFT-backed vDSP FFTSetup / FFTSetupD ---- */

#define VDSP_MAX_LOG2N 24

struct OpaqueFFTSetup {
    vDSP_Length max_log2n;
    FFTRadix    radix;
    cfft_plan   cplans[VDSP_MAX_LOG2N + 1];
    rfft_plan   rplans[VDSP_MAX_LOG2N + 1];
};

struct OpaqueFFTSetupD {
    vDSP_Length max_log2n;
    FFTRadix    radix;
    cfft_plan   cplans[VDSP_MAX_LOG2N + 1];
    rfft_plan   rplans[VDSP_MAX_LOG2N + 1];
};

static cfft_plan get_cplan(cfft_plan *cache, vDSP_Length log2n) {
    if (log2n > VDSP_MAX_LOG2N) return NULL;
    if (!cache[log2n]) {
        cache[log2n] = make_cfft_plan((size_t)1ULL << log2n);
    }
    return cache[log2n];
}

static rfft_plan get_rplan(rfft_plan *cache, vDSP_Length log2n) {
    if (log2n > VDSP_MAX_LOG2N) return NULL;
    if (!cache[log2n]) {
        cache[log2n] = make_rfft_plan((size_t)1ULL << log2n);
    }
    return cache[log2n];
}

FFTSetup vDSP_create_fftsetup(vDSP_Length Log2n, FFTRadix Radix) {
    if (Log2n > VDSP_MAX_LOG2N) return NULL;
    struct OpaqueFFTSetup *s = (struct OpaqueFFTSetup *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->max_log2n = Log2n;
    s->radix     = Radix;
    return s;
}

void vDSP_destroy_fftsetup(FFTSetup setup) {
    if (!setup) return;
    for (vDSP_Length i = 0; i <= VDSP_MAX_LOG2N; i++) {
        if (setup->cplans[i]) destroy_cfft_plan(setup->cplans[i]);
        if (setup->rplans[i]) destroy_rfft_plan(setup->rplans[i]);
    }
    free(setup);
}

FFTSetupD vDSP_create_fftsetupD(vDSP_Length Log2n, FFTRadix Radix) {
    if (Log2n > VDSP_MAX_LOG2N) return NULL;
    struct OpaqueFFTSetupD *s = (struct OpaqueFFTSetupD *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->max_log2n = Log2n;
    s->radix     = Radix;
    return s;
}

void vDSP_destroy_fftsetupD(FFTSetupD setup) {
    if (!setup) return;
    for (vDSP_Length i = 0; i <= VDSP_MAX_LOG2N; i++) {
        if (setup->cplans[i]) destroy_cfft_plan(setup->cplans[i]);
        if (setup->rplans[i]) destroy_rfft_plan(setup->rplans[i]);
    }
    free(setup);
}

/*
 * Apple vDSP 1D complex FFT (vDSP_fft_zip / vDSP_fft_zipD):
 *   Forward: X[k] = sum_{n=0}^{N-1} x[n] * exp(-2*pi*i*n*k/N)  (scale = 1)
 *   Inverse: x[n] = sum_{k=0}^{N-1} X[k] * exp(+2*pi*i*n*k/N)  (scale = 1)
 */
void vDSP_fft_zip(FFTSetup Setup, const DSPSplitComplex *C,
                  vDSP_Stride IC, vDSP_Length Log2N, FFTDirection Direction) {
    if (!Setup || !C || !C->realp || !C->imagp || Log2N > VDSP_MAX_LOG2N) return;
    size_t N = (size_t)1ULL << Log2N;
    cfft_plan plan = get_cplan(Setup->cplans, Log2N);
    if (!plan) return;

    double *buf = (double *)malloc(2 * N * sizeof(double));
    if (!buf) return;
    for (size_t i = 0; i < N; i++) {
        buf[2 * i]     = (double)C->realp[i * (size_t)IC];
        buf[2 * i + 1] = (double)C->imagp[i * (size_t)IC];
    }

    if (Direction == kFFTDirection_Forward) {
        cfft_forward(plan, buf, 1.0);
    } else {
        cfft_backward(plan, buf, 1.0);
    }

    for (size_t i = 0; i < N; i++) {
        C->realp[i * (size_t)IC] = (float)buf[2 * i];
        C->imagp[i * (size_t)IC] = (float)buf[2 * i + 1];
    }
    free(buf);
}

void vDSP_fft_zipD(FFTSetupD Setup, const DSPDoubleSplitComplex *C,
                   vDSP_Stride IC, vDSP_Length Log2N, FFTDirection Direction) {
    if (!Setup || !C || !C->realp || !C->imagp || Log2N > VDSP_MAX_LOG2N) return;
    size_t N = (size_t)1ULL << Log2N;
    cfft_plan plan = get_cplan(Setup->cplans, Log2N);
    if (!plan) return;

    double *buf = (double *)malloc(2 * N * sizeof(double));
    if (!buf) return;
    for (size_t i = 0; i < N; i++) {
        buf[2 * i]     = C->realp[i * (size_t)IC];
        buf[2 * i + 1] = C->imagp[i * (size_t)IC];
    }

    if (Direction == kFFTDirection_Forward) {
        cfft_forward(plan, buf, 1.0);
    } else {
        cfft_backward(plan, buf, 1.0);
    }

    for (size_t i = 0; i < N; i++) {
        C->realp[i * (size_t)IC] = buf[2 * i];
        C->imagp[i * (size_t)IC] = buf[2 * i + 1];
    }
    free(buf);
}

/*
 * Apple vDSP 1D real-to-complex split FFT (vDSP_fft_zrop / vDSP_fft_zrip):
 *   Input real signal x[0..N-1] is packed into N/2 split-complex elements:
 *     realp[j] = x[2*j], imagp[j] = x[2*j + 1]
 *   Forward (scale = 2.0 per Apple vDSP specification):
 *     realp[0] = 2 * DC, imagp[0] = 2 * Nyquist
 *     realp[k] = 2 * Re(X[k]), imagp[k] = 2 * Im(X[k])  for 1 <= k < N/2
 *   Inverse (scale = 1.0 per Apple vDSP specification):
 *     Takes packed spectrum and produces N/2 split-complex even/odd samples
 *     such that Forward followed by Inverse scales the original signal by 2*N.
 */
void vDSP_fft_zrop(FFTSetup Setup,
                   const DSPSplitComplex *A, vDSP_Stride IA,
                   const DSPSplitComplex *C, vDSP_Stride IC,
                   vDSP_Length Log2N, FFTDirection Direction) {
    if (!Setup || !A || !C || !A->realp || !A->imagp || !C->realp || !C->imagp) return;
    if (Log2N < 1 || Log2N > VDSP_MAX_LOG2N) return;
    size_t N = (size_t)1ULL << Log2N;
    size_t half = N / 2;
    rfft_plan plan = get_rplan(Setup->rplans, Log2N);
    if (!plan) return;

    double *buf = (double *)malloc(N * sizeof(double));
    if (!buf) return;

    if (Direction == kFFTDirection_Forward) {
        for (size_t j = 0; j < half; j++) {
            buf[2 * j]     = (double)A->realp[j * (size_t)IA];
            buf[2 * j + 1] = (double)A->imagp[j * (size_t)IA];
        }
        rfft_forward(plan, buf, 2.0);
        C->realp[0] = (float)buf[0];
        C->imagp[0] = (float)buf[N - 1];
        for (size_t k = 1; k < half; k++) {
            C->realp[k * (size_t)IC] = (float)buf[2 * k - 1];
            C->imagp[k * (size_t)IC] = (float)buf[2 * k];
        }
    } else {
        buf[0]     = (double)A->realp[0];
        buf[N - 1] = (double)A->imagp[0];
        for (size_t k = 1; k < half; k++) {
            buf[2 * k - 1] = (double)A->realp[k * (size_t)IA];
            buf[2 * k]     = (double)A->imagp[k * (size_t)IA];
        }
        rfft_backward(plan, buf, 1.0);
        for (size_t j = 0; j < half; j++) {
            C->realp[j * (size_t)IC] = (float)buf[2 * j];
            C->imagp[j * (size_t)IC] = (float)buf[2 * j + 1];
        }
    }
    free(buf);
}

void vDSP_fft_zrip(FFTSetup Setup, const DSPSplitComplex *C,
                   vDSP_Stride IC, vDSP_Length Log2N, FFTDirection Direction) {
    vDSP_fft_zrop(Setup, C, IC, C, IC, Log2N, Direction);
}

void vDSP_fft_zropD(FFTSetupD Setup,
                    const DSPDoubleSplitComplex *A, vDSP_Stride IA,
                    const DSPDoubleSplitComplex *C, vDSP_Stride IC,
                    vDSP_Length Log2N, FFTDirection Direction) {
    if (!Setup || !A || !C || !A->realp || !A->imagp || !C->realp || !C->imagp) return;
    if (Log2N < 1 || Log2N > VDSP_MAX_LOG2N) return;
    size_t N = (size_t)1ULL << Log2N;
    size_t half = N / 2;
    rfft_plan plan = get_rplan(Setup->rplans, Log2N);
    if (!plan) return;

    double *buf = (double *)malloc(N * sizeof(double));
    if (!buf) return;

    if (Direction == kFFTDirection_Forward) {
        for (size_t j = 0; j < half; j++) {
            buf[2 * j]     = A->realp[j * (size_t)IA];
            buf[2 * j + 1] = A->imagp[j * (size_t)IA];
        }
        rfft_forward(plan, buf, 2.0);
        C->realp[0] = buf[0];
        C->imagp[0] = buf[N - 1];
        for (size_t k = 1; k < half; k++) {
            C->realp[k * (size_t)IC] = buf[2 * k - 1];
            C->imagp[k * (size_t)IC] = buf[2 * k];
        }
    } else {
        buf[0]     = A->realp[0];
        buf[N - 1] = A->imagp[0];
        for (size_t k = 1; k < half; k++) {
            buf[2 * k - 1] = A->realp[k * (size_t)IA];
            buf[2 * k]     = A->imagp[k * (size_t)IA];
        }
        rfft_backward(plan, buf, 1.0);
        for (size_t j = 0; j < half; j++) {
            C->realp[j * (size_t)IC] = buf[2 * j];
            C->imagp[j * (size_t)IC] = buf[2 * j + 1];
        }
    }
    free(buf);
}

void vDSP_fft_zripD(FFTSetupD Setup, const DSPDoubleSplitComplex *C,
                    vDSP_Stride IC, vDSP_Length Log2N, FFTDirection Direction) {
    vDSP_fft_zropD(Setup, C, IC, C, IC, Log2N, Direction);
}
