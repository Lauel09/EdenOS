SUBDIR =
PROG= launchd

# When built standalone (not via top-level bmake), compute SDK path.
.if !defined(EDEN_SDKROOT)
EDEN_SDKROOT = ${.CURDIR}/../../../Developer/EdenOS.sdk
.endif

.PATH: .
.PATH: ${.CURDIR}
.PATH: ${.CURDIR}/support
.PATH: ${.CURDIR}/uuid
.PATH: ${.CURDIR}/init

MK_PIE= no
BASE_INCLUDE=  -I. -I${.CURDIR} -I${.CURDIR}/init -I${.CURDIR}/../../include/apple
BASE_INCLUDE+= -I${.CURDIR}/../../sys
.if defined(MACHINE_INCLUDES) && !empty(MACHINE_INCLUDES)
BASE_INCLUDE+= -I${MACHINE_INCLUDES}
.endif
DEFINES= -D__APPLE__ -fblocks -DLIBC_NO_LIBCRASHREPORTERCLIENT -DPRIVATE
MIG_FLAGS= ${BASE_INCLUDE} -I${EDEN_SDKROOT}/usr/include ${DEFINES}
#override default CFLAGS
# Do NOT add -target/-arch x86_64 here: with SDKROOT and MACOSX_DEPLOYMENT_TARGET both
# in the environment, clang aborts with "conflicting deployment targets ... present in
# environment" even when the values are equal (reproduced with the ravynOS toolchain
# clang at build/.../Default.xctoolchain/usr/bin/clang). The toolchain's default target
# is x86_64-apple-darwin, so --sysroot + -mmacos-version-min (the house pattern used by
# BSD/sbin/mount_hfs) yields x86_64 objects without the conflict.
CFLAGS= ${MIG_FLAGS}  -D__MigTypeCheck -nostdinc --sysroot=${EDEN_SDKROOT} -mmacos-version-min=${MACOS_VERSION_MIN} -isystem ${EDEN_SDKROOT}/usr/include -include ${.CURDIR}/../../include/sys/mach/availability_stub.h
CFLAGS+= -I${.CURDIR}/../../contrib/openbsm -I${.CURDIR}/../../lib/liblaunch -I${.CURDIR}/../../../BSD/old-launchd/liblaunch
CFLAGS+= -fPIC -DHAVE_INTTYPES_H
# The SDK now ships sandbox.h/quarantine.h, but the declarations launchd uses
# (SANDBOX_NAMED, qtn_proc_init_with_data) are not in this ABI yet.  The
# pre-D9b binary was built before those headers existed; keep the same features
# off so launchd still builds.
CFLAGS+= -DHAVE_SANDBOX=0 -DHAVE_QUARANTINE=0

DEBUG_FLAGS+= -g -O0
MK_WERROR=no

# Apple's launchd is dynamically linked (dyld + /usr/lib/libSystem.B.dylib);
# a static link can't resolve the libSystem.B.tbd umbrella at all.
# libSystem.B.dylib is a partial umbrella that does not re-export liblaunch/
# libxpc, and ld64 refuses direct linking against those umbrella-only dylibs.
# libSystem.B.dylib in sysroot has been patched with LC_REEXPORT_DYLIB entries
# for liblaunch.dylib and libxpc.dylib; libdyld.dylib has been patched to load
# both and to clear MH_TWOLEVEL. launchd is linked with -flat_namespace so
# dyld resolves _vproc_*/_xpc_* symbols from the re-exported libraries at boot.
.if defined(SYSROOT_DIR) && !empty(SYSROOT_DIR)
LDFLAGS+= -L${SYSROOT_DIR}/usr/lib -L${SYSROOT_DIR}/usr/lib/system
.endif
LDFLAGS+= -lSystem -Wl,-flat_namespace -undefined dynamic_lookup
# runtime.c's 128-bit timebase division emits ___udivti3; libSystem does not
# export it, so use the real clang runtime like Apple's own binaries do.
LDADD+= ${EDEN_SDKROOT}/usr/lib/libclang_rt.osx.a

helper.h: ${.CURDIR}/helper.defs
	mig ${MIG_FLAGS} -user /dev/null -server /dev/null -header helper.h \
	-sheader launchd_helperServer.h ${.CURDIR}/helper.defs
launchd_helperServer.h: helper.h

jobServer.c: ${.CURDIR}/job.defs helper.h
	mig ${MIG_FLAGS} -sheader jobServer.h ${.CURDIR}/job.defs
