/* SPDX-License-Identifier: MPL-2.0 */
/* vDSP: strided elementwise and reduction kernels over float vectors. */
#include <Accelerate/vDSP.h>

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
    float sum = 0.0f;
    for (vDSP_Length i = 0; i < N; i++) sum += A[i * IA] * B[i * IB];
    *C = sum;
}

void vDSP_meanv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N) {
    float sum = 0.0f;
    if (N == 0) { *C = 0.0f; return; }
    for (vDSP_Length i = 0; i < N; i++) sum += A[i * IA];
    *C = sum / (float)N;
}

void vDSP_maxv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N) {
    float m = A[0];
    for (vDSP_Length i = 1; i < N; i++)
        if (A[i * IA] > m) m = A[i * IA];
    *C = m;
}

void vDSP_minv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N) {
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
