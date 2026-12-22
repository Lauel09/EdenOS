/* SPDX-License-Identifier: MPL-2.0 */
/*
 * libvDSP/vDSP.c -- Apple vDSP vector, complex, biquad, convolution, windowing,
 * and thread-safe zero-malloc FFT/DFT APIs backed by OpenBLAS and PocketFFT.
 */

#include <vecLib/vDSP.h>
#include <vecLib/cblas.h>
#include <pocketfft/pocketfft.h>

#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ============================================================================
 * Thread-local reusable scratch buffer (zero malloc/free on FFT/DFT hot path)
 * ============================================================================ */

#define VDSP_STACK_SCRATCH_DOUBLES 4096

typedef struct {
    double *ptr;
    size_t  cap;
} vdsp_tls_scratch_t;

static pthread_key_t  g_scratch_key;
static pthread_once_t g_scratch_once = PTHREAD_ONCE_INIT;

static void vdsp_scratch_dtor(void *p) {
    vdsp_tls_scratch_t *s = (vdsp_tls_scratch_t *)p;
    if (s) {
        free(s->ptr);
        free(s);
    }
}

static void vdsp_scratch_init(void) {
    pthread_key_create(&g_scratch_key, vdsp_scratch_dtor);
}

static double *vdsp_get_tls_scratch(size_t count) {
    pthread_once(&g_scratch_once, vdsp_scratch_init);
    vdsp_tls_scratch_t *s = (vdsp_tls_scratch_t *)pthread_getspecific(g_scratch_key);
    if (!s) {
        s = (vdsp_tls_scratch_t *)calloc(1, sizeof(*s));
        if (!s) return NULL;
        pthread_setspecific(g_scratch_key, s);
    }
    if (s->cap < count) {
        size_t new_cap = count < 8192 ? 8192 : count;
        double *np = (double *)realloc(s->ptr, new_cap * sizeof(double));
        if (!np) return NULL;
        s->ptr = np;
        s->cap = new_cap;
    }
    return s->ptr;
}

/* ============================================================================
 * Single-precision vector arithmetic & reductions
 * ============================================================================ */

void vDSP_vadd(const float *A, vDSP_Stride IA, const float *B, vDSP_Stride IB,
               float *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++)
        C[(vDSP_Stride)i * IC] = A[(vDSP_Stride)i * IA] + B[(vDSP_Stride)i * IB];
}

void vDSP_vsub(const float *B, vDSP_Stride IB, const float *A, vDSP_Stride IA,
               float *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++)
        C[(vDSP_Stride)i * IC] = A[(vDSP_Stride)i * IA] - B[(vDSP_Stride)i * IB];
}

void vDSP_vmul(const float *A, vDSP_Stride IA, const float *B, vDSP_Stride IB,
               float *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++)
        C[(vDSP_Stride)i * IC] = A[(vDSP_Stride)i * IA] * B[(vDSP_Stride)i * IB];
}

void vDSP_vdiv(const float *B, vDSP_Stride IB, const float *A, vDSP_Stride IA,
               float *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++)
        C[(vDSP_Stride)i * IC] = A[(vDSP_Stride)i * IA] / B[(vDSP_Stride)i * IB];
}

void vDSP_vsmul(const float *A, vDSP_Stride IA, const float *B,
                float *C, vDSP_Stride IC, vDSP_Length N) {
    float s = *B;
    for (vDSP_Length i = 0; i < N; i++)
        C[(vDSP_Stride)i * IC] = A[(vDSP_Stride)i * IA] * s;
}

void vDSP_vsdiv(const float *A, vDSP_Stride IA, const float *B,
                float *C, vDSP_Stride IC, vDSP_Length N) {
    float s = *B;
    for (vDSP_Length i = 0; i < N; i++)
        C[(vDSP_Stride)i * IC] = A[(vDSP_Stride)i * IA] / s;
}

void vDSP_vsadd(const float *A, vDSP_Stride IA, const float *B,
                float *C, vDSP_Stride IC, vDSP_Length N) {
    float s = *B;
    for (vDSP_Length i = 0; i < N; i++)
        C[(vDSP_Stride)i * IC] = A[(vDSP_Stride)i * IA] + s;
}

void vDSP_vsma(const float *A, vDSP_Stride IA, const float *B,
               const float *C, vDSP_Stride IC,
               float *D, vDSP_Stride ID, vDSP_Length N) {
    if (N == 0) return;
    float s = *B;
    for (vDSP_Length i = 0; i < N; i++)
        D[(vDSP_Stride)i * ID] = A[(vDSP_Stride)i * IA] * s + C[(vDSP_Stride)i * IC];
}

void vDSP_vsmsa(const float *A, vDSP_Stride IA, const float *B, const float *C,
                float *D, vDSP_Stride ID, vDSP_Length N) {
    if (N == 0) return;
    float b = *B;
    float c = *C;
    for (vDSP_Length i = 0; i < N; i++)
        D[(vDSP_Stride)i * ID] = A[(vDSP_Stride)i * IA] * b + c;
}

void vDSP_vabs(const float *A, vDSP_Stride IA,
               float *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++)
        C[(vDSP_Stride)i * IC] = fabsf(A[(vDSP_Stride)i * IA]);
}

void vDSP_vsq(const float *A, vDSP_Stride IA,
              float *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++) {
        float v = A[(vDSP_Stride)i * IA];
        C[(vDSP_Stride)i * IC] = v * v;
    }
}

void vDSP_vclip(const float *A, vDSP_Stride IA,
                const float *B, const float *C,
                float *D, vDSP_Stride ID, vDSP_Length N) {
    float lo = *B;
    float hi = *C;
    for (vDSP_Length i = 0; i < N; i++) {
        float v = A[(vDSP_Stride)i * IA];
        if (v < lo) v = lo;
        else if (v > hi) v = hi;
        D[(vDSP_Stride)i * ID] = v;
    }
}

void vDSP_dotpr(const float *A, vDSP_Stride IA, const float *B, vDSP_Stride IB,
                float *C, vDSP_Length N) {
    if (N == 0) { *C = 0.0f; return; }
    if (IA > 0 && IB > 0) {
        *C = cblas_sdot((int)N, A, (int)IA, B, (int)IB);
        return;
    }
    double sum = 0.0;
    for (vDSP_Length i = 0; i < N; i++)
        sum += (double)A[(vDSP_Stride)i * IA] * (double)B[(vDSP_Stride)i * IB];
    *C = (float)sum;
}

void vDSP_meanv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N) {
    double sum = 0.0;
    if (N == 0) { *C = 0.0f; return; }
    for (vDSP_Length i = 0; i < N; i++) sum += (double)A[(vDSP_Stride)i * IA];
    *C = (float)(sum / (double)N);
}

void vDSP_measqv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N) {
    if (N == 0) { *C = NAN; return; }
    double sum = 0.0;
    for (vDSP_Length i = 0; i < N; i++) {
        double v = (double)A[(vDSP_Stride)i * IA];
        sum += v * v;
    }
    *C = (float)(sum / (double)N);
}

void vDSP_maxv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N) {
    if (N == 0) { *C = 0.0f; return; }
    float m = A[0];
    for (vDSP_Length i = 1; i < N; i++) {
        float v = A[(vDSP_Stride)i * IA];
        if (v > m) m = v;
    }
    *C = m;
}

void vDSP_minv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N) {
    if (N == 0) { *C = 0.0f; return; }
    float m = A[0];
    for (vDSP_Length i = 1; i < N; i++) {
        float v = A[(vDSP_Stride)i * IA];
        if (v < m) m = v;
    }
    *C = m;
}

void vDSP_maxmgv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N) {
    if (N == 0) { *C = 0.0f; return; }
    float m = fabsf(A[0]);
    for (vDSP_Length i = 1; i < N; i++) {
        float v = fabsf(A[(vDSP_Stride)i * IA]);
        if (v > m) m = v;
    }
    *C = m;
}

