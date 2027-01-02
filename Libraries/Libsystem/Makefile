MK_WERROR = no

LIB = System.B
SRCS = init.c CompatibilityHacks.c stubs.c

CFLAGS = --sysroot=${EDEN_SDKROOT} -w \
	-mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wno-implicit-function-declaration \
	-Wno-int-conversion -Wno-implicit-int -fno-common \
	-I${.CURDIR}/libsystem_c/darwin \
	-idirafter${ROOT_SOURCE_DIR}/Kernel/xnu/EXTERNAL_HEADERS \
	-I${EDEN_SDKROOT}/usr/include/pthread -I${.CURDIR}/private \
	-DXNU_PLATFORM_MacOSX -I${ROOT_SOURCE_DIR}/Kernel/xnu/bsd \
	-idirafter${ROOT_SOURCE_DIR}/Kernel/xnu/libsyscall/mach \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/libsyscall/wrappers \
	-I${.CURDIR}/libsystem_c/include \
	-I${EDEN_SDKROOT}/System/Library/Frameworks/System.framework/Versions/B/PrivateHeaders \
	-I${ROOT_BINARY_DIR}/${CpuArch} \
	-I${EDEN_SDKROOT}/usr/include \
	-I${EDEN_SDKROOT}/usr/local/include \
	-D__DARWIN_UNIX03 \
	-include${.OBJDIR}/config.${CpuArch}.normal.h

LDFLAGS = -mmacos-version-min=${MACOS_VERSION_MIN} \
	--sysroot=${EDEN_SDKROOT} \
	-Wl,-syslibroot,${EDEN_SDKROOT}/usr/lib \
	-L${EDEN_SDKROOT}/usr/lib/system \
	-L${EDEN_SDKROOT}/usr/local/lib/system \
	-L${EDEN_SDKROOT}/usr/lib -Wl,-no_warn_inits \
	-Wl,-install_name,/usr/lib/libSystem.B.dylib \
	-Wl,-current_version,1356 \
	-Wl,-compatibility_version,1.0.0 \
	-nodefaultlibs -dylib -Wl,-search_paths_first \
	-Wl,-reexport-lsystem_c -Wl,-reexport-lsystem_blocks \
	-Wl,-reexport-lsystem_asl -Wl,-reexport-lCrashReporterClient \
	-Wl,-reexport-lsystem_malloc -Wl,-reexport-lsystem_platform \
	-Wl,-reexport-lsystem_darwin -Wl,-reexport-lsystem_pthread \
	-Wl,-reexport-lsystem_kernel -Wl,-reexport-lcompiler_rt \
	-Wl,-reexport-lunwind -Wl,-reexport-lxpc -Wl,-reexport-ldyld \
	-Wl,-reexport-llaunch -Wl,-reexport-ldispatch \
	-Wl,-reexport-lcommonCrypto \
	-Wl,-reexport-lsystem_m -Wl,-reexport-lsystem_coreservices \
	-Wl,-reexport-lsystem_notify -Wl,-reexport-lsystem_info \
	-Wl,-reexport-lcopyfile -Wl,-reexport-lmacho \
	-Wl,-reexport-lremovefile -Wl,-reexport-lsystem_trace \
	-Wl,-reexport-lsystem_oslog \
	-Wl,-reexport-lsystem_dnssd -Wl,-reexport-lsystem_sandbox -Wl,-reexport-lquarantine \
	-Wl,-reexport-lsystem_featureflags \
	-Wl,-reexport-lsystem_containermanager -Wl,-reexport-lsystem_secinit \
	-Wl,-reexport-lcache \
	-Wl,-reexport-lsystem_collections -Wl,-reexport-lsystem_configuration \
	-Wl,-reexport-lsystem_eligibility -Wl,-reexport-lsystem_networkextension \
	-Wl,-reexport-lsystem_symptoms \
	-Wl,-reexport-lcorecrypto -Wl,-reexport-lkeymgr \
	-Wl,-reexport-lsystem_darwindirectory -Wl,-reexport-lsystem_sanitizers \
	-Wl,-reexport-lsystem_trial \
	-Wl,-reexport-lsystem_sysctl -Wl,-reexport-lsystem_telemetry \
	-Wl,-reexport-lsystem_trust -Wl,-reexport-lsystem_util \
	-Wl,-reexport-lsystem_voucher \
	-lcompiler_rt -ldyld -lsystem_c -lc++ -lCrashReporterClient\
	-lsystem_platform -lsystem_kernel -lsystem_blocks -lsystem_malloc \
	-lsystem_info -lsystem_notify -lsystem_trace -lsystem_asl \
	-lsystem_blocks -lsystem_pthread -ldispatch -lxpc -llaunch -lsystem_m \
	-Wl,-U,___libcxx_init

all: lib${LIB}.dylib

