/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _VDSP_H_
#define _VDSP_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(__LP64__) || defined(_LP64)
typedef unsigned long vDSP_Length;
typedef long          vDSP_Stride;
#else
typedef unsigned int  vDSP_Length;
typedef int           vDSP_Stride;
#endif

typedef struct DSPComplex {
    float real;
    float imag;
} DSPComplex;

typedef struct DSPSplitComplex {
    float *realp;
    float *imagp;
} DSPSplitComplex;

typedef struct DSPDoubleComplex {
    double real;
    double imag;
} DSPDoubleComplex;

typedef struct DSPDoubleSplitComplex {
    double *realp;
    double *imagp;
} DSPDoubleSplitComplex;

typedef struct OpaqueFFTSetup  *FFTSetup;
typedef struct OpaqueFFTSetupD *FFTSetupD;

typedef int FFTDirection;
enum {
    kFFTDirection_Forward = +1,
    kFFTDirection_Inverse = -1
};

typedef int FFTRadix;
enum {
    kFFTRadix2 = 0,
    kFFTRadix3 = 1,
    kFFTRadix5 = 2
};

/* Vector arithmetic and reductions */
void vDSP_vadd(const float *A, vDSP_Stride IA, const float *B, vDSP_Stride IB,
               float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vmul(const float *A, vDSP_Stride IA, const float *B, vDSP_Stride IB,
               float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vsmul(const float *A, vDSP_Stride IA, const float *B,
                float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vsadd(const float *A, vDSP_Stride IA, const float *B,
                float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vsma(const float *A, vDSP_Stride IA, const float *B,
               const float *C, vDSP_Stride IC,
               float *D, vDSP_Stride ID, vDSP_Length N);
void vDSP_vsmsa(const float *A, vDSP_Stride IA, const float *B, const float *C,
                float *D, vDSP_Stride ID, vDSP_Length N);
void vDSP_dotpr(const float *A, vDSP_Stride IA, const float *B, vDSP_Stride IB,
                float *C, vDSP_Length N);
void vDSP_meanv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N);
void vDSP_measqv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N);
void vDSP_svesq(const float *A, vDSP_Stride IA, float *C, vDSP_Length N);
void vDSP_maxv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N);
void vDSP_minv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N);
void vDSP_vclr(float *A, vDSP_Stride IA, vDSP_Length N);
void vDSP_vfill(const float *A, float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_deq22(const float *__A, vDSP_Stride __IA, const float *__B,
                float *__C, vDSP_Stride __IC, vDSP_Length __N);
void vDSP_deq22D(const double *__A, vDSP_Stride __IA, const double *__B,
                 double *__C, vDSP_Stride __IC, vDSP_Length __N);

/* Interleaved <-> Split-complex conversion */
void vDSP_ctoz(const DSPComplex *__C, vDSP_Stride __IC,
               const DSPSplitComplex *__Z, vDSP_Stride __IZ, vDSP_Length __N);
void vDSP_ztoc(const DSPSplitComplex *__Z, vDSP_Stride __IZ,
               DSPComplex *__C, vDSP_Stride __IC, vDSP_Length __N);
void vDSP_ctozD(const DSPDoubleComplex *__C, vDSP_Stride __IC,
                const DSPDoubleSplitComplex *__Z, vDSP_Stride __IZ, vDSP_Length __N);
void vDSP_ztocD(const DSPDoubleSplitComplex *__Z, vDSP_Stride __IZ,
                DSPDoubleComplex *__C, vDSP_Stride __IC, vDSP_Length __N);

/* 1D FFTs backed by upstream PocketFFT (BSD-3-Clause) */
FFTSetup vDSP_create_fftsetup(vDSP_Length __Log2n, FFTRadix __Radix);
void     vDSP_destroy_fftsetup(FFTSetup __setup);
void     vDSP_fft_zrip(FFTSetup __Setup, const DSPSplitComplex *__C,
                       vDSP_Stride __IC, vDSP_Length __Log2N, FFTDirection __Direction);
void     vDSP_fft_zip(FFTSetup __Setup, const DSPSplitComplex *__C,
                      vDSP_Stride __IC, vDSP_Length __Log2N, FFTDirection __Direction);
void     vDSP_fft_zrop(FFTSetup __Setup,
                       const DSPSplitComplex *__A, vDSP_Stride __IA,
                       const DSPSplitComplex *__C, vDSP_Stride __IC,
                       vDSP_Length __Log2N, FFTDirection __Direction);

FFTSetupD vDSP_create_fftsetupD(vDSP_Length __Log2n, FFTRadix __Radix);
void      vDSP_destroy_fftsetupD(FFTSetupD __setup);
void      vDSP_fft_zripD(FFTSetupD __Setup, const DSPDoubleSplitComplex *__C,
                         vDSP_Stride __IC, vDSP_Length __Log2N, FFTDirection __Direction);
void      vDSP_fft_zipD(FFTSetupD __Setup, const DSPDoubleSplitComplex *__C,
                        vDSP_Stride __IC, vDSP_Length __Log2N, FFTDirection __Direction);
void      vDSP_fft_zropD(FFTSetupD __Setup,
                         const DSPDoubleSplitComplex *__A, vDSP_Stride __IA,
                         const DSPDoubleSplitComplex *__C, vDSP_Stride __IC,
                         vDSP_Length __Log2N, FFTDirection __Direction);

#ifdef __cplusplus
}
#endif

#endif /* _VDSP_H_ */