void vDSP_sve(const float *A, vDSP_Stride IA, float *C, vDSP_Length N) {
    double sum = 0.0;
    for (vDSP_Length i = 0; i < N; i++) sum += (double)A[(vDSP_Stride)i * IA];
    *C = (float)sum;
}

void vDSP_svesq(const float *A, vDSP_Stride IA, float *C, vDSP_Length N) {
    double sum = 0.0;
    for (vDSP_Length i = 0; i < N; i++) {
        double v = (double)A[(vDSP_Stride)i * IA];
        sum += v * v;
    }
    *C = (float)sum;
}

void vDSP_rmsqv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N) {
    if (N == 0) { *C = 0.0f; return; }
    double sum = 0.0;
    for (vDSP_Length i = 0; i < N; i++) {
        double v = (double)A[(vDSP_Stride)i * IA];
        sum += v * v;
    }
    *C = (float)sqrt(sum / (double)N);
}

void vDSP_vclr(float *A, vDSP_Stride IA, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++) A[(vDSP_Stride)i * IA] = 0.0f;
}

void vDSP_vfill(const float *A, float *C, vDSP_Stride IC, vDSP_Length N) {
    float v = *A;
    for (vDSP_Length i = 0; i < N; i++) C[(vDSP_Stride)i * IC] = v;
}

void vDSP_vdbcon(const float *A, vDSP_Stride IA, const float *B,
                 float *C, vDSP_Stride IC, vDSP_Length N, unsigned int F) {
    double alpha = (F == 0) ? 10.0 : 20.0;
    double ref = (double)(*B);
    for (vDSP_Length i = 0; i < N; i++) {
        double v = (double)A[(vDSP_Stride)i * IA];
        C[(vDSP_Stride)i * IC] = (float)(alpha * log10(v / ref));
    }
}

void vDSP_vflt32(const int *A, vDSP_Stride IA, float *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++)
        C[(vDSP_Stride)i * IC] = (float)A[(vDSP_Stride)i * IA];
}

void vDSP_vfix32(const float *A, vDSP_Stride IA, int *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++)
        C[(vDSP_Stride)i * IC] = (int)truncf(A[(vDSP_Stride)i * IA]);
}

/* ============================================================================
 * Double-precision vector arithmetic & reductions
 * ============================================================================ */

void vDSP_vaddD(const double *A, vDSP_Stride IA, const double *B, vDSP_Stride IB,
                double *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++)
        C[(vDSP_Stride)i * IC] = A[(vDSP_Stride)i * IA] + B[(vDSP_Stride)i * IB];
}

void vDSP_vsubD(const double *B, vDSP_Stride IB, const double *A, vDSP_Stride IA,
                double *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++)
        C[(vDSP_Stride)i * IC] = A[(vDSP_Stride)i * IA] - B[(vDSP_Stride)i * IB];
}

void vDSP_vmulD(const double *A, vDSP_Stride IA, const double *B, vDSP_Stride IB,
                double *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++)
        C[(vDSP_Stride)i * IC] = A[(vDSP_Stride)i * IA] * B[(vDSP_Stride)i * IB];
}

void vDSP_vdivD(const double *B, vDSP_Stride IB, const double *A, vDSP_Stride IA,
                double *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++)
        C[(vDSP_Stride)i * IC] = A[(vDSP_Stride)i * IA] / B[(vDSP_Stride)i * IB];
}

void vDSP_vsmulD(const double *A, vDSP_Stride IA, const double *B,
                 double *C, vDSP_Stride IC, vDSP_Length N) {
    double s = *B;
    for (vDSP_Length i = 0; i < N; i++)
        C[(vDSP_Stride)i * IC] = A[(vDSP_Stride)i * IA] * s;
}

void vDSP_vsdivD(const double *A, vDSP_Stride IA, const double *B,
                 double *C, vDSP_Stride IC, vDSP_Length N) {
    double s = *B;
    for (vDSP_Length i = 0; i < N; i++)
        C[(vDSP_Stride)i * IC] = A[(vDSP_Stride)i * IA] / s;
}

void vDSP_vsaddD(const double *A, vDSP_Stride IA, const double *B,
                 double *C, vDSP_Stride IC, vDSP_Length N) {
    double s = *B;
    for (vDSP_Length i = 0; i < N; i++)
        C[(vDSP_Stride)i * IC] = A[(vDSP_Stride)i * IA] + s;
}

void vDSP_vsmaD(const double *A, vDSP_Stride IA, const double *B,
                const double *C, vDSP_Stride IC,
                double *D, vDSP_Stride ID, vDSP_Length N) {
    if (N == 0) return;
    double s = *B;
    for (vDSP_Length i = 0; i < N; i++)
        D[(vDSP_Stride)i * ID] = A[(vDSP_Stride)i * IA] * s + C[(vDSP_Stride)i * IC];
}

void vDSP_vsmsaD(const double *A, vDSP_Stride IA, const double *B, const double *C,
                 double *D, vDSP_Stride ID, vDSP_Length N) {
    if (N == 0) return;
    double b = *B;
    double c = *C;
    for (vDSP_Length i = 0; i < N; i++)
        D[(vDSP_Stride)i * ID] = A[(vDSP_Stride)i * IA] * b + c;
}

void vDSP_vabsD(const double *A, vDSP_Stride IA,
                double *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++)
        C[(vDSP_Stride)i * IC] = fabs(A[(vDSP_Stride)i * IA]);
}

void vDSP_vsqD(const double *A, vDSP_Stride IA,
               double *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++) {
        double v = A[(vDSP_Stride)i * IA];
        C[(vDSP_Stride)i * IC] = v * v;
    }
}

void vDSP_vclipD(const double *A, vDSP_Stride IA,
                 const double *B, const double *C,
                 double *D, vDSP_Stride ID, vDSP_Length N) {
    double lo = *B;
    double hi = *C;
    for (vDSP_Length i = 0; i < N; i++) {
        double v = A[(vDSP_Stride)i * IA];
        if (v < lo) v = lo;
        else if (v > hi) v = hi;
        D[(vDSP_Stride)i * ID] = v;
    }
}

void vDSP_dotprD(const double *A, vDSP_Stride IA, const double *B, vDSP_Stride IB,
                 double *C, vDSP_Length N) {
    if (N == 0) { *C = 0.0; return; }
    if (IA > 0 && IB > 0) {
        *C = cblas_ddot((int)N, A, (int)IA, B, (int)IB);
        return;
    }
    double sum = 0.0;
    for (vDSP_Length i = 0; i < N; i++)
        sum += A[(vDSP_Stride)i * IA] * B[(vDSP_Stride)i * IB];
    *C = sum;
}

void vDSP_meanvD(const double *A, vDSP_Stride IA, double *C, vDSP_Length N) {
    double sum = 0.0;
    if (N == 0) { *C = 0.0; return; }
    for (vDSP_Length i = 0; i < N; i++) sum += A[(vDSP_Stride)i * IA];
    *C = sum / (double)N;
}

void vDSP_measqvD(const double *A, vDSP_Stride IA, double *C, vDSP_Length N) {
    if (N == 0) { *C = (double)NAN; return; }
    double sum = 0.0;
    for (vDSP_Length i = 0; i < N; i++) {
        double v = A[(vDSP_Stride)i * IA];
        sum += v * v;
    }
    *C = sum / (double)N;
}

void vDSP_maxvD(const double *A, vDSP_Stride IA, double *C, vDSP_Length N) {
    if (N == 0) { *C = 0.0; return; }
    double m = A[0];
    for (vDSP_Length i = 1; i < N; i++) {
        double v = A[(vDSP_Stride)i * IA];
        if (v > m) m = v;
    }
    *C = m;
}

void vDSP_minvD(const double *A, vDSP_Stride IA, double *C, vDSP_Length N) {
    if (N == 0) { *C = 0.0; return; }
    double m = A[0];
    for (vDSP_Length i = 1; i < N; i++) {
        double v = A[(vDSP_Stride)i * IA];
        if (v < m) m = v;
    }
    *C = m;
}

