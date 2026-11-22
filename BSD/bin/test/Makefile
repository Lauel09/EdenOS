MK_TESTS = no
CFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -Wno-nullability-completeness
LDFLAGS = --sysroot=${RAVYN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} \
        -fuse-ld=${LD}
.export CFLAGS LDFLAGS MK_TESTS

.include <src.opts.mk>

SUBDIR =
PROG=	test
LINKS=	${BINDIR}/test ${BINDIR}/[
MLINKS=	test.1 [.1

# A9: the private-sysroot build path (to-sysroot) must create the same `[`
# link as world's LINKS rule; without it shell scripts using `[` (e.g. man(1))
# fail with "[: not found" in the guest.  Apple ships /bin/[ -> /bin/test.
all: to-sysroot

to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/bin
	cp -f ${PROG} ${SYSROOT_DIR}/bin/
	ln -sf test ${SYSROOT_DIR}/bin/[

.include <bsd.prog.mk>
