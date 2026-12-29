CC := ${HOST_CC}
AR := ${HOST_AR}
CFLAGS += -I${.CURDIR} -I${.CURDIR}/../include -I${.CURDIR}/../include/sys \
	  -D__APPLE_CPP__ -D__LITTLE_ENDIAN__ -Wno-error
SRCS =	ctf_create.c \
	ctf_decl.c \
	ctf_error.c \
	ctf_hash.c \
	ctf_labels.c \
	ctf_lib.c \
	ctf_lookup.c \
	ctf_open.c \
	ctf_subr.c \
	ctf_types.c \
	ctf_util.c \
	fls.c

# The bundled qsort_r() takes a comparator-last thunk and clashes with the
# system qsort_r() on Darwin.  Linux libc has no BSD-compatible qsort_r() for
# array.c, so build the fallback there.
.if "${.MAKE.OS}" != "Darwin"
SRCS += qsort.c
.endif
OBJS = ${SRCS:%.c=%.o}

all: ${TOOLCHAIN}/usr/lib/libctf.a

${TOOLCHAIN}/usr/lib/libctf.a: ${OBJS}
	${HOST_AR} rcs ${.TARGET} ${.ALLSRC}