void vDSP_maxmgvD(const double *A, vDSP_Stride IA, double *C, vDSP_Length N) {
    if (N == 0) { *C = 0.0; return; }
    double m = fabs(A[0]);
    for (vDSP_Length i = 1; i < N; i++) {
        double v = fabs(A[(vDSP_Stride)i * IA]);
        if (v > m) m = v;
    }
    *C = m;
}

void vDSP_sveD(const double *A, vDSP_Stride IA, double *C, vDSP_Length N) {
    double sum = 0.0;
    for (vDSP_Length i = 0; i < N; i++) sum += A[(vDSP_Stride)i * IA];
    *C = sum;
}

void vDSP_svesqD(const double *A, vDSP_Stride IA, double *C, vDSP_Length N) {
    double sum = 0.0;
    for (vDSP_Length i = 0; i < N; i++) {
        double v = A[(vDSP_Stride)i * IA];
        sum += v * v;
    }
    *C = sum;
}

void vDSP_rmsqvD(const double *A, vDSP_Stride IA, double *C, vDSP_Length N) {
    if (N == 0) { *C = 0.0; return; }
    double sum = 0.0;
    for (vDSP_Length i = 0; i < N; i++) {
        double v = A[(vDSP_Stride)i * IA];
        sum += v * v;
    }
    *C = sqrt(sum / (double)N);
}

void vDSP_vclrD(double *A, vDSP_Stride IA, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++) A[(vDSP_Stride)i * IA] = 0.0;
}

void vDSP_vfillD(const double *A, double *C, vDSP_Stride IC, vDSP_Length N) {
    double v = *A;
    for (vDSP_Length i = 0; i < N; i++) C[(vDSP_Stride)i * IC] = v;
}

void vDSP_vdbconD(const double *A, vDSP_Stride IA, const double *B,
                  double *C, vDSP_Stride IC, vDSP_Length N, unsigned int F) {
    double alpha = (F == 0) ? 10.0 : 20.0;
    double ref = *B;
    for (vDSP_Length i = 0; i < N; i++) {
        double v = A[(vDSP_Stride)i * IA];
        C[(vDSP_Stride)i * IC] = alpha * log10(v / ref);
    }
}

void vDSP_vflt32D(const int *A, vDSP_Stride IA, double *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++)
        C[(vDSP_Stride)i * IC] = (double)A[(vDSP_Stride)i * IA];
}

void vDSP_vfix32D(const double *A, vDSP_Stride IA, int *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++)
        C[(vDSP_Stride)i * IC] = (int)trunc(A[(vDSP_Stride)i * IA]);
}

/* ============================================================================
 * Split-complex vector ops
 * ============================================================================ */

void vDSP_zvmul(const DSPSplitComplex *A, vDSP_Stride IA,
                const DSPSplitComplex *B, vDSP_Stride IB,
                const DSPSplitComplex *C, vDSP_Stride IC,
                vDSP_Length N, int Conjugate) {
    for (vDSP_Length i = 0; i < N; i++) {
        float ar = A->realp[(vDSP_Stride)i * IA];
        float ai = A->imagp[(vDSP_Stride)i * IA];
        float br = B->realp[(vDSP_Stride)i * IB];
        float bi = B->imagp[(vDSP_Stride)i * IB];
        if (Conjugate < 0) ai = -ai;
        C->realp[(vDSP_Stride)i * IC] = ar * br - ai * bi;
        C->imagp[(vDSP_Stride)i * IC] = ar * bi + ai * br;
    }
}

void vDSP_zvabs(const DSPSplitComplex *A, vDSP_Stride IA,
                float *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++) {
        float ar = A->realp[(vDSP_Stride)i * IA];
        float ai = A->imagp[(vDSP_Stride)i * IA];
        C[(vDSP_Stride)i * IC] = hypotf(ar, ai);
    }
}

void vDSP_zvmags(const DSPSplitComplex *A, vDSP_Stride IA,
                 float *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++) {
        float ar = A->realp[(vDSP_Stride)i * IA];
        float ai = A->imagp[(vDSP_Stride)i * IA];
        C[(vDSP_Stride)i * IC] = ar * ar + ai * ai;
    }
}

void vDSP_zvmulD(const DSPDoubleSplitComplex *A, vDSP_Stride IA,
                 const DSPDoubleSplitComplex *B, vDSP_Stride IB,
                 const DSPDoubleSplitComplex *C, vDSP_Stride IC,
                 vDSP_Length N, int Conjugate) {
    for (vDSP_Length i = 0; i < N; i++) {
        double ar = A->realp[(vDSP_Stride)i * IA];
        double ai = A->imagp[(vDSP_Stride)i * IA];
        double br = B->realp[(vDSP_Stride)i * IB];
        double bi = B->imagp[(vDSP_Stride)i * IB];
        if (Conjugate < 0) ai = -ai;
        C->realp[(vDSP_Stride)i * IC] = ar * br - ai * bi;
        C->imagp[(vDSP_Stride)i * IC] = ar * bi + ai * br;
    }
}

void vDSP_zvabsD(const DSPDoubleSplitComplex *A, vDSP_Stride IA,
                 double *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++) {
        double ar = A->realp[(vDSP_Stride)i * IA];
        double ai = A->imagp[(vDSP_Stride)i * IA];
        C[(vDSP_Stride)i * IC] = hypot(ar, ai);
    }
}

void vDSP_zvmagsD(const DSPDoubleSplitComplex *A, vDSP_Stride IA,
                  double *C, vDSP_Stride IC, vDSP_Length N) {
    for (vDSP_Length i = 0; i < N; i++) {
        double ar = A->realp[(vDSP_Stride)i * IA];
        double ai = A->imagp[(vDSP_Stride)i * IA];
        C[(vDSP_Stride)i * IC] = ar * ar + ai * ai;
    }
}

/* ============================================================================
 * Interleaved <-> Split-complex conversion
 * ============================================================================ */

void vDSP_ctoz(const DSPComplex *C, vDSP_Stride IC,
               const DSPSplitComplex *Z, vDSP_Stride IZ, vDSP_Length N) {
    const float *src = (const float *)C;
    for (vDSP_Length i = 0; i < N; i++) {
        Z->realp[(vDSP_Stride)i * IZ] = src[(vDSP_Stride)i * IC];
        Z->imagp[(vDSP_Stride)i * IZ] = src[(vDSP_Stride)i * IC + 1];
    }
}

void vDSP_ztoc(const DSPSplitComplex *Z, vDSP_Stride IZ,
               DSPComplex *C, vDSP_Stride IC, vDSP_Length N) {
    float *dst = (float *)C;
    for (vDSP_Length i = 0; i < N; i++) {
        dst[(vDSP_Stride)i * IC]     = Z->realp[(vDSP_Stride)i * IZ];
        dst[(vDSP_Stride)i * IC + 1] = Z->imagp[(vDSP_Stride)i * IZ];
    }
}

void vDSP_ctozD(const DSPDoubleComplex *C, vDSP_Stride IC,
                const DSPDoubleSplitComplex *Z, vDSP_Stride IZ, vDSP_Length N) {
    const double *src = (const double *)C;
    for (vDSP_Length i = 0; i < N; i++) {
        Z->realp[(vDSP_Stride)i * IZ] = src[(vDSP_Stride)i * IC];
        Z->imagp[(vDSP_Stride)i * IZ] = src[(vDSP_Stride)i * IC + 1];
    }
}

void vDSP_ztocD(const DSPDoubleSplitComplex *Z, vDSP_Stride IZ,
                DSPDoubleComplex *C, vDSP_Stride IC, vDSP_Length N) {
    double *dst = (double *)C;
    for (vDSP_Length i = 0; i < N; i++) {
        dst[(vDSP_Stride)i * IC]     = Z->realp[(vDSP_Stride)i * IZ];
        dst[(vDSP_Stride)i * IC + 1] = Z->imagp[(vDSP_Stride)i * IZ];
    }
}

