/*
 * Prefix header for building FreeBSD msun on Darwin (libsystem_m).
 * Supplies the FreeBSD <sys/cdefs.h> and <machine/_types.h> pieces msun uses.
 */
#ifndef _MSUN_COMPAT_H_
#define _MSUN_COMPAT_H_
#include <sys/cdefs.h>

/* FreeBSD's __CONCAT expands its arguments first (math_private.h pastes
 * LDBL_MANT_DIG into a hex-float literal); Darwin's does not. */
#undef __CONCAT
#define __CONCAT1(x, y)		x ## y
#define __CONCAT(x, y)		__CONCAT1(x, y)

/* Standards visibility as FreeBSD spells it; msun's math.h is gated on it. */
#define __ISO_C_VISIBLE		2011
#define __POSIX_VISIBLE		200809
#define __XSI_VISIBLE		700
#ifndef __BSD_VISIBLE
#define __BSD_VISIBLE		1
#endif

#ifndef __always_inline
#define __always_inline		__inline __attribute__((__always_inline__))
#endif
/* Mach-O aliases: a second global name for the same function. */
#undef __weak_reference
#undef __strong_reference
#define __msun_alias(sym, alias)					\
	__asm__(".globl _" #alias "\n\t.set _" #alias ", _" #sym)
#define __weak_reference(sym, alias)	__msun_alias(sym, alias)
#define __strong_reference(sym, alias)	__msun_alias(sym, alias)
#if defined(C61_NO_ALIASES) || defined(C85_NO_ALIASES)
#undef __msun_alias
#define __msun_alias(sym, alias)
#endif

#define __GNUCLIKE_ASM		3
#ifndef __predict_false
#define __predict_false(e)	__builtin_expect(!!(e), 0)
#define __predict_true(e)	__builtin_expect(!!(e), 1)
#endif
#include <limits.h>
#define __INT_MAX		INT_MAX
#define __INT_MIN		INT_MIN

/* x86_64 evaluates in SSE: FLT_EVAL_METHOD 0. */
typedef double	__double_t;
typedef float	__float_t;

/* msun's out-of-line fenv functions use FreeBSD's fenv_t layout and are
 * called by msun itself (mixed with its inline ones).  Keep them private;
 * apple_fenv.c exports the public API with Apple's fenv_t. */
#ifndef APPLE_FENV_IMPL
#define fegetenv		__msun_fegetenv
#define feholdexcept		__msun_feholdexcept
#define fesetexceptflag		__msun_fesetexceptflag
#define feraiseexcept		__msun_feraiseexcept
#define feupdateenv		__msun_feupdateenv
#define feenableexcept		__msun_feenableexcept
#define fedisableexcept		__msun_fedisableexcept
#define __fe_dfl_env		__msun_fe_dfl_env
#define fegetround		__msun_fegetround
#define fesetround		__msun_fesetround
#define feclearexcept		__msun_feclearexcept
#define fegetexceptflag		__msun_fegetexceptflag
#define fetestexcept		__msun_fetestexcept
#define fesetenv		__msun_fesetenv
#define fegetexcept		__msun_fegetexcept
#endif
#endif
