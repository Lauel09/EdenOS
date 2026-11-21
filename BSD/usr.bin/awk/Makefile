# Ported from Apple open-source awk (one-true-awk, Lucent/BSD license retained
# in LICENSE and source headers).  Generated parser/table files are shipped.
SUBDIR =
PROG = awk
# bsd.sys.mk appends -Werror after CFLAGS, so -Wno-error above is not enough;
# Apple builds one-true-awk without -Werror.  Same as sw_vers.
MK_WERROR = no
SRCS = b.c main.c parse.c proctab.c tran.c lib.c run.c lex.c awkgram.tab.c collate_lookup.c
CSTD = c99
CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
         -Wno-nullability-completeness -Wno-error
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
          -fuse-ld=${LD} -lm

all: to-sysroot
to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/

.include <bsd.prog.mk>
