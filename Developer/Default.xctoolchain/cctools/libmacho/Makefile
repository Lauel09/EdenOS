CC := ${HOST_CC}
SRCS = arch.c get_end.c getsecbyname.c getsegbyname.c i386_swap.c \
	slot_name.c swap.c
OBJS = ${SRCS:%.c=%.o}
INCDIRS != find ${.CURDIR}/../include -name foreign -prune -o -type d -print | sort
GLOBAL_INC = ${DEVEL}/Default.xctoolchain/include
CFLAGS := ${INCDIRS:S,^,-I,} \
	  -I${DEVEL}/Default.xctoolchain/dtrace_ctf/include \
	  ${CFLAGS:N-I${GLOBAL_INC}} -idirafter ${GLOBAL_INC}

all: ${TOOLCHAIN}/usr/lib/libmacho.a

${TOOLCHAIN}/usr/lib/libmacho.a: ${OBJS}
	${HOST_AR} rcs ${.TARGET} ${OBJS}
