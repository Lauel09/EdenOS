/*
 * Public floating-point environment API with macOS's x86_64 ABI (fenv.h in
 * this directory).  x87 and SSE state are kept in step, as on macOS: the
 * x87 control word holds rounding/masks for long double, MXCSR for SSE.
 * msun keeps its own FreeBSD-layout copies privately (msun_compat.h).
 */
#include "fenv.h"

#if defined(__arm64__)
/* arm64: Apple fenv_t layout (host SDK fenv.h); flag/round semantics as
 * FreeBSD aarch64 fenv.h on FPSR/FPCR. Host probes (arm64): feraiseexcept
 * only sets FPSR bits; feholdexcept leaves FPCR unchanged; an invalid
 * fesetround argument is returned unchanged. */
const fenv_t _FE_DFL_ENV = { 0, 0 };
const fenv_t _FE_DFL_DISABLE_DENORMS_ENV = { 0, 0x01000000 };

static inline unsigned long long get_fpsr(void) { unsigned long long r; __asm__ volatile("mrs %0, fpsr" : "=r"(r)); return r; }
static inline void set_fpsr(unsigned long long v) { __asm__ volatile("msr fpsr, %0" : : "r"(v)); }
static inline unsigned long long get_fpcr(void) { unsigned long long r; __asm__ volatile("mrs %0, fpcr" : "=r"(r)); return r; }
static inline void set_fpcr(unsigned long long v) { __asm__ volatile("msr fpcr, %0" : : "r"(v)); }

int
feclearexcept(int excepts)
{
	set_fpsr(get_fpsr() & ~(unsigned long long)excepts);
	return 0;
}

int
fegetexceptflag(fexcept_t *flagp, int excepts)
{
	*flagp = (fexcept_t)(get_fpsr() & (unsigned long long)excepts);
	return 0;
}

int
fesetexceptflag(const fexcept_t *flagp, int excepts)
{
	unsigned long long r = get_fpsr();

	r &= ~(unsigned long long)excepts;
	r |= *flagp & excepts;
	set_fpsr(r);
	return 0;
}

int
feraiseexcept(int excepts)
{
	/* Host probe (tools/tests/C61-probe.c): raising FE_OVERFLOW or
	 * FE_UNDERFLOW also raises FE_INEXACT on macOS arm64. */
	if (excepts & (FE_OVERFLOW | FE_UNDERFLOW))
		excepts |= FE_INEXACT;
	set_fpsr(get_fpsr() | (unsigned long long)excepts);
	return 0;
}

int
fetestexcept(int excepts)
{
	return (int)(get_fpsr() & (unsigned long long)excepts);
}

int
fegetround(void)
{
	return (int)(get_fpcr() & FE_TOWARDZERO);
}

int
fesetround(int round)
{
	unsigned long long r;

	if (round & ~FE_TOWARDZERO)
		return round;
	r = get_fpcr();
	r &= ~(unsigned long long)FE_TOWARDZERO;
	r |= (unsigned long long)round;
	set_fpcr(r);
	return 0;
}

int
fegetenv(fenv_t *envp)
{
	envp->__fpsr = get_fpsr();
	envp->__fpcr = get_fpcr();
	return 0;
}

int
fesetenv(const fenv_t *envp)
{
	set_fpsr(envp->__fpsr);
	set_fpcr(envp->__fpcr);
	return 0;
}

int
feholdexcept(fenv_t *envp)
{
	fegetenv(envp);
	feclearexcept(FE_ALL_EXCEPT);
	return 0;
}

int
feupdateenv(const fenv_t *envp)
{
	int raised = fetestexcept(FE_ALL_EXCEPT);

	fesetenv(envp);
	feraiseexcept(raised);
	return 0;
}
#else /* !__arm64__ */

#define MXCSR_FLAGS_SHIFT	0
#define MXCSR_MASKS_SHIFT	7
#define MXCSR_ROUND_SHIFT	3	/* x87 RC is bits 10-11, MXCSR RC 13-14 */

const fenv_t _FE_DFL_ENV = { 0x037f, 0x0000, 0x1f80, { 0 } };
const fenv_t _FE_DFL_DISABLE_SSE_DENORMS_ENV = { 0x037f, 0x0000, 0x1f80 | 0x8040, { 0 } };