SUBDIR = copyfile removefile liblaunch libdispatch libsystem_blocks libsystem_kernel \
	libsystem_platform libsystem_malloc libsystem_pthread libsystem_notify \
	libsystem_dnssd libsystem_info libmacho libsystem_m libsystem_trace libsystem_c libsystem_asl \
	libxpc libsystem_darwin libcache \
	libsystem_coreservices libsystem_sandbox libquarantine libsystem_featureflags libcorecrypto CommonCrypto \
	libsystem_containermanager libsystem_collections libsystem_configuration \
	libsystem_networkextension libsystem_eligibility libsystem_symptoms libsystem_secinit \
	libsystem_extension libsystem_kmod libsystem_mach libresolv libsystem_network \
	libsystem_telemetry libsystem_oslog libsystem_sysctl libsystem_trust \
	libsystem_util libsystem_voucher \
	libunc libkeymgr libkxld libcorecrypto_noasm \
	libcorecrypto_trace libsystem_darwindirectory libsystem_sanitizers \
	libsystem_trial \
	libcompiler_rt

# libSystem bootstrap order (build-Libraries-2..5.log; 2026-11-05 probe).
# bmake expands dependency lines at parse time, so this block MUST come
# after the SUBDIR assignment above: the earlier placement (4a7828d3a0)
# iterated an empty SUBDIR -- zero ordering edges were registered, `all`
# reached libSystem.B.dylib via the first member only, the final link
# failed on -llaunch, and bmake stopped before members 2..20 ever ran.
# (1) Run linker_arguments.sh first -- it only needs the TBD stubs seeded
#     into the SDK, so the config header must NOT depend on the recursion.
#     The recursion then compiles with this directory's -include config...
#     CFLAGS (its objects inherit ${CFLAGS} through the environment), and
#     libSystem.dylib links the dylibs the recursion installs.
# (2)+(3) are sequenced by depending on the all_subdir_${DIRPRFX}${dir}
#     targets bsd.subdir.mk attaches to `all` -- the same node names, so
#     extra deps declared here merge onto them and the order also holds
#     under SUBDIR_PARALLEL.  ${OBJS} is not defined until bsd.lib.mk is
#     included (below), so the object->config edge is per-source.
# Everything is make(all)-guarded: install/clean-only runs see no phony
# all_subdir_* targets.
.if make(all)
SUBDIR_DEPS = ${SUBDIR:N.WAIT:@d@all_subdir_${DIRPRFX}$d@}

.for d in ${SUBDIR:N.WAIT}
all_subdir_${DIRPRFX}$d: ${.OBJDIR}/config.${CpuArch}.normal.h
.endfor

lib${LIB}.dylib: ${SUBDIR_DEPS}
${.OBJDIR}/lib${LIB}.dylib: ${SUBDIR_DEPS}
# c-ares, linked by libsystem_network, needs libresolv in the sysroot.
all_subdir_${DIRPRFX}libsystem_network: all_subdir_${DIRPRFX}libresolv
# CommonCrypto links against libcorecrypto (via libSystem.tbd re-exports) for ccdigest_init/update.
all_subdir_${DIRPRFX}CommonCrypto: all_subdir_${DIRPRFX}libcorecrypto
.endif

.for s in ${SRCS}
${s:R}.o: ${.OBJDIR}/config.${CpuArch}.normal.h
.endfor

# config scans ${EDEN_SDKROOT}/usr/lib/system for required libs
# (linker_arguments.sh); libunwind.dylib must be installed there first
# (fresh arm64 SDK has no pre-seeded copy; x86_64 SDKs carry one).
.if "${.MAKE.OS}" == "Darwin"
_LINKER_ARGS_DEV = /Library/Developer/CommandLineTools
_LINKER_ARGS_PATH = /usr/bin:${TOOLS}:${PATH}
.else
_LINKER_ARGS_DEV = ${ROOT_BINARY_DIR}/Developer
_LINKER_ARGS_PATH = ${TOOLS}:${PATH}
.endif
${.OBJDIR}/config.${CpuArch}.normal.h: libunwind.dylib
	DEVELOPER_DIR=${_LINKER_ARGS_DEV} \
	RUNTIME_SPEC_PATH=${TOOLCHAIN}/Library/Xcode/Specifications \
	PATH="${_LINKER_ARGS_PATH}" \
	${.CURDIR}/xcodescripts/linker_arguments.sh \
	${CpuArch} normal ${.OBJDIR} ${EDEN_SDKROOT} ${.CURDIR}