# mig leaves the OOL-ports descriptor's copy field uninitialized, and the
# kernel rejects anything but PHYSICAL/VIRTUAL copy with MACH_SEND_INVALID_TYPE
# (ipc_kmsg.c ipc_kmsg_copyin_ool_ports_descriptor).  Initialize it.
	sed -e 's|\(OutP->reply_fds.type = MACH_MSG_OOL_PORTS_DESCRIPTOR;\)|\1 OutP->reply_fds.copy = MACH_MSG_PHYSICAL_COPY;|' \
	  jobServer.c > jobServer.c.new && mv jobServer.c.new jobServer.c
jobServer.h job.h: jobServer.c

job_replyUser.c: ${.CURDIR}/job_reply.defs
	mig ${MIG_FLAGS} -header job_reply.h -sheader job_replyServer.h ${.CURDIR}/job_reply.defs
job_reply.h job_replyServer.c job_replyServer.h: job_replyUser.c

job_forwardUser.c: ${.CURDIR}/job_forward.defs
	mig ${MIG_FLAGS} -header job_forward.h -sheader job_forwardServer.h ${.CURDIR}/job_forward.defs
job_forward.h job_forwardServer.h: job_forwardUser.c

notifyServer.c: ${.CURDIR}/notify.defs
	mig ${MIG_FLAGS} -header notify.h -sheader notifyServer.h ${.CURDIR}/notify.defs
notify.h notifyServer.h: notifyServer.c

mach_excServer.c: ${.CURDIR}/mach_exc.defs
	mig ${MIG_FLAGS} -sheader mach_excServer.h ${.CURDIR}/mach_exc.defs
mach_excServer.h: mach_excServer.c

internalServer.c: ${.CURDIR}/internal.defs
	mig ${MIG_FLAGS} -header internal.h -sheader internalServer.h ${.CURDIR}/internal.defs
internal.h internalServer.h internalUser.c: internalServer.c



SRCS= jobServer.c mach_excServer.c internalServer.c
SRCS+= job_forwardUser.c  job_replyUser.c notifyServer.c
# job_replyServer.c is not built: the job_reply server routines have no
# implementations or callers in launchd (the job_mig_*_reply functions are
# client stubs called from core.c/log.c), and mig generates an
# uncompilable stub for job_mig_send_signal_reply (bare kr) -- the host
# mig produces the identical output, so this matches upstream behavior.
SRCS+= internalUser.c
SRCS+= launchd.c core.c kill2.c ktrace.c ipc.c log.c runtime.c b14xpc.c
# A5 (ravyn-original): PID 1 sets kern.hostname/osversion/osproductversion.
SRCS+= sysinit.c
# D9b: the single-user shell is launchctl's job now.  Nothing else calls into
# init/init.c, so leave it out and drop its audit/OpenBSM-only symbols.
# Nothing beyond the libSystem umbrella (sysroot libSystem.B re-exports
# dispatch/pthread/xpc, and the audit syscalls live in libsystem_kernel).
# Apple's /sbin/launchd additionally links libbsm; OpenBSM is in-tree, so
# inline the pieces launchd references (audit_token_to_au32() via
# bsm_wrappers.c: au_to_* token builders and the BSM errno table are
# pulled by audit_write/audit_submit).
.PATH: ${.CURDIR}/../../../Libraries/openbsm/libbsm
# bsm_wrappers/bsm_token reference these OpenBSM implementations: au_open/
# au_write/au_close (audit records) and au_domain/socket_type conversion.
SRCS+= bsm_wrappers.c bsm_token.c bsm_errno.c
SRCS+= bsm_audit.c bsm_domain.c bsm_socket_type.c
# For <config/config.h> (OpenBSM's build selection) and <compat/...> fallbacks.
CFLAGS+= -I${.CURDIR}/../../../Libraries/openbsm/sys -I${.CURDIR}/../../../Libraries/openbsm


MAN=	launchd.conf.5 launchd.plist.5 launchd.8

launchd.1:
	MAN=

CLEANFILES+= *Server.c *User.c job.h helper.h job_reply.h job_forward.h notify.h \
	internal.h mach_exc.h *Server.h *~ cscope.*

# Install launchd into the sysroot so XNU's load_init_program("/sbin/launchd")
# finds it at boot.  Mirrors BSD/sbin/mount_hfs's to-sysroot target.
all: to-sysroot
to-sysroot: ${PROG}
	mkdir -p ${SYSROOT_DIR}/sbin
	cp -f ${PROG} ${SYSROOT_DIR}/sbin/

.include <bsd.prog.mk>

# The mig-generated headers live in the objdir; core.c/runtime.c/log.c
# include them, and a clean build has no .depend yet to order the
# compiles after generation ("internal.h file not found" under -j).
${OBJS} ${PIEOBJS}: helper.h job.h jobServer.h job_reply.h job_replyServer.h \
	job_forward.h mach_excServer.h internal.h internalServer.h