struct x87env {			/* fnstenv/fldenv 32-bit protected-mode image */
	unsigned short control, r0, status, r1, tag, r2;
	unsigned int others[4];
};

static inline unsigned int get_mxcsr(void) { unsigned int m; __asm__ volatile("stmxcsr %0" : "=m"(m)); return m; }
static inline void set_mxcsr(unsigned int m) { __asm__ volatile("ldmxcsr %0" : : "m"(m)); }
static inline unsigned short get_cw(void) { unsigned short c; __asm__ volatile("fnstcw %0" : "=m"(c)); return c; }
static inline void set_cw(unsigned short c) { __asm__ volatile("fldcw %0" : : "m"(c)); }
static inline unsigned short get_sw(void) { unsigned short s; __asm__ volatile("fnstsw %0" : "=m"(s)); return s; }
static inline void get_x87env(struct x87env *e) { __asm__ volatile("fnstenv %0" : "=m"(*e)); }
static inline void set_x87env(const struct x87env *e) { __asm__ volatile("fldenv %0" : : "m"(*e)); }

static void
set_x87_status(int excepts, int values)
{
	struct x87env e;

	get_x87env(&e);
	e.status = (unsigned short)((e.status & ~excepts) | (values & excepts));
	set_x87env(&e);
}

int
feclearexcept(int excepts)
{
	excepts &= FE_ALL_EXCEPT;
	set_x87_status(excepts, 0);
	set_mxcsr(get_mxcsr() & ~(unsigned int)excepts);
	return 0;
}

int
fegetexceptflag(fexcept_t *flagp, int excepts)
{
	*flagp = (fexcept_t)((get_sw() | get_mxcsr()) & excepts & FE_ALL_EXCEPT);
	return 0;
}

int
fesetexceptflag(const fexcept_t *flagp, int excepts)
{
	excepts &= FE_ALL_EXCEPT;
	set_x87_status(excepts, *flagp);
	set_mxcsr((get_mxcsr() & ~(unsigned int)excepts) | (*flagp & excepts));
	return 0;
}

int
feraiseexcept(int excepts)
{
	fexcept_t f = (fexcept_t)(excepts & FE_ALL_EXCEPT);

	/* Same macOS semantics as the arm64 path above (host probe there). */
	if (excepts & (FE_OVERFLOW | FE_UNDERFLOW))
		f |= FE_INEXACT;
	fesetexceptflag(&f, excepts);
	__asm__ volatile("fwait");
	return 0;
}

int
fetestexcept(int excepts)
{
	return (get_sw() | get_mxcsr()) & excepts & FE_ALL_EXCEPT;
}

int
fegetround(void)
{
	return get_cw() & 0x0c00;
}

int
fesetround(int round)
{
	if (round & ~0x0c00)
		return -1;
	set_cw((unsigned short)((get_cw() & ~0x0c00) | round));
	set_mxcsr((get_mxcsr() & ~(0x0c00u << MXCSR_ROUND_SHIFT)) |
	    ((unsigned int)round << MXCSR_ROUND_SHIFT));
	return 0;
}

int
fegetenv(fenv_t *envp)
{
	envp->__control = get_cw();
	envp->__status = get_sw();
	envp->__mxcsr = get_mxcsr();
	for (int i = 0; i < 8; i++)
		envp->__reserved[i] = 0;
	return 0;
}

int
fesetenv(const fenv_t *envp)
{
	struct x87env e;

	get_x87env(&e);
	e.control = envp->__control;
	e.status = envp->__status;
	set_x87env(&e);
	set_mxcsr(envp->__mxcsr);
	return 0;
}

int
feholdexcept(fenv_t *envp)
{
	fegetenv(envp);
	feclearexcept(FE_ALL_EXCEPT);
	set_cw(get_cw() | FE_ALL_EXCEPT);	/* mask all x87 exceptions */
	set_mxcsr(get_mxcsr() | (FE_ALL_EXCEPT << MXCSR_MASKS_SHIFT));
	return 0;
}

int
feupdateenv(const fenv_t *envp)
{
	int raised = fetestexcept(FE_ALL_EXCEPT);

	fesetenv(envp);
	feraiseexcept(raised);
	return 0;
}

#endif /* __arm64__ */
