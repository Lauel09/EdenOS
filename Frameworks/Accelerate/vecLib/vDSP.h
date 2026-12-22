/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __VECLIB_VDSP_H__
#define __VECLIB_VDSP_H__

#include <stdint.h>
#include <stddef.h>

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

/* DFT setup & direction */
typedef struct vDSP_DFT_SetupStruct  *vDSP_DFT_Setup;
typedef struct vDSP_DFT_SetupStructD *vDSP_DFT_SetupD;

typedef enum {
    vDSP_DFT_FORWARD = +1,
    vDSP_DFT_INVERSE = -1
} vDSP_DFT_Direction;

/* Biquad & multi-channel biquad setups */
typedef struct vDSP_biquad_SetupStruct   *vDSP_biquad_Setup;
typedef struct vDSP_biquad_SetupStructD  *vDSP_biquad_SetupD;
typedef struct vDSP_biquadm_SetupStruct  *vDSP_biquadm_Setup;
typedef struct vDSP_biquadm_SetupStructD *vDSP_biquadm_SetupD;

/* Window flags */
enum {
    vDSP_HANN_DENORM = 0,
    vDSP_HANN_NORM   = 2,
    vDSP_HALF_WINDOW = 1
};

/* Vector arithmetic and reductions (single precision) */
void vDSP_vadd(const float *A, vDSP_Stride IA, const float *B, vDSP_Stride IB,
               float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vsub(const float *B, vDSP_Stride IB, const float *A, vDSP_Stride IA,
               float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vmul(const float *A, vDSP_Stride IA, const float *B, vDSP_Stride IB,
               float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vdiv(const float *B, vDSP_Stride IB, const float *A, vDSP_Stride IA,
               float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vsmul(const float *A, vDSP_Stride IA, const float *B,
                float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vsdiv(const float *A, vDSP_Stride IA, const float *B,
                float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vsadd(const float *A, vDSP_Stride IA, const float *B,
                float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vsma(const float *A, vDSP_Stride IA, const float *B,
               const float *C, vDSP_Stride IC,
               float *D, vDSP_Stride ID, vDSP_Length N);
void vDSP_vsmsa(const float *A, vDSP_Stride IA, const float *B, const float *C,
                float *D, vDSP_Stride ID, vDSP_Length N);
void vDSP_vabs(const float *A, vDSP_Stride IA,
               float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vsq(const float *A, vDSP_Stride IA,
              float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vclip(const float *A, vDSP_Stride IA,
                const float *B, const float *C,
                float *D, vDSP_Stride ID, vDSP_Length N);
void vDSP_dotpr(const float *A, vDSP_Stride IA, const float *B, vDSP_Stride IB,
                float *C, vDSP_Length N);
void vDSP_meanv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N);
void vDSP_measqv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N);
void vDSP_maxv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N);
void vDSP_minv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N);
void vDSP_maxmgv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N);
void vDSP_sve(const float *A, vDSP_Stride IA, float *C, vDSP_Length N);
void vDSP_svesq(const float *A, vDSP_Stride IA, float *C, vDSP_Length N);
void vDSP_rmsqv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N);
void vDSP_vclr(float *A, vDSP_Stride IA, vDSP_Length N);
void vDSP_vfill(const float *A, float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vdbcon(const float *A, vDSP_Stride IA, const float *B,
                 float *C, vDSP_Stride IC, vDSP_Length N, unsigned int F);
void vDSP_vflt32(const int *A, vDSP_Stride IA, float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vfix32(const float *A, vDSP_Stride IA, int *C, vDSP_Stride IC, vDSP_Length N);

/* Vector arithmetic and reductions (double precision) */
void vDSP_vaddD(const double *A, vDSP_Stride IA, const double *B, vDSP_Stride IB,
                double *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vsubD(const double *B, vDSP_Stride IB, const double *A, vDSP_Stride IA,
                double *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vmulD(const double *A, vDSP_Stride IA, const double *B, vDSP_Stride IB,
                double *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vdivD(const double *B, vDSP_Stride IB, const double *A, vDSP_Stride IA,
                double *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vsmulD(const double *A, vDSP_Stride IA, const double *B,
                 double *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vsdivD(const double *A, vDSP_Stride IA, const double *B,
                 double *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vsaddD(const double *A, vDSP_Stride IA, const double *B,
                 double *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vsmaD(const double *A, vDSP_Stride IA, const double *B,
                const double *C, vDSP_Stride IC,
                double *D, vDSP_Stride ID, vDSP_Length N);
void vDSP_vsmsaD(const double *A, vDSP_Stride IA, const double *B, const double *C,
                 double *D, vDSP_Stride ID, vDSP_Length N);
void vDSP_vabsD(const double *A, vDSP_Stride IA,
                double *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vsqD(const double *A, vDSP_Stride IA,
               double *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vclipD(const double *A, vDSP_Stride IA,
                 const double *B, const double *C,
                 double *D, vDSP_Stride ID, vDSP_Length N);
void vDSP_dotprD(const double *A, vDSP_Stride IA, const double *B, vDSP_Stride IB,
                 double *C, vDSP_Length N);
void vDSP_meanvD(const double *A, vDSP_Stride IA, double *C, vDSP_Length N);
void vDSP_measqvD(const double *A, vDSP_Stride IA, double *C, vDSP_Length N);
void vDSP_maxvD(const double *A, vDSP_Stride IA, double *C, vDSP_Length N);
void vDSP_minvD(const double *A, vDSP_Stride IA, double *C, vDSP_Length N);
void vDSP_maxmgvD(const double *A, vDSP_Stride IA, double *C, vDSP_Length N);
void vDSP_sveD(const double *A, vDSP_Stride IA, double *C, vDSP_Length N);
void vDSP_svesqD(const double *A, vDSP_Stride IA, double *C, vDSP_Length N);
void vDSP_rmsqvD(const double *A, vDSP_Stride IA, double *C, vDSP_Length N);
void vDSP_vclrD(double *A, vDSP_Stride IA, vDSP_Length N);
void vDSP_vfillD(const double *A, double *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vdbconD(const double *A, vDSP_Stride IA, const double *B,
                  double *C, vDSP_Stride IC, vDSP_Length N, unsigned int F);
void vDSP_vflt32D(const int *A, vDSP_Stride IA, double *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vfix32D(const double *A, vDSP_Stride IA, int *C, vDSP_Stride IC, vDSP_Length N);

/* Split-complex vector ops */
void vDSP_zvmul(const DSPSplitComplex *A, vDSP_Stride IA,
                const DSPSplitComplex *B, vDSP_Stride IB,
                const DSPSplitComplex *C, vDSP_Stride IC,
                vDSP_Length N, int Conjugate);
void vDSP_zvabs(const DSPSplitComplex *A, vDSP_Stride IA,
                float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_zvmags(const DSPSplitComplex *A, vDSP_Stride IA,
                 float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_zvmulD(const DSPDoubleSplitComplex *A, vDSP_Stride IA,
                 const DSPDoubleSplitComplex *B, vDSP_Stride IB,
                 const DSPDoubleSplitComplex *C, vDSP_Stride IC,
                 vDSP_Length N, int Conjugate);
void vDSP_zvabsD(const DSPDoubleSplitComplex *A, vDSP_Stride IA,
                 double *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_zvmagsD(const DSPDoubleSplitComplex *A, vDSP_Stride IA,
                  double *C, vDSP_Stride IC, vDSP_Length N);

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

/* Arbitrary-length 1D DFTs backed by PocketFFT */
vDSP_DFT_Setup  vDSP_DFT_zop_CreateSetup(vDSP_DFT_Setup __Previous, vDSP_Length __Length, vDSP_DFT_Direction __Direction);
vDSP_DFT_Setup  vDSP_DFT_zrop_CreateSetup(vDSP_DFT_Setup __Previous, vDSP_Length __Length, vDSP_DFT_Direction __Direction);
void            vDSP_DFT_Execute(const struct vDSP_DFT_SetupStruct *__Setup,
                                 const float *__Ir, const float *__Ii,
                                 float *__Or, float *__Oi);
void            vDSP_DFT_DestroySetup(vDSP_DFT_Setup __Setup);

vDSP_DFT_SetupD vDSP_DFT_zop_CreateSetupD(vDSP_DFT_SetupD __Previous, vDSP_Length __Length, vDSP_DFT_Direction __Direction);
vDSP_DFT_SetupD vDSP_DFT_zrop_CreateSetupD(vDSP_DFT_SetupD __Previous, vDSP_Length __Length, vDSP_DFT_Direction __Direction);
void            vDSP_DFT_ExecuteD(const struct vDSP_DFT_SetupStructD *__Setup,
                                  const double *__Ir, const double *__Ii,
                                  double *__Or, double *__Oi);
void            vDSP_DFT_DestroySetupD(vDSP_DFT_SetupD __Setup);

/* Biquad & multi-channel biquad IIR filters */
vDSP_biquad_Setup   vDSP_biquad_CreateSetup(const double *__Coefficients, vDSP_Length __M);
void                vDSP_biquad(const struct vDSP_biquad_SetupStruct *__Setup,
                                float *__Delay,
                                const float *__X, vDSP_Stride __IX,
                                float *__Y, vDSP_Stride __IY, vDSP_Length __N);
void                vDSP_biquad_DestroySetup(vDSP_biquad_Setup __setup);

vDSP_biquad_SetupD  vDSP_biquad_CreateSetupD(const double *__Coefficients, vDSP_Length __M);
void                vDSP_biquadD(const struct vDSP_biquad_SetupStructD *__Setup,
                                 double *__Delay,
                                 const double *__X, vDSP_Stride __IX,
                                 double *__Y, vDSP_Stride __IY, vDSP_Length __N);
void                vDSP_biquad_DestroySetupD(vDSP_biquad_SetupD __setup);

vDSP_biquadm_Setup  vDSP_biquadm_CreateSetup(const double *__coeffs, vDSP_Length __M, vDSP_Length __N);
void                vDSP_biquadm(vDSP_biquadm_Setup __Setup,
                                 const float * const *__X, vDSP_Stride __IX,
                                 float * const *__Y, vDSP_Stride __IY, vDSP_Length __N);
void                vDSP_biquadm_DestroySetup(vDSP_biquadm_Setup __setup);
void                vDSP_biquadm_ResetState(vDSP_biquadm_Setup __setup);

vDSP_biquadm_SetupD vDSP_biquadm_CreateSetupD(const double *__coeffs, vDSP_Length __M, vDSP_Length __N);
void                vDSP_biquadmD(vDSP_biquadm_SetupD __Setup,
                                  const double * const *__X, vDSP_Stride __IX,
                                  double * const *__Y, vDSP_Stride __IY, vDSP_Length __N);
void                vDSP_biquadm_DestroySetupD(vDSP_biquadm_SetupD __setup);
void                vDSP_biquadm_ResetStateD(vDSP_biquadm_SetupD __setup);

void vDSP_deq22(const float *__A, vDSP_Stride __IA, const float *__B,
                float *__C, vDSP_Stride __IC, vDSP_Length __N);
void vDSP_deq22D(const double *__A, vDSP_Stride __IA, const double *__B,
                 double *__C, vDSP_Stride __IC, vDSP_Length __N);

/* Convolution, decimation, matrix multiply, and windowing */
void vDSP_conv(const float *__A, vDSP_Stride __IA,
               const float *__F, vDSP_Stride __IF,
               float *__C, vDSP_Stride __IC,
               vDSP_Length __N, vDSP_Length __P);
void vDSP_convD(const double *__A, vDSP_Stride __IA,
                const double *__F, vDSP_Stride __IF,
                double *__C, vDSP_Stride __IC,
                vDSP_Length __N, vDSP_Length __P);

void vDSP_desamp(const float *__A, vDSP_Stride __DF,
                 const float *__F, float *__C,
                 vDSP_Length __N, vDSP_Length __P);
void vDSP_desampD(const double *__A, vDSP_Stride __DF,
                  const double *__F, double *__C,
                  vDSP_Length __N, vDSP_Length __P);

void vDSP_mmul(const float *__A, vDSP_Stride __IA,
               const float *__B, vDSP_Stride __IB,
               float *__C, vDSP_Stride __IC,
               vDSP_Length __M, vDSP_Length __N, vDSP_Length __P);
void vDSP_mmulD(const double *__A, vDSP_Stride __IA,
                const double *__B, vDSP_Stride __IB,
                double *__C, vDSP_Stride __IC,
                vDSP_Length __M, vDSP_Length __N, vDSP_Length __P);

void vDSP_hann_window(float *__C, vDSP_Length __N, int __Flag);
void vDSP_hamm_window(float *__C, vDSP_Length __N, int __Flag);
void vDSP_blkman_window(float *__C, vDSP_Length __N, int __Flag);
void vDSP_hann_windowD(double *__C, vDSP_Length __N, int __Flag);
void vDSP_hamm_windowD(double *__C, vDSP_Length __N, int __Flag);
void vDSP_blkman_windowD(double *__C, vDSP_Length __N, int __Flag);

#ifdef __cplusplus
}
#endif

#endif /* __VECLIB_VDSP_H__ */
