/*
 * arm64 long double entry points for libsystem_m.
 *
 * On Darwin arm64, long double is double (sizeof 8, LDBL_MANT_DIG 53;
 * host probe).  Most *l symbols are already weak aliases of their double
 * twins in msun's double sources (the LDBL_MANT_DIG == 53 paths).  This
 * file, built only for arm64, supplies the rest: aliases whose *l form
 * lived in a separate long double source, and the classification helpers
 * whose msun sources use quad-layout bit unions.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Bit-test classification (no FP compares, so sNaN inputs raise no
 * FE_INVALID, matching macOS; __isnormal is true for finite nonzero
 * values including denormals). Host probe: tools/tests/C61-probe.c. */
static int a_d_isnan(double x) { uint64_t u; memcpy(&u, &x, 8); return (u & 0x7ff0000000000000ULL) == 0x7ff0000000000000ULL && (u & 0x000fffffffffffffULL); }
static int a_d_isfinite(double x) { uint64_t u; memcpy(&u, &x, 8); return (u & 0x7ff0000000000000ULL) != 0x7ff0000000000000ULL; }
static int a_d_isnormal(double x) { uint64_t u; memcpy(&u, &x, 8); return (u & 0x7fffffffffffffffULL) != 0 && (u & 0x7ff0000000000000ULL) != 0x7ff0000000000000ULL; }
static int a_d_signbit(double x) { uint64_t u; memcpy(&u, &x, 8); return (int)(u >> 63); }
static int a_f_isnan(float x) { uint32_t u; memcpy(&u, &x, 4); return (u & 0x7f800000U) == 0x7f800000U && (u & 0x007fffffU); }
static int a_f_isfinite(float x) { uint32_t u; memcpy(&u, &x, 4); return (u & 0x7f800000U) != 0x7f800000U; }
static int a_f_isnormal(float x) { uint32_t u; memcpy(&u, &x, 4); return (u & 0x7fffffffU) != 0 && (u & 0x7f800000U) != 0x7f800000U; }
static int a_f_signbit(float x) { uint32_t u; memcpy(&u, &x, 4); return (int)(u >> 31); }

/* Classification helpers (msun s_isfinite/s_isnan/s_isnormal/s_signbit
 * dropped on arm64: their IEEEl2bits unions assume ld80/ld128). */
int __isfinite(double x) { return a_d_isfinite(x); }
int __isfinitef(float x) { return a_f_isfinite(x); }
int __isfinitel(long double x) { return a_d_isfinite((double)x); }

int isnan(double x) { return a_d_isnan(x); }
int isnanf(float x) { return a_f_isnan(x); }
int __isnanf(float x) { return a_f_isnan(x); }
int __isnanl(long double x) { return a_d_isnan((double)x); }

int __isnormal(double x) { return a_d_isnormal(x); }
int __isnormalf(float x) { return a_f_isnormal(x); }
int __isnormall(long double x) { return a_d_isnormal((double)x); }

int __signbit(double x) { return a_d_signbit(x); }
int __signbitf(float x) { return a_f_signbit(x); }
int __signbitl(long double x) { return a_d_signbit((double)x); }

/* *l aliases of the double functions (same address on macOS arm64). */
__strong_reference(carg, cargl);
__strong_reference(ccosh, ccoshl);
__strong_reference(ccos, ccosl);
__strong_reference(cimag, cimagl);
__strong_reference(conj, conjl);
__strong_reference(copysign, copysignl);
__strong_reference(cpow, cpowl);
__strong_reference(creal, creall);
__strong_reference(csinh, csinhl);
__strong_reference(csin, csinl);
__strong_reference(ctanh, ctanhl);
__strong_reference(ctan, ctanl);
__strong_reference(fabs, fabsl);
__strong_reference(ilogb, ilogbl);
__strong_reference(llrint, llrintl);
__strong_reference(lrint, lrintl);
__strong_reference(modf, modfl);
__strong_reference(lround, lroundl);
__strong_reference(llround, llroundl);
