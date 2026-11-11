/* FreeBSD <sys/endian.h> names msun uses, from Darwin's <machine/endian.h>. */
#ifndef _COMPAT_SYS_ENDIAN_H_
#define _COMPAT_SYS_ENDIAN_H_
#include <machine/endian.h>
#ifndef _BYTE_ORDER
#define _BYTE_ORDER	__DARWIN_BYTE_ORDER
#define _LITTLE_ENDIAN	__DARWIN_LITTLE_ENDIAN
#define _BIG_ENDIAN	__DARWIN_BIG_ENDIAN
#endif
#endif