/* ============================================================================
 * Thread-safe, zero-malloc-hot-path PocketFFT-backed FFTSetup / FFTSetupD
 * ============================================================================ */

#define VDSP_MAX_LOG2N 24

struct OpaqueFFTSetup {
    vDSP_Length      max_log2n;
    FFTRadix         radix;
    pthread_mutex_t  lock;
    _Atomic(cfft_plan) cplans[VDSP_MAX_LOG2N + 1];
    _Atomic(rfft_plan) rplans[VDSP_MAX_LOG2N + 1];
};

struct OpaqueFFTSetupD {
    vDSP_Length      max_log2n;
    FFTRadix         radix;
    pthread_mutex_t  lock;
    _Atomic(cfft_plan) cplans[VDSP_MAX_LOG2N + 1];
    _Atomic(rfft_plan) rplans[VDSP_MAX_LOG2N + 1];
};

static cfft_plan get_cplan_safe(pthread_mutex_t *lock, _Atomic(cfft_plan) *cache, vDSP_Length log2n) {
    if (log2n > VDSP_MAX_LOG2N) return NULL;
    cfft_plan p = atomic_load_explicit(&cache[log2n], memory_order_acquire);
    if (p) return p;
    pthread_mutex_lock(lock);
    p = atomic_load_explicit(&cache[log2n], memory_order_relaxed);
    if (!p) {
        p = make_cfft_plan((size_t)1ULL << log2n);
        atomic_store_explicit(&cache[log2n], p, memory_order_release);
    }
    pthread_mutex_unlock(lock);
    return p;
}

static rfft_plan get_rplan_safe(pthread_mutex_t *lock, _Atomic(rfft_plan) *cache, vDSP_Length log2n) {
    if (log2n > VDSP_MAX_LOG2N) return NULL;
    rfft_plan p = atomic_load_explicit(&cache[log2n], memory_order_acquire);
    if (p) return p;
    pthread_mutex_lock(lock);
    p = atomic_load_explicit(&cache[log2n], memory_order_relaxed);
    if (!p) {
        p = make_rfft_plan((size_t)1ULL << log2n);
        atomic_store_explicit(&cache[log2n], p, memory_order_release);
    }
    pthread_mutex_unlock(lock);
    return p;
}

