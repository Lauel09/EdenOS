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

void vDSP_vadd(const float *A, vDSP_Stride IA, const float *B, vDSP_Stride IB,
               float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vmul(const float *A, vDSP_Stride IA, const float *B, vDSP_Stride IB,
               float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vsmul(const float *A, vDSP_Stride IA, const float *B,
               float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_vsadd(const float *A, vDSP_Stride IA, const float *B,
               float *C, vDSP_Stride IC, vDSP_Length N);
void vDSP_dotpr(const float *A, vDSP_Stride IA, const float *B, vDSP_Stride IB,
                float *C, vDSP_Length N);
void vDSP_meanv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N);
void vDSP_maxv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N);
void vDSP_minv(const float *A, vDSP_Stride IA, float *C, vDSP_Length N);
void vDSP_vclr(float *A, vDSP_Stride IA, vDSP_Length N);
void vDSP_vfill(const float *A, float *C, vDSP_Stride IC, vDSP_Length N);

#ifdef __cplusplus
}
#endif

#endif /* _VDSP_H_ */
