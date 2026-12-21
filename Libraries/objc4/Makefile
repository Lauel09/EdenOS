MK_WERROR = no
SUBDIR =

# arm64 (lane A3): use the arm64 messenger/trampolines (both shipped in
# tree); x86_64 build unchanged.
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
MSG_S = objc-msg-arm64.s
TRAMP_S = objc-blocktramps-arm64.s
.else
MSG_S = objc-msg-x86_64.s
TRAMP_S = objc-blocktramps-x86_64.s
.endif

# Don't try to link System or Foundation to this
MK_OBJC_RUNTIME = no
LIB = objc.A
OBJC = ${CC} -ObjC
OBJCXX = ${CC} -ObjC++
SRCS =	runtime/hashtable2.mm \
	runtime/F5HangDump.mm \
	runtime/maptable.mm \
	runtime/objc-auto.mm \
	runtime/objc-cache.mm \
	runtime/objc-class-old.mm \
	runtime/objc-class.mm \
	runtime/objc-errors.mm \
	runtime/objc-exception.mm \
	runtime/objc-file.mm \
	runtime/objc-initialize.mm \
	runtime/objc-layout.mm \
	runtime/objc-load.mm \
	runtime/objc-loadmethod.mm \
	runtime/objc-lockdebug.mm \
	runtime/objc-runtime-new.mm \
	runtime/objc-runtime-old.mm \
	runtime/objc-runtime.mm \
	runtime/objc-sel-set.mm \
	runtime/objc-sel.mm \
	runtime/objc-sync.mm \
	runtime/objc-typeencoding.mm \
	runtime/Object.mm \
	runtime/Protocol.mm \
	runtime/OldClasses.subproj/List.m \
	runtime/Messengers.subproj/${MSG_S} \
	runtime/objc-accessors.mm \
	runtime/objc-references.mm \
	runtime/objc-os.mm \
	runtime/objc-file-old.mm \
	runtime/objc-block-trampolines.mm \
	runtime/objc-sel-table.s \
	runtime/objc-weak.mm \
	runtime/NSObject.mm \
	runtime/objc-opt.mm \
	runtime/objc-zalloc.mm \
	runtime/objc-cache-old.mm \
	runtime/objc-sel-old.mm
	# ./runtime/objc-probes.d # FIXME: need to generate .h from this

CFLAGS.objc-auto.o = -fexceptions
CFLAGS.objc-exception.o = -fexceptions
CFLAGS.objc-lockdebug.o = -Os

COMMONFLAGS = --sysroot=${EDEN_SDKROOT} \
		-mmacos-version-min=${MACOS_VERSION_MIN} \
		-momit-leaf-frame-pointer \
		-fdollars-in-identifiers \
		-fobjc-legacy-dispatch \
		-fno-objc-convert-messages-to-runtime-calls \
		-fblocks \
		-Wno-deprecated-declarations \
		-I${.CURDIR}/runtime \
		-I${ROOT_SOURCE_DIR}/Kernel/xnu/bsd \
		-I${.OBJDIR}/../Libsystem/libsystem_kernel/mig_hdr/include \
		-I${.CURDIR}/../Libsystem/private \
		-I${.CURDIR}/../Libsystem/libsystem_blocks \
		-I${EDEN_SDKROOT}/usr/local/include \
		-I${EDEN_SDKROOT}/usr/local/include/kernel \
		-I${EDEN_SDKROOT}/System/Library/Frameworks/System.framework/Versions/B/PrivateHeaders \
		-I${ROOT_BINARY_DIR}/${CpuArch} ${CFLAGS.${.TARGET:T}}

# arm64 (lane A3): <sys/cdefs.h> resolves to Kernel/xnu/bsd/sys/cdefs.h
# here (-I above), which leaves __DARWIN_ONLY_64_BIT_INO_T undefined in
# these TUs; the suffix logic then emits $INODE64 symbols that arm64
# libSystem does not export (host SDK sys/cdefs.h MacOSX block: non-x86
# arches get 1). Define it for arm64 only; x86_64 unchanged.
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
COMMONFLAGS += -D__DARWIN_ONLY_64_BIT_INO_T=1
.else
COMMONFLAGS += -mno-avx -mno-avx2 -mno-fma
.endif

