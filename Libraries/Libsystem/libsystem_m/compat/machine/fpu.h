/* FreeBSD <machine/fpu.h> constants amd64/fenv.c needs: the power-on x87
 * control word and SSE MXCSR (all exceptions masked, round to nearest). */
#ifndef _COMPAT_MACHINE_FPU_H_
#define _COMPAT_MACHINE_FPU_H_
#define	__INITIAL_FPUCW__	0x037F
#define	__INITIAL_MXCSR__	0x1F80
#endif
