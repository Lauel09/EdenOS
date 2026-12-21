/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __VFORCE_H
#define __VFORCE_H

#ifdef __cplusplus
extern "C" {
#endif

/* Double-precision vector elementary functions (libvMisc.dylib) */
void vvexp(double * /* z */, const double * /* x */, const int * /* n */);
void vvexp2(double * /* z */, const double * /* x */, const int * /* n */);
void vvexpm1(double * /* z */, const double * /* x */, const int * /* n */);
void vvlog(double * /* z */, const double * /* x */, const int * /* n */);
void vvlog2(double * /* z */, const double * /* x */, const int * /* n */);
void vvlog10(double * /* z */, const double * /* x */, const int * /* n */);
void vvlog1p(double * /* z */, const double * /* x */, const int * /* n */);
void vvsin(double * /* z */, const double * /* x */, const int * /* n */);
void vvcos(double * /* z */, const double * /* x */, const int * /* n */);
void vvtan(double * /* z */, const double * /* x */, const int * /* n */);
void vvsincos(double * /* z_sin */, double * /* y_cos */, const double * /* x */, const int * /* n */);
void vvasin(double * /* z */, const double * /* x */, const int * /* n */);
void vvacos(double * /* z */, const double * /* x */, const int * /* n */);
void vvatan(double * /* z */, const double * /* x */, const int * /* n */);
void vvatan2(double * /* z */, const double * /* y */, const double * /* x */, const int * /* n */);
void vvsinh(double * /* z */, const double * /* x */, const int * /* n */);
void vvcosh(double * /* z */, const double * /* x */, const int * /* n */);
void vvtanh(double * /* z */, const double * /* x */, const int * /* n */);
void vvasinh(double * /* z */, const double * /* x */, const int * /* n */);
void vvacosh(double * /* z */, const double * /* x */, const int * /* n */);
void vvatanh(double * /* z */, const double * /* x */, const int * /* n */);
/* Note: vvpow(z, y, x, n) computes z[i] = pow(x[i], y[i]) per Apple vForce ABI */
void vvpow(double * /* z */, const double * /* y */, const double * /* x */, const int * /* n */);
void vvpows(double * /* z */, const double * /* y_scalar */, const double * /* x */, const int * /* n */);
void vvcbrt(double * /* z */, const double * /* x */, const int * /* n */);
void vvsqrt(double * /* z */, const double * /* x */, const int * /* n */);
void vvrsqrt(double * /* z */, const double * /* x */, const int * /* n */);
void vvfabs(double * /* z */, const double * /* x */, const int * /* n */);
void vvceil(double * /* z */, const double * /* x */, const int * /* n */);
void vvfloor(double * /* z */, const double * /* x */, const int * /* n */);
void vvfmod(double * /* z */, const double * /* x */, const double * /* y */, const int * /* n */);
void vvcopysign(double * /* z */, const double * /* x */, const double * /* y */, const int * /* n */);
void vvrec(double * /* z */, const double * /* x */, const int * /* n */);
void vvdiv(double * /* z */, const double * /* x */, const double * /* y */, const int * /* n */);
void vvint(double * /* z */, const double * /* x */, const int * /* n */);
void vvnint(double * /* z */, const double * /* x */, const int * /* n */);

/* Single-precision vector elementary functions (libvMisc.dylib) */
void vvexpf(float * /* z */, const float * /* x */, const int * /* n */);
void vvexp2f(float * /* z */, const float * /* x */, const int * /* n */);
void vvexpm1f(float * /* z */, const float * /* x */, const int * /* n */);
void vvlogf(float * /* z */, const float * /* x */, const int * /* n */);
void vvlog2f(float * /* z */, const float * /* x */, const int * /* n */);
void vvlog10f(float * /* z */, const float * /* x */, const int * /* n */);
void vvlog1pf(float * /* z */, const float * /* x */, const int * /* n */);
void vvsinf(float * /* z */, const float * /* x */, const int * /* n */);
void vvcosf(float * /* z */, const float * /* x */, const int * /* n */);
void vvtanf(float * /* z */, const float * /* x */, const int * /* n */);
void vvsincosf(float * /* z_sin */, float * /* y_cos */, const float * /* x */, const int * /* n */);
void vvasinf(float * /* z */, const float * /* x */, const int * /* n */);
void vvacosf(float * /* z */, const float * /* x */, const int * /* n */);
void vvatanf(float * /* z */, const float * /* x */, const int * /* n */);
void vvatan2f(float * /* z */, const float * /* y */, const float * /* x */, const int * /* n */);
void vvsinhf(float * /* z */, const float * /* x */, const int * /* n */);
void vvcoshf(float * /* z */, const float * /* x */, const int * /* n */);
void vvtanhf(float * /* z */, const float * /* x */, const int * /* n */);
void vvasinhf(float * /* z */, const float * /* x */, const int * /* n */);
void vvacoshf(float * /* z */, const float * /* x */, const int * /* n */);
void vvatanhf(float * /* z */, const float * /* x */, const int * /* n */);
void vvpowf(float * /* z */, const float * /* y */, const float * /* x */, const int * /* n */);
void vvpowsf(float * /* z */, const float * /* y_scalar */, const float * /* x */, const int * /* n */);
void vvcbrtf(float * /* z */, const float * /* x */, const int * /* n */);
void vvsqrtf(float * /* z */, const float * /* x */, const int * /* n */);
void vvrsqrtf(float * /* z */, const float * /* x */, const int * /* n */);
void vvfabsf(float * /* z */, const float * /* x */, const int * /* n */);
void vvceilf(float * /* z */, const float * /* x */, const int * /* n */);
void vvfloorf(float * /* z */, const float * /* x */, const int * /* n */);
void vvfmodf(float * /* z */, const float * /* x */, const float * /* y */, const int * /* n */);
void vvcopysignf(float * /* z */, const float * /* x */, const float * /* y */, const int * /* n */);
void vvrecf(float * /* z */, const float * /* x */, const int * /* n */);
void vvdivf(float * /* z */, const float * /* x */, const float * /* y */, const int * /* n */);
void vvintf(float * /* z */, const float * /* x */, const int * /* n */);
void vvnintf(float * /* z */, const float * /* x */, const int * /* n */);

#ifdef __cplusplus
}
#endif

#endif /* __VFORCE_H */
