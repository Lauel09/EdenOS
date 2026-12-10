/* FreeBSD lib/libc/include/fpmath.h (little-endian x86_64 subset). */
#ifndef _FPMATH_
#define _FPMATH_
#include <sys/endian.h>
#include <stdint.h>
#include "_fpmath.h"

#ifndef _IEEE_WORD_ORDER
#define	_IEEE_WORD_ORDER	_BYTE_ORDER
#endif

union IEEEf2bits {
	float	f;
	struct {
		unsigned int	man	:23;
		unsigned int	exp	:8;
		unsigned int	sign	:1;
	} bits;
};

#define	DBL_MANH_SIZE	20
#define	DBL_MANL_SIZE	32

union IEEEd2bits {
	double	d;
	struct {
		unsigned int	manl	:32;
		unsigned int	manh	:20;
		unsigned int	exp	:11;
		unsigned int	sign	:1;
	} bits;
};
#endif