libunwind.dylib: ${.OBJDIR}/libunwind-glue.o ${.OBJDIR}/../llvm_target/libunwind/lib/libunwind.a
	mkdir -p ${EDEN_SDKROOT}/usr/lib/system ${SYSROOT_DIR}/usr/lib/system
	${CC} -umbrella System -Wl,-all_load -fuse-ld=${LD} -shared \
	  -dylib -o ${EDEN_SDKROOT}/usr/lib/system/libunwind.dylib \
	  -Wl,-install_name,/usr/lib/system/libunwind.dylib \
	  -Wl,-compatibility_version,1.0.0 -Wl,-current_version,1900.125 \
	  -L${EDEN_SDKROOT}/usr/lib -L${EDEN_SDKROOT}/usr/lib/system \
	  -mmacosx-version-min=${MACOS_VERSION_MIN} ${.ALLSRC} \
	  -lsystem_c -lsystem_pthread -lsystem_platform -lcompiler_rt \
	  -lsystem_malloc -ldyld
	cp -f ${EDEN_SDKROOT}/usr/lib/system/libunwind.dylib \
		${SYSROOT_DIR}/usr/lib/system/

# Host SDK libunwind.tbd exports these two; LLVM 17 libunwind does not have
# them. Facts and implementation: libunwind-glue.c.
${.OBJDIR}/libunwind-glue.o: ${.CURDIR}/libunwind-glue.c
	${CC} -c -o ${.TARGET} --sysroot=${EDEN_SDKROOT} \
	  -I${EDEN_SDKROOT}/usr/include \
	  -mmacosx-version-min=${MACOS_VERSION_MIN} ${.ALLSRC}

${.OBJDIR}/lib${LIB}.dylib: ${.OBJDIR}/config.${CpuArch}.normal.h \
lib${LIB}.a libunwind.dylib copyfile
	${CC} -fuse-ld=${LD} -shared -dylib -o ${.TARGET} ${OBJS} ${LDFLAGS}
	${.CURDIR}/xcodescripts/create_dylib_symlinks.sh \
	  ${EDEN_SDKROOT} install normal
	${.CURDIR}/xcodescripts/create_dylib_symlinks.sh \
	  ${SYSROOT_DIR} install normal
	${.CURDIR}/xcodescripts/create_system_framework.sh \
	  ${SYSROOT_DIR} - - - normal
	cp -f ${.TARGET} ${EDEN_SDKROOT}/usr/lib/
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/
	# The seeded macOS libSystem stubs fold liblaunch into libxpc and list
	# libraries ravynOS lacks; once the real umbrella exists, link against it
	# (as each member does by deleting its own .tbd).
	rm -f ${EDEN_SDKROOT}/usr/lib/libSystem.tbd ${EDEN_SDKROOT}/usr/lib/libSystem.B.tbd
	mkdir -p \
	  ${EDEN_SDKROOT}/System/Library/Frameworks/System.framework/Versions/B/Resources \
	  ${SYSROOT_DIR}/System/Library/Frameworks/System.framework/Versions/B/Resources
	cp -f ${.CURDIR}/Info.plist \
	  ${EDEN_SDKROOT}/System/Library/Frameworks/System.framework/Versions/B/Resources/
	cp -f ${.CURDIR}/Info.plist \
	  ${SYSROOT_DIR}/System/Library/Frameworks/System.framework/Versions/B/Resources/

lib${LIB}.dylib: ${.OBJDIR}/lib${LIB}.dylib

# Library versions within libsystem were taken from Monterey System.tbd
# libcache.dylib 83
# libcommonCrypto.dylib 60165
# libcompiler_rt.dylib 101.2
# libcorecrypto.dylib 866.0.10
# libdispatch.dylib 1173.0.3
# libdyld.dylib 732.2
# libkeymgr.dylib 30
# liblaunch.dylib 1738.0.17
# libmacho.dylib 949.0.1
# libquarantine.dylib 110.0.3
# libremovefile.dylib 48
# libsystem_asl.dylib 377.0.1
# libsystem_blocks.dylib 74
# libsystem_c.dylib 1353.0.10
# libsystem_configuration.dylib 1061.0.2
# libsystem_coreservices.dylib 114
# libsystem_dnssd.dylib 1096.0.2
# libsystem_featureflags.dylib 17
# libsystem_kernel.dylib 12377.121.6
# libsystem_m.dylib 3178
# libsystem_malloc.dylib 283
# libsystem_notify.dylib 241
# libsystem_platform.dylib 220
# libsystem_pthread.dylib 416.0.6
# libsystem_sandbox.dylib 1217.0.27
# libsystem_secinit.dylib 62.0.2
# libsystem_trace.dylib 1147.0.3
# libunwind.dylib 1900.125 (host macOS 26 SDK libunwind.tbd)
# libxpc.dylib 1738.0.17
# libSystem.B.dylib 1356 (host SDK libSystem.B.tbd, macOS 26)

.include <bsd.lib.mk>
# Objects must not compile before the config header exists: with -j the
# bare-target edges above (and this ${OBJS} edge, now defined) are what
# order the suffix-rule jobs after the config recipe.
${OBJS}: ${.OBJDIR}/config.${CpuArch}.normal.h
.include <bsd.subdir.mk>
