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

/* Classification helpers (msun s_isfinite/s_isnan/s_isnormal/s_signbit
 * dropped on arm64: their IEEEl2bits unions assume ld80/ld128). */
int __isfinite(double x) { return __builtin_isfinite(x); }
int __isfinitef(float x) { return __builtin_isfinite(x); }
int __isfinitel(long double x) { return __builtin_isfinite(x); }

int isnan(double x) { return __builtin_isnan(x); }
int isnanf(float x) { return __builtin_isnan(x); }
int __isnanf(float x) { return __builtin_isnan(x); }
int __isnanl(long double x) { return __builtin_isnan(x); }

int __isnormal(double x) { return __builtin_isnormal(x); }
int __isnormalf(float x) { return __builtin_isnormal(x); }
int __isnormall(long double x) { return __builtin_isnormal(x); }

int __signbit(double x) { return __builtin_signbit(x); }
int __signbitf(float x) { return __builtin_signbit(x); }
int __signbitl(long double x) { return __builtin_signbit(x); }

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
