/* SPDX-License-Identifier: MPL-2.0 */
/* C100 differential probe: libsystem_m under directed rounding modes and
 * the fenv environment helpers (CANON Phase 1, arm64).
 * A lines: exact operations (bits, errno, flags must match).
 * B lines: transcendentals (checker allows a small ulp tolerance).
 * C lines: fenv environment state.
 * Same source runs on the host (golden) and in the guest. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <errno.h>
#include <fenv.h>
#include <float.h>

#undef isnan
#undef isinf
#undef isfinite
#undef isnormal
#undef signbit
#undef fpclassify
#undef rint
#undef nearbyint
#undef round
#undef trunc
#undef ceil
#undef floor
#undef lrint
#undef llrint
#undef lround
#undef llround
#undef sqrt
#undef fma
#undef fmod
#undef remainder
#undef pow
#undef exp
#undef log
#undef log10
#undef sin
#undef cos
#undef tan
#undef atan2
#undef hypot
#undef cbrt
#undef erf
#undef tgamma
#undef lgamma

extern int __fegetfltrounds(void);

static uint64_t db(double x) { uint64_t u; memcpy(&u, &x, 8); return u; }
static double df(uint64_t u) { double x; memcpy(&x, &u, 8); return x; }
static uint32_t fb(float x) { uint32_t u; memcpy(&u, &x, 4); return u; }
static float ff(uint32_t u) { float x; memcpy(&x, &u, 4); return x; }

static const uint64_t XD[] = {
	0x0000000000000000ULL, 0x8000000000000000ULL, 0x3fe0000000000000ULL,
	0xbfe0000000000000ULL, 0x3ff8000000000000ULL, 0xbff8000000000000ULL,
	0x4004000000000000ULL, 0xc004000000000000ULL, 0x3fdfffffffffffffULL,
	0x432fffffffffffffULL, 0x4330000000000001ULL, 0xc330000000000001ULL,
	0x7fefffffffffffffULL, 0xffefffffffffffffULL, 0x0000000000000001ULL,
	0x8000000000000001ULL, 0x7ff0000000000000ULL, 0xfff0000000000000ULL,
	0x7ff8000000000000ULL, 0x7ff0000000000001ULL, 0x3fd5555555555555ULL,
	0x400921fb54442d18ULL, 0xc00921fb54442d18ULL, 0x0010000000000000ULL,
	0x7fe0000000000000ULL, 0x3ff0000000000000ULL,
};
#define NXD (sizeof XD / sizeof XD[0])

static const uint32_t XF[] = {
	0x00000000U, 0x80000000U, 0x3f000000U, 0xbf000000U, 0x3fc00000U,
	0xbfc00000U, 0x40200000U, 0xc02000000U, 0x3f7fffffU, 0x4b7fffffU,
	0x4b800001U, 0x7f7fffffU, 0xff7fffffU, 0x00000001U, 0x80000001U,
	0x7f800000U, 0xff800000U, 0x7fc00000U, 0x7f800001U, 0x3eaaaaabU,
	0x40490fdbU, 0xc0490fdbU, 0x00800000U, 0x3f800000U,
};
#define NXF (sizeof XF / sizeof XF[0])

static volatile double vd;
static volatile float vf;
static volatile long double vl;
static int m;

static const int MODES[4] = { FE_TONEAREST, FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO };
static const char *MN[5] = { "N", "U", "D", "Z", "FZ" };

#define PRE() do { errno = 0; feclearexcept(FE_ALL_EXCEPT); } while (0)
#define FL() ((unsigned)fetestexcept(FE_ALL_EXCEPT))

static void out_d(const char *fn, uint64_t in, double r)
{
	printf("A %s %s %016llx %016llx e=%d f=%03x\n", fn, MN[m], (unsigned long long)in, (unsigned long long)db(r), errno, FL());
}
static void out_f(const char *fn, uint32_t in, float r)
{
	printf("A %s %s %08x %08x e=%d f=%03x\n", fn, MN[m], in, fb(r), errno, FL());
}
static void out_i(const char *fn, uint64_t in, long r)
{
	printf("A %s %s %016llx i=%ld e=%d f=%03x\n", fn, MN[m], (unsigned long long)in, r, errno, FL());
}
static void out_ll(const char *fn, uint64_t in, long long r)
{
	printf("A %s %s %016llx i=%lld e=%d f=%03x\n", fn, MN[m], (unsigned long long)in, r, errno, FL());
}
static void out_b(const char *fn, uint64_t in, double r)
{
	printf("B %s %s %016llx %016llx e=%d f=%03x\n", fn, MN[m], (unsigned long long)in, (unsigned long long)db(r), errno, FL());
}

int main(void)
{
	for (m = 0; m < 4; m++) {
		fesetround(MODES[m]);
		printf("C mode %s get=%x flt=%d\n", MN[m], fegetround(), __fegetfltrounds());
		for (unsigned i = 0; i < NXD; i++) {
			vd = df(XD[i]);
			PRE(); out_d("rint", XD[i], rint(vd));
			PRE(); out_d("nearbyint", XD[i], nearbyint(vd));
			PRE(); out_d("round", XD[i], round(vd));
			PRE(); out_d("trunc", XD[i], trunc(vd));
			PRE(); out_d("ceil", XD[i], ceil(vd));
			PRE(); out_d("floor", XD[i], floor(vd));
			PRE(); out_i("lrint", XD[i], lrint(vd));
			PRE(); out_i("lround", XD[i], lround(vd));
			PRE(); out_ll("llrint", XD[i], llrint(vd));
			PRE(); out_ll("llround", XD[i], llround(vd));
			vl = (long double)vd;
			PRE(); out_d("rintl", XD[i], (double)rintl(vl));
			PRE(); out_d("nearbyintl", XD[i], (double)nearbyintl(vl));
			PRE(); out_d("roundl", XD[i], (double)roundl(vl));
			PRE(); out_d("truncl", XD[i], (double)truncl(vl));
			PRE(); out_d("ceill", XD[i], (double)ceill(vl));
			PRE(); out_d("floorl", XD[i], (double)floorl(vl));
			PRE(); out_i("lrintl", XD[i], lrintl(vl));
			PRE(); out_i("lroundl", XD[i], lroundl(vl));
			PRE(); out_ll("llrintl", XD[i], llrintl(vl));
			PRE(); out_ll("llroundl", XD[i], llroundl(vl));
		}
		for (unsigned i = 0; i < NXF; i++) {
			vf = ff(XF[i]);
			PRE(); out_f("rintf", XF[i], rintf(vf));
			PRE(); out_f("nearbyintf", XF[i], nearbyintf(vf));
			PRE(); out_f("roundf", XF[i], roundf(vf));
			PRE(); out_f("truncf", XF[i], truncf(vf));
			PRE(); out_f("ceilf", XF[i], ceilf(vf));
			PRE(); out_f("floorf", XF[i], floorf(vf));
			PRE(); out_i("lrintf", XF[i], lrintf(vf));
			PRE(); out_i("lroundf", XF[i], lroundf(vf));
			PRE(); out_ll("llrintf", XF[i], llrintf(vf));
			PRE(); out_ll("llroundf", XF[i], llroundf(vf));
		}
		for (unsigned i = 0; i < NXD; i++) {
			double x = df(XD[i]);
			vd = x;
			PRE(); out_b("sqrt", XD[i], sqrt(vd));
			PRE(); out_b("fma", XD[i], fma(vd, 1.5, 0.25));
			PRE(); out_b("fmod", XD[i], fmod(vd, 3.0));
			PRE(); out_b("remainder", XD[i], remainder(vd, 3.0));
			PRE(); out_b("pow", XD[i], pow(fabs(vd), 1.5));
			PRE(); out_b("exp", XD[i], exp(vd));
			PRE(); out_b("log", XD[i], log(fabs(vd)));
			PRE(); out_b("log10", XD[i], log10(fabs(vd)));
			PRE(); out_b("sin", XD[i], sin(vd));
			PRE(); out_b("cos", XD[i], cos(vd));
			PRE(); out_b("tan", XD[i], tan(vd));
			PRE(); out_b("atan2", XD[i], atan2(vd, 2.0));
			PRE(); out_b("hypot", XD[i], hypot(vd, 3.0));
			PRE(); out_b("cbrt", XD[i], cbrt(vd));
			PRE(); out_b("erf", XD[i], erf(vd));
			PRE(); out_b("tgamma", XD[i], tgamma(fabs(vd) + 1.0));
			PRE(); out_b("lgamma", XD[i], lgamma(fabs(vd) + 1.0));
			PRE(); out_b("scalbn", XD[i], scalbn(vd, 3));
			PRE(); out_b("nextafter", XD[i], nextafter(vd, 1.0));
		}
		/* environment save/restore under this mode */
		{
			fenv_t env, held;
			fegetenv(&env);
			printf("C env %s fpcr=%016llx fpsr=%03llx\n", MN[m],
			    (unsigned long long)env.__fpcr & ~0x02000000ULL,
			    (unsigned long long)env.__fpsr & 0x9fULL);
			feraiseexcept(FE_INEXACT);
			printf("C raise-inexact %s test=%x\n", MN[m], fetestexcept(FE_ALL_EXCEPT));
			feholdexcept(&held);
			printf("C hold %s flags=%x get=%x\n", MN[m], fetestexcept(FE_ALL_EXCEPT), fegetround());
			fesetenv(&env);
			printf("C setenv %s flags=%x get=%x\n", MN[m], fetestexcept(FE_ALL_EXCEPT), fegetround());
			feclearexcept(FE_ALL_EXCEPT);
			feraiseexcept(FE_INVALID);
			feupdateenv(&env);
			printf("C updateenv %s flags=%x get=%x\n", MN[m], fetestexcept(FE_ALL_EXCEPT), fegetround());
			feclearexcept(FE_ALL_EXCEPT);
			printf("C fflush-raise %s rc=%d test=%x\n", MN[m], feraiseexcept(FE_FLUSHTOZERO), fetestexcept(FE_ALL_EXCEPT));
			feclearexcept(FE_ALL_EXCEPT);
			fexcept_t ex = 0;
			feraiseexcept(FE_UNDERFLOW);
			fegetexceptflag(&ex, FE_ALL_EXCEPT);
			feclearexcept(FE_ALL_EXCEPT);
			printf("C fflush-set rc=%d test=%x\n", fesetexceptflag(&ex, FE_ALL_EXCEPT), fetestexcept(FE_ALL_EXCEPT));
			fesetexceptflag(&ex, FE_FLUSHTOZERO);
			printf("C fflush-setonly test=%x\n", fetestexcept(FE_ALL_EXCEPT));
			feclearexcept(FE_ALL_EXCEPT);
		}
	}
	fesetround(FE_TONEAREST);
	/* denormal mode environment */
	{
		fenv_t env;
		m = 4;
		fesetenv(FE_DFL_DISABLE_DENORMS_ENV);
		fegetenv(&env);
		printf("C dfl-denorms fpcr=%016llx\n", (unsigned long long)env.__fpcr & ~0x02000000ULL);
		vd = df(0x0000000000000001ULL);
		PRE(); out_d("dn-sqrt", 0x0000000000000001ULL, sqrt(vd));
		PRE(); out_d("dn-fmod", 0x0000000000000001ULL, fmod(1.0, vd));
		PRE(); out_d("dn-log", 0x0000000000000001ULL, log(vd));
		PRE(); out_d("dn-sin", 0x0000000000000001ULL, sin(vd));
		PRE(); out_d("dn-mul", 0x0000000000000001ULL, vd * vd);
		fesetenv(FE_DFL_ENV);
		fegetenv(&env);
		printf("C dfl fpcr=%016llx\n", (unsigned long long)env.__fpcr & ~0x02000000ULL);
	}
	printf("C end\n");
	return 0;
}
