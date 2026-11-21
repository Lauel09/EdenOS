
MK_WERROR = no		# the CommonCrypto MD5 shim uses deprecated CC_MD5*
PROG =	sort
SRCS =	bwstring.c coll.c file.c mem.c radixsort.c sort.c vsort.c

sort.1: sort.1.in
	sed ${MAN_SUB} ${.ALLSRC} >${.TARGET}

CLEANFILES += sort.1

# FreeBSD sort uses a few FreeBSD-only mmap/pthread names; map them onto the
# Apple SDK equivalents (Apple: text_cmds/sort uses the same POSIX primitives).
CFLAGS += -DSORT_THREADS -pthread -I${.CURDIR} \
	-DMAP_NOCORE=0 -DMAP_NOSYNC=0 \
	-DPTHREAD_DETACHED=PTHREAD_CREATE_DETACHED \
	-DPTHREAD_MUTEX_ADAPTIVE_NP=PTHREAD_MUTEX_DEFAULT \
	-Dpthread_yield=sched_yield \
	'-D__packed=__attribute__((packed))'
MAN_SUB += -e 's|%%THREADS%%||g'

.include <bsd.prog.mk>
