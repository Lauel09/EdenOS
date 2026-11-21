# W3 userland sprint: stage every built /usr/bin tool into the private sysroot.
# Apple installs these in /usr/bin (host probe: /usr/bin/{grep,head,sed,...});
# a few legacy Makefiles still copied to /bin and are fixed individually.
# Skip tools with their own copyprog rule: two cp -f of one file race under -j.
.if defined(PROG) && !target(to-sysroot) && !target(copyprog)
all: to-sysroot
to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/usr/bin
	cp -f ${PROG} ${SYSROOT_DIR}/usr/bin/
.endif

# FreeBSD-derived Makefiles pin CSTD=c99.  Apple builds text_cmds/file_cmds with
# Xcode's default GNU C dialect, and Apple's sys/_types/_va_list.h plus clang's
# stdarg.h both typedef va_list (legal since C11, a -Werror'd warning in c99).
.if defined(CSTD) && ${CSTD} == "c99"
CSTD=	gnu17
.endif
