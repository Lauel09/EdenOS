# W3 userland sprint: stage every built /usr/bin tool into the private sysroot.
# Apple installs these in /usr/bin (host probe: /usr/bin/{grep,head,sed,...});
# a few legacy Makefiles still copied to /bin and are fixed individually.
.if defined(PROG) && !target(to-sysroot)
all: to-sysroot
to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/
.endif