# SUPPORT_PREOPT and __OBJC2__ add support for the dyld objc shared cache
COMMONFLAGS += -D_LIBC_NO_FEATURE_VERIFICATION -DTARGET_OS_IOSMAC=0 \
	      -DTARGET_OS_OSX=1 -D__OBJC2__ -DSUPPORT_PREOPT -DNDEBUG \
              -DSUPPORT_DIRECT_THREAD_KEYS -DSUPPORT_RETURN_AUTORELEASE \
              -DSUPPORT_NONPOINTER_ISA

CFLAGS = ${COMMONFLAGS} -std=gnu11
OBJCFLAGS = ${COMMONFLAGS} -std=gnu11 \
	    -fno-objc-convert-messages-to-runtime-calls
OBJCXXFLAGS = ${COMMONFLAGS} -std=gnu++14 \
	      -fno-objc-convert-messages-to-runtime-calls
CXXFLAGS = ${COMMONFLAGS} -std=gnu++14 -D_LIBCPP_VISIBLE=""
ACFLAGS = ${COMMONFLAGS}

# objc4 calls CRGet/CRSetCrashLogMessage.  libSystem.B is not built yet at
# this point (Libsystem comes later in Libraries), and the seeded libSystem
# TBD does not export the CR symbols, so link the tree's static
# CrashReporterClient directly.
CRLIB = ${EDEN_SDKROOT}/usr/lib/system/libCrashReporterClient.a

LDFLAGS = --sysroot=${EDEN_SDKROOT} -L${EDEN_SDKROOT}/usr/lib \
	-mmacos-version-min=${MACOS_VERSION_MIN} \
	-Wl,-install_name,/usr/lib/libobjc.A.dylib -Wl,-current_version,228 \
	-Wl,-compatibility_version,1  \
	-Wl,-order_file,${.CURDIR}/libobjc.order \
	-Wl,-interposable_list,${.CURDIR}/interposable.txt \
	-Wl,-sectalign,__DATA,__data,0x1000 -lc++ \
	-Wl,-unexported_symbols_list,${.CURDIR}/unexported_symbols \
	-lobjc-trampolines ${CRLIB} -lSystem

all: ${.OBJDIR}/libobjc-trampolines.dylib ${.OBJDIR}/libobjc.A.dylib

${.OBJDIR}/libobjc-trampolines.dylib: ${.CURDIR}/runtime/${TRAMP_S}
	${CC} --target=${CpuArch}-apple-darwin -x assembler-with-cpp \
	  -mmacos-version-min=${MACOS_VERSION_MIN} \
	  --sysroot=${EDEN_SDKROOT} -fpic -shared -Wl,-dylib \
	  -fuse-ld=${LD} -o ${.OBJDIR}/libobjc-trampolines.dylib \
	  -Wl,-install_name,/usr/lib/libobjc-trampolines.dylib \
	  -Wl,-current_version,228 -lSystem \
	  ${.ALLSRC}
	mkdir -p ${SYSROOT_DIR}/usr/lib ${EDEN_SDKROOT}/usr/lib
	cp -f ${.OBJDIR}/libobjc-trampolines.dylib ${EDEN_SDKROOT}/usr/lib/
	cp -f ${.OBJDIR}/libobjc-trampolines.dylib ${SYSROOT_DIR}/usr/lib/

${.OBJDIR}/libobjc.A.dylib: lib${LIB}.a ${.OBJDIR}/libobjc-trampolines.dylib ${CRLIB}
	${CC} -fuse-ld=${LD} -shared -o ${.TARGET} ${OBJS} ${LDFLAGS} \
		-L${EDEN_SDKROOT}/usr/lib -lobjc-trampolines
	mkdir -p ${EDEN_SDKROOT}/usr/lib ${SYSROOT_DIR}/usr/lib
	cp -f ${.TARGET} ${EDEN_SDKROOT}/usr/lib/
	cp -f ${.TARGET} ${SYSROOT_DIR}/usr/lib/
	ln -sf libobjc.A.dylib ${EDEN_SDKROOT}/usr/lib/libobjc.dylib
	# The seeded macOS libobjc.tbd lacks this runtime's exports (NSObject's
	# cfinfo ivar, lookUpImpOrForward); link against the real dylib.
	rm -f ${EDEN_SDKROOT}/usr/lib/libobjc.tbd ${EDEN_SDKROOT}/usr/lib/libobjc.A.tbd
	ln -sf libobjc.A.dylib ${SYSROOT_DIR}/usr/lib/libobjc.dylib

#add_executable(objcdt STATIC
#	./runtime/objc-cache.mm
#	./objcdt/json.mm
#	./objcdt/objcdt.mm
#	./runtime/objc-probes.d
#)

.include <bsd.lib.mk>