FFTSetup vDSP_create_fftsetup(vDSP_Length Log2n, FFTRadix Radix) {
    if (Log2n > VDSP_MAX_LOG2N) return NULL;
    struct OpaqueFFTSetup *s = (struct OpaqueFFTSetup *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->max_log2n = Log2n;
    s->radix     = Radix;
    pthread_mutex_init(&s->lock, NULL);
    /* Pre-create plans up to min(Log2n, 16) so common hot paths are lock-free */
    vDSP_Length pre = Log2n <= 16 ? Log2n : 16;
    for (vDSP_Length i = 1; i <= pre; i++) {
        atomic_store_explicit(&s->cplans[i], make_cfft_plan((size_t)1ULL << i), memory_order_relaxed);
        atomic_store_explicit(&s->rplans[i], make_rfft_plan((size_t)1ULL << i), memory_order_relaxed);
    }
    return s;
}

void vDSP_destroy_fftsetup(FFTSetup setup) {
    if (!setup) return;
    for (vDSP_Length i = 0; i <= VDSP_MAX_LOG2N; i++) {
        cfft_plan cp = atomic_load_explicit(&setup->cplans[i], memory_order_relaxed);
        rfft_plan rp = atomic_load_explicit(&setup->rplans[i], memory_order_relaxed);
        if (cp) destroy_cfft_plan(cp);
        if (rp) destroy_rfft_plan(rp);
    }
    pthread_mutex_destroy(&setup->lock);
    free(setup);
}

FFTSetupD vDSP_create_fftsetupD(vDSP_Length Log2n, FFTRadix Radix) {
    if (Log2n > VDSP_MAX_LOG2N) return NULL;
    struct OpaqueFFTSetupD *s = (struct OpaqueFFTSetupD *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->max_log2n = Log2n;
    s->radix     = Radix;
    pthread_mutex_init(&s->lock, NULL);
    vDSP_Length pre = Log2n <= 16 ? Log2n : 16;
    for (vDSP_Length i = 1; i <= pre; i++) {
        atomic_store_explicit(&s->cplans[i], make_cfft_plan((size_t)1ULL << i), memory_order_relaxed);
        atomic_store_explicit(&s->rplans[i], make_rfft_plan((size_t)1ULL << i), memory_order_relaxed);
    }
    return s;
}

void vDSP_destroy_fftsetupD(FFTSetupD setup) {
    if (!setup) return;
    for (vDSP_Length i = 0; i <= VDSP_MAX_LOG2N; i++) {
        cfft_plan cp = atomic_load_explicit(&setup->cplans[i], memory_order_relaxed);
        rfft_plan rp = atomic_load_explicit(&setup->rplans[i], memory_order_relaxed);
        if (cp) destroy_cfft_plan(cp);
        if (rp) destroy_rfft_plan(rp);
    }
    pthread_mutex_destroy(&setup->lock);
    free(setup);
}

void vDSP_fft_zip(FFTSetup Setup, const DSPSplitComplex *C,
                  vDSP_Stride IC, vDSP_Length Log2N, FFTDirection Direction) {
    if (!Setup || !C || !C->realp || !C->imagp || Log2N > VDSP_MAX_LOG2N) return;
    size_t N = (size_t)1ULL << Log2N;
    cfft_plan plan = get_cplan_safe(&Setup->lock, Setup->cplans, Log2N);
    if (!plan) return;

    double stack_buf[VDSP_STACK_SCRATCH_DOUBLES];
    double *buf = (2 * N <= VDSP_STACK_SCRATCH_DOUBLES) ? stack_buf : vdsp_get_tls_scratch(2 * N);
    if (!buf) return;

    for (size_t i = 0; i < N; i++) {
        buf[2 * i]     = (double)C->realp[(vDSP_Stride)i * IC];
        buf[2 * i + 1] = (double)C->imagp[(vDSP_Stride)i * IC];
    }

    if (Direction == kFFTDirection_Forward) {
        cfft_forward(plan, buf, 1.0);
    } else {
        cfft_backward(plan, buf, 1.0);
    }

    for (size_t i = 0; i < N; i++) {
        C->realp[(vDSP_Stride)i * IC] = (float)buf[2 * i];
        C->imagp[(vDSP_Stride)i * IC] = (float)buf[2 * i + 1];
    }
}

void vDSP_fft_zipD(FFTSetupD Setup, const DSPDoubleSplitComplex *C,
                   vDSP_Stride IC, vDSP_Length Log2N, FFTDirection Direction) {
    if (!Setup || !C || !C->realp || !C->imagp || Log2N > VDSP_MAX_LOG2N) return;
    size_t N = (size_t)1ULL << Log2N;
    cfft_plan plan = get_cplan_safe(&Setup->lock, Setup->cplans, Log2N);
    if (!plan) return;

    double stack_buf[VDSP_STACK_SCRATCH_DOUBLES];
    double *buf = (2 * N <= VDSP_STACK_SCRATCH_DOUBLES) ? stack_buf : vdsp_get_tls_scratch(2 * N);
    if (!buf) return;

    for (size_t i = 0; i < N; i++) {
        buf[2 * i]     = C->realp[(vDSP_Stride)i * IC];
        buf[2 * i + 1] = C->imagp[(vDSP_Stride)i * IC];
    }

    if (Direction == kFFTDirection_Forward) {
        cfft_forward(plan, buf, 1.0);
    } else {
        cfft_backward(plan, buf, 1.0);
    }

    for (size_t i = 0; i < N; i++) {
        C->realp[(vDSP_Stride)i * IC] = buf[2 * i];
        C->imagp[(vDSP_Stride)i * IC] = buf[2 * i + 1];
    }
}

void vDSP_fft_zrop(FFTSetup Setup,
                   const DSPSplitComplex *A, vDSP_Stride IA,
                   const DSPSplitComplex *C, vDSP_Stride IC,
                   vDSP_Length Log2N, FFTDirection Direction) {
    if (!Setup || !A || !C || !A->realp || !A->imagp || !C->realp || !C->imagp) return;
    if (Log2N < 1 || Log2N > VDSP_MAX_LOG2N) return;
    size_t N = (size_t)1ULL << Log2N;
    size_t half = N / 2;
    rfft_plan plan = get_rplan_safe(&Setup->lock, Setup->rplans, Log2N);
    if (!plan) return;

    double stack_buf[VDSP_STACK_SCRATCH_DOUBLES];
    double *buf = (N <= VDSP_STACK_SCRATCH_DOUBLES) ? stack_buf : vdsp_get_tls_scratch(N);
    if (!buf) return;

    if (Direction == kFFTDirection_Forward) {
        for (size_t j = 0; j < half; j++) {
            buf[2 * j]     = (double)A->realp[(vDSP_Stride)j * IA];
            buf[2 * j + 1] = (double)A->imagp[(vDSP_Stride)j * IA];
        }
        rfft_forward(plan, buf, 2.0);
        C->realp[0] = (float)buf[0];
        C->imagp[0] = (float)buf[N - 1];
        for (size_t k = 1; k < half; k++) {
            C->realp[(vDSP_Stride)k * IC] = (float)buf[2 * k - 1];
            C->imagp[(vDSP_Stride)k * IC] = (float)buf[2 * k];
        }
    } else {
        buf[0]     = (double)A->realp[0];
        buf[N - 1] = (double)A->imagp[0];
        for (size_t k = 1; k < half; k++) {
            buf[2 * k - 1] = (double)A->realp[(vDSP_Stride)k * IA];
            buf[2 * k]     = (double)A->imagp[(vDSP_Stride)k * IA];
        }
        rfft_backward(plan, buf, 1.0);
        for (size_t j = 0; j < half; j++) {
            C->realp[(vDSP_Stride)j * IC] = (float)buf[2 * j];
            C->imagp[(vDSP_Stride)j * IC] = (float)buf[2 * j + 1];
        }
    }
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
    rfft_plan plan = get_rplan_safe(&Setup->lock, Setup->rplans, Log2N);
    if (!plan) return;

    double stack_buf[VDSP_STACK_SCRATCH_DOUBLES];
    double *buf = (N <= VDSP_STACK_SCRATCH_DOUBLES) ? stack_buf : vdsp_get_tls_scratch(N);
    if (!buf) return;

    if (Direction == kFFTDirection_Forward) {
        for (size_t j = 0; j < half; j++) {
            buf[2 * j]     = A->realp[(vDSP_Stride)j * IA];
            buf[2 * j + 1] = A->imagp[(vDSP_Stride)j * IA];
        }
        rfft_forward(plan, buf, 2.0);
        C->realp[0] = buf[0];
        C->imagp[0] = buf[N - 1];
        for (size_t k = 1; k < half; k++) {
            C->realp[(vDSP_Stride)k * IC] = buf[2 * k - 1];
            C->imagp[(vDSP_Stride)k * IC] = buf[2 * k];
        }
    } else {
        buf[0]     = A->realp[0];
        buf[N - 1] = A->imagp[0];
        for (size_t k = 1; k < half; k++) {
            buf[2 * k - 1] = A->realp[(vDSP_Stride)k * IA];
            buf[2 * k]     = A->imagp[(vDSP_Stride)k * IA];
        }
        rfft_backward(plan, buf, 1.0);
        for (size_t j = 0; j < half; j++) {
            C->realp[(vDSP_Stride)j * IC] = buf[2 * j];
            C->imagp[(vDSP_Stride)j * IC] = buf[2 * j + 1];
        }
    }
}

void vDSP_fft_zripD(FFTSetupD Setup, const DSPDoubleSplitComplex *C,
                    vDSP_Stride IC, vDSP_Length Log2N, FFTDirection Direction) {
    vDSP_fft_zropD(Setup, C, IC, C, IC, Log2N, Direction);
}

/* ============================================================================
 * Arbitrary-length 1D DFTs (vDSP_DFT_zop_* / vDSP_DFT_zrop_*) via PocketFFT
 * ============================================================================ */

struct vDSP_DFT_SetupStruct {
    vDSP_Length        length;
    vDSP_DFT_Direction direction;
    int                is_real;
    cfft_plan          cplan;
    rfft_plan          rplan;
};

struct vDSP_DFT_SetupStructD {
    vDSP_Length        length;
    vDSP_DFT_Direction direction;
    int                is_real;
    cfft_plan          cplan;
    rfft_plan          rplan;
};

vDSP_DFT_Setup vDSP_DFT_zop_CreateSetup(vDSP_DFT_Setup Previous, vDSP_Length Length, vDSP_DFT_Direction Direction) {
    (void)Previous;
    if (Length == 0) return NULL;
    struct vDSP_DFT_SetupStruct *s = (struct vDSP_DFT_SetupStruct *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->length    = Length;
    s->direction = Direction;
    s->is_real   = 0;
    s->cplan     = make_cfft_plan((size_t)Length);
    if (!s->cplan) { free(s); return NULL; }
    return s;
}

vDSP_DFT_Setup vDSP_DFT_zrop_CreateSetup(vDSP_DFT_Setup Previous, vDSP_Length Length, vDSP_DFT_Direction Direction) {
    (void)Previous;
    if (Length < 2 || (Length & 1)) return NULL;
    struct vDSP_DFT_SetupStruct *s = (struct vDSP_DFT_SetupStruct *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->length    = Length;
    s->direction = Direction;
    s->is_real   = 1;
    s->rplan     = make_rfft_plan((size_t)Length);
    if (!s->rplan) { free(s); return NULL; }
    return s;
}

void vDSP_DFT_DestroySetup(vDSP_DFT_Setup Setup) {
    if (!Setup) return;
    if (Setup->cplan) destroy_cfft_plan(Setup->cplan);
    if (Setup->rplan) destroy_rfft_plan(Setup->rplan);
    free(Setup);
}

void vDSP_DFT_Execute(const struct vDSP_DFT_SetupStruct *Setup,
                      const float *Ir, const float *Ii,
                      float *Or, float *Oi) {
    if (!Setup || !Ir || !Ii || !Or || !Oi) return;
    size_t N = (size_t)Setup->length;
    double stack_buf[VDSP_STACK_SCRATCH_DOUBLES];

    if (!Setup->is_real) {
        double *buf = (2 * N <= VDSP_STACK_SCRATCH_DOUBLES) ? stack_buf : vdsp_get_tls_scratch(2 * N);
        if (!buf) return;
        for (size_t i = 0; i < N; i++) {
            buf[2 * i]     = (double)Ir[i];
            buf[2 * i + 1] = (double)Ii[i];
        }
        if (Setup->direction == vDSP_DFT_FORWARD) {
            cfft_forward(Setup->cplan, buf, 1.0);
        } else {
            cfft_backward(Setup->cplan, buf, 1.0);
        }
        for (size_t i = 0; i < N; i++) {
            Or[i] = (float)buf[2 * i];
            Oi[i] = (float)buf[2 * i + 1];
        }
    } else {
        size_t half = N / 2;
        double *buf = (N <= VDSP_STACK_SCRATCH_DOUBLES) ? stack_buf : vdsp_get_tls_scratch(N);
        if (!buf) return;
        if (Setup->direction == vDSP_DFT_FORWARD) {
            for (size_t j = 0; j < half; j++) {
                buf[2 * j]     = (double)Ir[j];
                buf[2 * j + 1] = (double)Ii[j];
            }
            rfft_forward(Setup->rplan, buf, 2.0);
            Or[0] = (float)buf[0];
            Oi[0] = (float)buf[N - 1];
            for (size_t k = 1; k < half; k++) {
                Or[k] = (float)buf[2 * k - 1];
                Oi[k] = (float)buf[2 * k];
            }
        } else {
            buf[0]     = (double)Ir[0];
            buf[N - 1] = (double)Ii[0];
            for (size_t k = 1; k < half; k++) {
                buf[2 * k - 1] = (double)Ir[k];
                buf[2 * k]     = (double)Ii[k];
            }
            rfft_backward(Setup->rplan, buf, 1.0);
            for (size_t j = 0; j < half; j++) {
                Or[j] = (float)buf[2 * j];
                Oi[j] = (float)buf[2 * j + 1];
            }
        }
    }
}

vDSP_DFT_SetupD vDSP_DFT_zop_CreateSetupD(vDSP_DFT_SetupD Previous, vDSP_Length Length, vDSP_DFT_Direction Direction) {
    (void)Previous;
    if (Length == 0) return NULL;
    struct vDSP_DFT_SetupStructD *s = (struct vDSP_DFT_SetupStructD *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->length    = Length;
    s->direction = Direction;
    s->is_real   = 0;
    s->cplan     = make_cfft_plan((size_t)Length);
    if (!s->cplan) { free(s); return NULL; }
    return s;
}

vDSP_DFT_SetupD vDSP_DFT_zrop_CreateSetupD(vDSP_DFT_SetupD Previous, vDSP_Length Length, vDSP_DFT_Direction Direction) {
    (void)Previous;
    if (Length < 2 || (Length & 1)) return NULL;
    struct vDSP_DFT_SetupStructD *s = (struct vDSP_DFT_SetupStructD *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->length    = Length;
    s->direction = Direction;
    s->is_real   = 1;
    s->rplan     = make_rfft_plan((size_t)Length);
    if (!s->rplan) { free(s); return NULL; }
    return s;
}

void vDSP_DFT_DestroySetupD(vDSP_DFT_SetupD Setup) {
    if (!Setup) return;
    if (Setup->cplan) destroy_cfft_plan(Setup->cplan);
    if (Setup->rplan) destroy_rfft_plan(Setup->rplan);
    free(Setup);
}

void vDSP_DFT_ExecuteD(const struct vDSP_DFT_SetupStructD *Setup,
                       const double *Ir, const double *Ii,
                       double *Or, double *Oi) {
    if (!Setup || !Ir || !Ii || !Or || !Oi) return;
    size_t N = (size_t)Setup->length;
    double stack_buf[VDSP_STACK_SCRATCH_DOUBLES];

    if (!Setup->is_real) {
        double *buf = (2 * N <= VDSP_STACK_SCRATCH_DOUBLES) ? stack_buf : vdsp_get_tls_scratch(2 * N);
        if (!buf) return;
        for (size_t i = 0; i < N; i++) {
            buf[2 * i]     = Ir[i];
            buf[2 * i + 1] = Ii[i];
        }
        if (Setup->direction == vDSP_DFT_FORWARD) {
            cfft_forward(Setup->cplan, buf, 1.0);
        } else {
            cfft_backward(Setup->cplan, buf, 1.0);
        }
        for (size_t i = 0; i < N; i++) {
            Or[i] = buf[2 * i];
            Oi[i] = buf[2 * i + 1];
        }
    } else {
        size_t half = N / 2;
        double *buf = (N <= VDSP_STACK_SCRATCH_DOUBLES) ? stack_buf : vdsp_get_tls_scratch(N);
        if (!buf) return;
        if (Setup->direction == vDSP_DFT_FORWARD) {
            for (size_t j = 0; j < half; j++) {
                buf[2 * j]     = Ir[j];
                buf[2 * j + 1] = Ii[j];
            }
            rfft_forward(Setup->rplan, buf, 2.0);
            Or[0] = buf[0];
            Oi[0] = buf[N - 1];
            for (size_t k = 1; k < half; k++) {
                Or[k] = buf[2 * k - 1];
                Oi[k] = buf[2 * k];
            }
        } else {
            buf[0]     = Ir[0];
            buf[N - 1] = Ii[0];
            for (size_t k = 1; k < half; k++) {
                buf[2 * k - 1] = Ir[k];
                buf[2 * k]     = Ii[k];
            }
            rfft_backward(Setup->rplan, buf, 1.0);
            for (size_t j = 0; j < half; j++) {
                Or[j] = buf[2 * j];
                Oi[j] = buf[2 * j + 1];
            }
        }
    }
}

/* ============================================================================
 * Biquad & Multi-channel Biquad IIR Filters
 * ============================================================================ */

struct vDSP_biquad_SetupStruct {
    vDSP_Length M;
    double     *coeffs; /* 5 * M: [b0, b1, b2, a1, a2] per section */
};

struct vDSP_biquad_SetupStructD {
    vDSP_Length M;
    double     *coeffs;
};

vDSP_biquad_Setup vDSP_biquad_CreateSetup(const double *Coefficients, vDSP_Length M) {
    if (!Coefficients || M == 0) return NULL;
    struct vDSP_biquad_SetupStruct *s = (struct vDSP_biquad_SetupStruct *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->M = M;
    s->coeffs = (double *)malloc(5 * M * sizeof(double));
    if (!s->coeffs) { free(s); return NULL; }
    memcpy(s->coeffs, Coefficients, 5 * M * sizeof(double));
    return s;
}

void vDSP_biquad_DestroySetup(vDSP_biquad_Setup setup) {
    if (!setup) return;
    free(setup->coeffs);
    free(setup);
}

void vDSP_biquad(const struct vDSP_biquad_SetupStruct *Setup,
                 float *Delay,
                 const float *X, vDSP_Stride IX,
                 float *Y, vDSP_Stride IY, vDSP_Length N) {
    if (!Setup || !Delay || !X || !Y || N == 0) return;
    vDSP_Length M = Setup->M;
    for (vDSP_Length n = 0; n < N; n++) {
        double x = (double)X[(vDSP_Stride)n * IX];
        double prev_x1 = (double)Delay[0];
        double prev_x2 = (double)Delay[1];
        Delay[1] = Delay[0];
        Delay[0] = (float)x;

        for (vDSP_Length m = 0; m < M; m++) {
            const double *c = Setup->coeffs + 5 * m;
            double y1 = (double)Delay[2 * m + 2];
            double y2 = (double)Delay[2 * m + 3];
            double y  = c[0] * x + c[1] * prev_x1 + c[2] * prev_x2 - c[3] * y1 - c[4] * y2;
            prev_x1 = y1;
            prev_x2 = y2;
            Delay[2 * m + 3] = Delay[2 * m + 2];
            Delay[2 * m + 2] = (float)y;
            x = y;
        }
        Y[(vDSP_Stride)n * IY] = (float)x;
    }
}

vDSP_biquad_SetupD vDSP_biquad_CreateSetupD(const double *Coefficients, vDSP_Length M) {
    if (!Coefficients || M == 0) return NULL;
    struct vDSP_biquad_SetupStructD *s = (struct vDSP_biquad_SetupStructD *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->M = M;
    s->coeffs = (double *)malloc(5 * M * sizeof(double));
    if (!s->coeffs) { free(s); return NULL; }
    memcpy(s->coeffs, Coefficients, 5 * M * sizeof(double));
    return s;
}

void vDSP_biquad_DestroySetupD(vDSP_biquad_SetupD setup) {
    if (!setup) return;
    free(setup->coeffs);
    free(setup);
}

void vDSP_biquadD(const struct vDSP_biquad_SetupStructD *Setup,
                  double *Delay,
                  const double *X, vDSP_Stride IX,
                  double *Y, vDSP_Stride IY, vDSP_Length N) {
    if (!Setup || !Delay || !X || !Y || N == 0) return;
    vDSP_Length M = Setup->M;
    for (vDSP_Length n = 0; n < N; n++) {
        double x = X[(vDSP_Stride)n * IX];
        double prev_x1 = Delay[0];
        double prev_x2 = Delay[1];
        Delay[1] = Delay[0];
        Delay[0] = x;

        for (vDSP_Length m = 0; m < M; m++) {
            const double *c = Setup->coeffs + 5 * m;
            double y1 = Delay[2 * m + 2];
            double y2 = Delay[2 * m + 3];
            double y  = c[0] * x + c[1] * prev_x1 + c[2] * prev_x2 - c[3] * y1 - c[4] * y2;
            prev_x1 = y1;
            prev_x2 = y2;
            Delay[2 * m + 3] = Delay[2 * m + 2];
            Delay[2 * m + 2] = y;
            x = y;
        }
        Y[(vDSP_Stride)n * IY] = x;
    }
}

struct vDSP_biquadm_SetupStruct {
    vDSP_Length M; /* sections */
    vDSP_Length N; /* channels */
    double     *coeffs; /* 5 * M * N, section-major: [m * N + ch] */
    double     *delay;  /* N * (2 * M + 2) */
};

struct vDSP_biquadm_SetupStructD {
    vDSP_Length M;
    vDSP_Length N;
    double     *coeffs;
    double     *delay;
};

vDSP_biquadm_Setup vDSP_biquadm_CreateSetup(const double *coeffs, vDSP_Length M, vDSP_Length N) {
    if (!coeffs || M == 0 || N == 0) return NULL;
    struct vDSP_biquadm_SetupStruct *s = (struct vDSP_biquadm_SetupStruct *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->M = M;
    s->N = N;
    s->coeffs = (double *)malloc(5 * M * N * sizeof(double));
    s->delay  = (double *)calloc(N * (2 * M + 2), sizeof(double));
    if (!s->coeffs || !s->delay) {
        free(s->coeffs);
        free(s->delay);
        free(s);
        return NULL;
    }
    memcpy(s->coeffs, coeffs, 5 * M * N * sizeof(double));
    return s;
}

void vDSP_biquadm_DestroySetup(vDSP_biquadm_Setup setup) {
    if (!setup) return;
    free(setup->coeffs);
    free(setup->delay);
    free(setup);
}

void vDSP_biquadm_ResetState(vDSP_biquadm_Setup setup) {
    if (!setup || !setup->delay) return;
    memset(setup->delay, 0, setup->N * (2 * setup->M + 2) * sizeof(double));
}

void vDSP_biquadm(vDSP_biquadm_Setup Setup,
                  const float * const *X, vDSP_Stride IX,
                  float * const *Y, vDSP_Stride IY, vDSP_Length len) {
    if (!Setup || !X || !Y || len == 0) return;
    vDSP_Length M = Setup->M;
    vDSP_Length C = Setup->N;
    vDSP_Length dstride = 2 * M + 2;
    for (vDSP_Length ch = 0; ch < C; ch++) {
        double *d = Setup->delay + ch * dstride;
        const float *xin = X[ch];
        float *yout = Y[ch];
        for (vDSP_Length n = 0; n < len; n++) {
            double x = (double)xin[(vDSP_Stride)n * IX];
            double px1 = d[0], px2 = d[1];
            d[1] = d[0];
            d[0] = x;
            for (vDSP_Length m = 0; m < M; m++) {
                const double *c = Setup->coeffs + (m * C + ch) * 5;
                double y1 = d[2 * m + 2], y2 = d[2 * m + 3];
                double y = c[0] * x + c[1] * px1 + c[2] * px2 - c[3] * y1 - c[4] * y2;
                px1 = y1;
                px2 = y2;
                d[2 * m + 3] = d[2 * m + 2];
                d[2 * m + 2] = y;
                x = y;
            }
            yout[(vDSP_Stride)n * IY] = (float)x;
        }
    }
}

vDSP_biquadm_SetupD vDSP_biquadm_CreateSetupD(const double *coeffs, vDSP_Length M, vDSP_Length N) {
    if (!coeffs || M == 0 || N == 0) return NULL;
    struct vDSP_biquadm_SetupStructD *s = (struct vDSP_biquadm_SetupStructD *)calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->M = M;
    s->N = N;
    s->coeffs = (double *)malloc(5 * M * N * sizeof(double));
    s->delay  = (double *)calloc(N * (2 * M + 2), sizeof(double));
    if (!s->coeffs || !s->delay) {
        free(s->coeffs);
        free(s->delay);
        free(s);
        return NULL;
    }
    memcpy(s->coeffs, coeffs, 5 * M * N * sizeof(double));
    return s;
}

void vDSP_biquadm_DestroySetupD(vDSP_biquadm_SetupD setup) {
    if (!setup) return;
    free(setup->coeffs);
    free(setup->delay);
    free(setup);
}

void vDSP_biquadm_ResetStateD(vDSP_biquadm_SetupD setup) {
    if (!setup || !setup->delay) return;
    memset(setup->delay, 0, setup->N * (2 * setup->M + 2) * sizeof(double));
}

void vDSP_biquadmD(vDSP_biquadm_SetupD Setup,
                   const double * const *X, vDSP_Stride IX,
                   double * const *Y, vDSP_Stride IY, vDSP_Length len) {
    if (!Setup || !X || !Y || len == 0) return;
    vDSP_Length M = Setup->M;
    vDSP_Length C = Setup->N;
    vDSP_Length dstride = 2 * M + 2;
    for (vDSP_Length ch = 0; ch < C; ch++) {
        double *d = Setup->delay + ch * dstride;
        const double *xin = X[ch];
        double *yout = Y[ch];
        for (vDSP_Length n = 0; n < len; n++) {
            double x = xin[(vDSP_Stride)n * IX];
            double px1 = d[0], px2 = d[1];
            d[1] = d[0];
            d[0] = x;
            for (vDSP_Length m = 0; m < M; m++) {
                const double *c = Setup->coeffs + (m * C + ch) * 5;
                double y1 = d[2 * m + 2], y2 = d[2 * m + 3];
                double y = c[0] * x + c[1] * px1 + c[2] * px2 - c[3] * y1 - c[4] * y2;
                px1 = y1;
                px2 = y2;
                d[2 * m + 3] = d[2 * m + 2];
                d[2 * m + 2] = y;
                x = y;
            }
            yout[(vDSP_Stride)n * IY] = x;
        }
    }
}

void vDSP_deq22(const float *A, vDSP_Stride IA, const float *B,
                float *C, vDSP_Stride IC, vDSP_Length N) {
    if (N == 0) return;
    double b0 = (double)B[0];
    double b1 = (double)B[1];
    double b2 = (double)B[2];
    double b3 = (double)B[3];
    double b4 = (double)B[4];
    for (vDSP_Length n = 2; n < N + 2; n++) {
        vDSP_Stride a0 = (vDSP_Stride)n * IA;
        vDSP_Stride a1 = (vDSP_Stride)(n - 1) * IA;
        vDSP_Stride a2 = (vDSP_Stride)(n - 2) * IA;
        vDSP_Stride c0 = (vDSP_Stride)n * IC;
        vDSP_Stride c1 = (vDSP_Stride)(n - 1) * IC;
        vDSP_Stride c2 = (vDSP_Stride)(n - 2) * IC;
        double y = (double)A[a0] * b0 + (double)A[a1] * b1 + (double)A[a2] * b2 -
                   (double)C[c1] * b3 - (double)C[c2] * b4;
        C[c0] = (float)y;
    }
}

void vDSP_deq22D(const double *A, vDSP_Stride IA, const double *B,
                 double *C, vDSP_Stride IC, vDSP_Length N) {
    if (N == 0) return;
    double b0 = B[0];
    double b1 = B[1];
    double b2 = B[2];
    double b3 = B[3];
    double b4 = B[4];
    for (vDSP_Length n = 2; n < N + 2; n++) {
        vDSP_Stride a0 = (vDSP_Stride)n * IA;
        vDSP_Stride a1 = (vDSP_Stride)(n - 1) * IA;
        vDSP_Stride a2 = (vDSP_Stride)(n - 2) * IA;
        vDSP_Stride c0 = (vDSP_Stride)n * IC;
        vDSP_Stride c1 = (vDSP_Stride)(n - 1) * IC;
        vDSP_Stride c2 = (vDSP_Stride)(n - 2) * IC;
        C[c0] = A[a0] * b0 + A[a1] * b1 + A[a2] * b2 - C[c1] * b3 - C[c2] * b4;
    }
}

/* ============================================================================
 * Convolution, Decimation, Matrix Multiply, and Windowing
 * ============================================================================ */

void vDSP_conv(const float *A, vDSP_Stride IA,
               const float *F, vDSP_Stride IF,
               float *C, vDSP_Stride IC,
               vDSP_Length N, vDSP_Length P) {
    for (vDSP_Length n = 0; n < N; n++) {
        double sum = 0.0;
        for (vDSP_Length p = 0; p < P; p++) {
            sum += (double)A[(vDSP_Stride)(n + p) * IA] * (double)F[(vDSP_Stride)p * IF];
        }
        C[(vDSP_Stride)n * IC] = (float)sum;
    }
}

void vDSP_convD(const double *A, vDSP_Stride IA,
                const double *F, vDSP_Stride IF,
                double *C, vDSP_Stride IC,
                vDSP_Length N, vDSP_Length P) {
    for (vDSP_Length n = 0; n < N; n++) {
        double sum = 0.0;
        for (vDSP_Length p = 0; p < P; p++) {
            sum += A[(vDSP_Stride)(n + p) * IA] * F[(vDSP_Stride)p * IF];
        }
        C[(vDSP_Stride)n * IC] = sum;
    }
}

void vDSP_desamp(const float *A, vDSP_Stride DF,
                 const float *F, float *C,
                 vDSP_Length N, vDSP_Length P) {
    for (vDSP_Length n = 0; n < N; n++) {
        double sum = 0.0;
        vDSP_Stride base = (vDSP_Stride)n * DF;
        for (vDSP_Length p = 0; p < P; p++) {
            sum += (double)A[base + (vDSP_Stride)p] * (double)F[p];
        }
        C[n] = (float)sum;
    }
}

void vDSP_desampD(const double *A, vDSP_Stride DF,
                  const double *F, double *C,
                  vDSP_Length N, vDSP_Length P) {
    for (vDSP_Length n = 0; n < N; n++) {
        double sum = 0.0;
        vDSP_Stride base = (vDSP_Stride)n * DF;
        for (vDSP_Length p = 0; p < P; p++) {
            sum += A[base + (vDSP_Stride)p] * F[p];
        }
        C[n] = sum;
    }
}

void vDSP_mmul(const float *A, vDSP_Stride IA,
               const float *B, vDSP_Stride IB,
               float *C, vDSP_Stride IC,
               vDSP_Length M, vDSP_Length N, vDSP_Length P) {
    if (M == 0 || N == 0 || P == 0) return;
    if (IA == 1 && IB == 1 && IC == 1) {
        cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans,
                    (int)M, (int)N, (int)P,
                    1.0f, A, (int)P, B, (int)N, 0.0f, C, (int)N);
        return;
    }
    for (vDSP_Length i = 0; i < M; i++) {
        for (vDSP_Length j = 0; j < N; j++) {
            double sum = 0.0;
            for (vDSP_Length k = 0; k < P; k++) {
                sum += (double)A[(vDSP_Stride)(i * P + k) * IA] *
                       (double)B[(vDSP_Stride)(k * N + j) * IB];
            }
            C[(vDSP_Stride)(i * N + j) * IC] = (float)sum;
        }
    }
}

void vDSP_mmulD(const double *A, vDSP_Stride IA,
                const double *B, vDSP_Stride IB,
                double *C, vDSP_Stride IC,
                vDSP_Length M, vDSP_Length N, vDSP_Length P) {
    if (M == 0 || N == 0 || P == 0) return;
    if (IA == 1 && IB == 1 && IC == 1) {
        cblas_dgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans,
                    (int)M, (int)N, (int)P,
                    1.0, A, (int)P, B, (int)N, 0.0, C, (int)N);
        return;
    }
    for (vDSP_Length i = 0; i < M; i++) {
        for (vDSP_Length j = 0; j < N; j++) {
            double sum = 0.0;
            for (vDSP_Length k = 0; k < P; k++) {
                sum += A[(vDSP_Stride)(i * P + k) * IA] *
                       B[(vDSP_Stride)(k * N + j) * IB];
            }
            C[(vDSP_Stride)(i * N + j) * IC] = sum;
        }
    }
}

void vDSP_hann_window(float *C, vDSP_Length N, int Flag) {
    if (!C || N == 0) return;
    vDSP_Length len = (Flag & vDSP_HALF_WINDOW) ? (N + 1) / 2 : N;
    /* Apple vDSP_HANN_NORM scales by 0.816496580927726 (sqrt(2/3)) so RMS == 0.5, wait:
       RMS of 0.5*(1-cos) is sqrt(3/8); 0.816496580927726 * 2 = sqrt(8/3) makes RMS == 1.0!
       Wait: Apple's formula: alpha = (Flag & vDSP_HANN_NORM) ? 0.816496580927726 : 0.5;
       C[n] = alpha * (1.0 - cos(2*pi*n/N)). Let's match Apple's exact coefficient. */
    double scale = (Flag & vDSP_HANN_NORM) ? 0.81649658092772603 : 0.5;
    double invN = 2.0 * M_PI / (double)N;
    for (vDSP_Length i = 0; i < len; i++) {
        C[i] = (float)(scale * (1.0 - cos(invN * (double)i)));
    }
}

void vDSP_hann_windowD(double *C, vDSP_Length N, int Flag) {
    if (!C || N == 0) return;
    vDSP_Length len = (Flag & vDSP_HALF_WINDOW) ? (N + 1) / 2 : N;
    double scale = (Flag & vDSP_HANN_NORM) ? 0.81649658092772603 : 0.5;
    double invN = 2.0 * M_PI / (double)N;
    for (vDSP_Length i = 0; i < len; i++) {
        C[i] = scale * (1.0 - cos(invN * (double)i));
    }
}

void vDSP_hamm_window(float *C, vDSP_Length N, int Flag) {
    if (!C || N == 0) return;
    vDSP_Length len = (Flag & vDSP_HALF_WINDOW) ? (N + 1) / 2 : N;
    double invN = 2.0 * M_PI / (double)N;
    for (vDSP_Length i = 0; i < len; i++) {
        C[i] = (float)(0.54 - 0.46 * cos(invN * (double)i));
    }
}

void vDSP_hamm_windowD(double *C, vDSP_Length N, int Flag) {
    if (!C || N == 0) return;
    vDSP_Length len = (Flag & vDSP_HALF_WINDOW) ? (N + 1) / 2 : N;
    double invN = 2.0 * M_PI / (double)N;
    for (vDSP_Length i = 0; i < len; i++) {
        C[i] = 0.54 - 0.46 * cos(invN * (double)i);
    }
}

void vDSP_blkman_window(float *C, vDSP_Length N, int Flag) {
    if (!C || N == 0) return;
    vDSP_Length len = (Flag & vDSP_HALF_WINDOW) ? (N + 1) / 2 : N;
    double invN = 2.0 * M_PI / (double)N;
    for (vDSP_Length i = 0; i < len; i++) {
        double t = invN * (double)i;
        C[i] = (float)(0.42 - 0.5 * cos(t) + 0.08 * cos(2.0 * t));
    }
}

void vDSP_blkman_windowD(double *C, vDSP_Length N, int Flag) {
    if (!C || N == 0) return;
    vDSP_Length len = (Flag & vDSP_HALF_WINDOW) ? (N + 1) / 2 : N;
    double invN = 2.0 * M_PI / (double)N;
    for (vDSP_Length i = 0; i < len; i++) {
        double t = invN * (double)i;
        C[i] = 0.42 - 0.5 * cos(t) + 0.08 * cos(2.0 * t);
    }
}
