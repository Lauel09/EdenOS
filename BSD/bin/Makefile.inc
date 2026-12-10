# W3 userland sprint: stage every built /bin tool into the private sysroot.
# Several Makefiles carry their own to-sysroot rule; only supply one when
# absent, so the existing behaviour is unchanged.
.if defined(PROG) && !target(to-sysroot)
all: to-sysroot
to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/bin
	cp -f ${PROG} ${SYSROOT_DIR}/bin/
.endif
