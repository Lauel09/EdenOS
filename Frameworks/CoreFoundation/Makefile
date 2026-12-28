MK_WERROR = no

FRAMEWORK = CoreFoundation
FMWK_VERSION = A
INFO_PLIST = Info.plist

HEADERS = CFArray.h CFAttributedString.h CFBag.h CFBase.h CFBinaryHeap.h CFBitVector.h CFBundle.h \
	CFByteOrder.h CFCalendar.h CFCharacterSet.h CFData.h CFDate.h \
	CFDateFormatter.h CFDictionary.h CFError.h CFFileDescriptor.h CFFileSecurity.h CFLocale.h CFMessagePort.h \
	CFMachPort.h CFNotificationCenter.h CFNumber.h CFNumberFormatter.h CFPlugIn.h CFPlugInCOM.h \
	CFPreferences.h CFPropertyList.h CFRunLoop.h CFSet.h CFSocket.h \
	CFStream.h CFString.h CFStringEncodingExt.h CFStringTokenizer.h CFTimeZone.h CFTree.h \
	CFURL.h CFURLAccess.h CFURLEnumerator.h CFUUID.h CFUserNotification.h \
	CFXMLNode.h CFXMLParser.h CFXPCBridge.h CFAvailability.h CFUtilities.h \
	CoreFoundation.h

PRIVATE_HEADERS = CFBundlePriv.h CFCharacterSetPriv.h CFError_Private.h \
	CFLogUtilities.h CFPriv.h CFRunArray.h CFRuntime.h CFStorage.h CFStreamAbstract.h \
	CFStreamPriv.h CFStreamInternal.h CFStringDefaultEncoding.h \
	CFStringEncodingConverter.h CFStringEncodingConverterExt.h \
	CFUniChar.h CFUnicodeDecomposition.h CFUnicodePrecomposition.h \
	ForFoundationOnly.h CFBurstTrie.h CFICULogging.h CFBridging.h

SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

.include "MakefileVersion"

SRCS = A8CFInit.c \
	A8CFNotificationCenter.c \
	F16CFDistClient.c \
	A8CFStringTokenizer.c \
	A8CFFileDescriptor.c \
	A8NSConstants.c \
	CFApplicationPreferences.c \
	CFArray.c \
	CFAttributedString.c \
	CFBag.c \
	CFBase.c \
	CFBasicHash.c \
	CFBigNumber.c \
	CFBinaryHeap.c \
	CFBinaryPList.c \
	CFBitVector.c \
	CFBridging.c \
	CFBuiltinConverters.c \
	CFBundle.c \
	CFBundle_Binary.c \
	CFBundle_Grok.c \
	CFBundle_InfoPlist.c \
	CFBundle_Locale.c \
	CFBundle_Resources.c \
	CFBundle_Strings.c \
	CFBurstTrie.c \
	CFCalendar.c \
	CFCharacterSet.c \
	CFConcreteStreams.c \
	CFData.c \
	CFDate.c \
	CFDateFormatter.c \
	CFDictionary.c \
	CFError.c \
	CFFileSecurity.c \
	CFFileUtilities.c \
	CFICUConverters.c \
	CFLocale.c \
	CFLocaleIdentifier.c \
	CFLocaleKeys.c \
	CFMachPort.c \
	CFMessagePort.c \
	CFNumber.c \
	CFNumberFormatter.c \
	CFOldStylePList.c \
	CFPlatform.c \
	CFPlatformConverters.c \
	CFPlugIn.c \
	CFPlugIn_Factory.c \
	CFPlugIn_Instance.c \
	CFPlugIn_PlugIn.c \
	CFPreferences.c \
	CFPrefsdClient.c \
	CFPropertyList.c \
	CFRunArray.c \
	CFRunLoop.c \
	CFRuntime.c \
	CFSet.c \
	CFSocket.c \
	CFSocketStream.c \
	CFSortFunctions.c \
	CFStorage.c \
	CFStream.c \
	CFString.c \
	CFStringTransform.c \
	CFStringEncodingConverter.c \
	CFStringEncodingDatabase.c \
	CFStringEncodings.c \
	CFStringScanner.c \
	CFStringUtilities.c \
	CFSystemDirectories.c \
	CFTimeZone.c \
	CFTree.c \
	CFURL.c \
	CFURLAccess.c \
	CFURLEnumerator.c \
	CFUUID.c \
	CFUniChar.c \
	CFUnicodeDecomposition.c \
	CFUnicodePrecomposition.c \
	CFUserNotification.c \
	CFUtilities.c \
	CFXPCBridge.c \
	F15Shim.c \
	F32Shim.c \
	F35Shim.c \
	F19Shim.c \
	F24Constants.c \
	F40Constants.c \
	F58URLConstants.c \
	F49Constants.c \
	F40PrefsShim.c \
	CFVersion.c \
	CFWindowsUtilities.c \
	CFXMLInputStream.c \
	CFXMLNode.c \
	CFXMLParser.c \
	CFXMLPreferencesDomain.c \
	CFXMLTree.c

#add_executable(plconvert RESOURCES plconvert.c)
#add_dependencies(plconvert CoreFoundation)

# Apple used "x86" as shorthand for "little endian" here, so extend as needed
.if "${CpuArch}" == "x86_64" || "${CpuArch}" == "aarch64" || "${CpuArch}" == "arm64" || \
    "${TARGET_ARCH}" == "aarch64" || "${TARGET_ARCH}" == "arm64"
unicode_data_file_name = CFUnicodeData-L.mapping
.else
unicode_data_file_name = CFUnicodeData-B.mapping
.endif

CFLAGS = -ObjC -DCF_BUILDING_CF -DU_SHOW_CPLUSPLUS_API -DU_SHOW_DRAFT_API \
	-DDEPLOYMENT_TARGET_MACOSX -D"MAC_OS_X_VERSION_MAX_ALLOWED=0x0D0100" \
	-DVERSION=${VERSION} -DTARGET_OS_BRIDGE=0 -fconstant-cfstrings \
        -DINCLUDE_OBJC -DUSE_STRING_ROM -DTARGET_OS_IOSMAC=0 \
        -fexceptions -fconstant-cfstrings \
        -Wno-implicit-function-declaration -Wno-return-type \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/bsd \
	-I${ROOT_SOURCE_DIR}/Kernel/xnu/osfmk \
	-I${.OBJDIR} -I${ROOT_SOURCE_DIR}/Frameworks \
	-I${ROOT_SOURCE_DIR}/Libraries/Libsystem/liblaunch \
	-I${ROOT_SOURCE_DIR}/Libraries/Libsystem/libdispatch/private \
	-I${ROOT_SOURCE_DIR}/Libraries/openbsm \
	-I${ROOT_SOURCE_DIR}/Libraries/ICU/source/i18n \
	-I${ROOT_SOURCE_DIR}/Libraries/ICU/source/common \
	-I${ROOT_SOURCE_DIR}/Libraries/Libsystem/removefile \
	-I${ROOT_SOURCE_DIR}/Libraries/Libsystem/private \
	-I${ROOT_SOURCE_DIR}/Libraries/Libsystem/libsystem_blocks \
	-I${EDEN_SDKROOT}/usr/local/include/kernel ${CFLAGS.${.TARGET:T}} \
	-I${ROOT_BINARY_DIR}${ROOT_SOURCE_DIR}/Kernel/xnu/EXPORT_HDRS/osfmk \
        -I${.CURDIR:H}/Foundation/Headers \
	-include${ROOT_SOURCE_DIR}/Kernel/xnu/osfmk/mach/error.h \
	-include${ROOT_SOURCE_DIR}/Kernel/xnu/libsyscall/mach/mach/mach.h \
	-include${.CURDIR}/CoreFoundation_Prefix.h \
	-include${.CURDIR}/CFRunLoop.h \
	-include${.CURDIR}/CFStream.h

# arm64 (lane A3c): TUs here compile with -I Kernel/xnu/bsd first, whose
# sys/cdefs.h leaves __DARWIN_ONLY_64_BIT_INO_T undefined for macOS, so
# stat/fstat/readdir references get the $INODE64 asm suffix. The arm64
# libSystem exports only the plain symbols (no legacy inode variants,
# lane A3), so define it like the other -I-bsd-first components. x86_64
# libsystem_c exports the $INODE64 symbols and is unchanged.
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
CFLAGS += -D__DARWIN_ONLY_64_BIT_INO_T=1
.endif

# arm64 (lane A3c): compiler-rt's objdir is under MAKEOBJDIRPREFIX, not
# ROOT_BINARY_DIR, and the archive is installed into the (arm64) SDK; use
# the SDK copy there (Libraries/ICU precedent). x86_64 path unchanged.
CF_COMPILER_RT = ${EDEN_SDKROOT}/usr/lib/libclang_rt.osx.a

LDFLAGS = -Wl,-dylib -fexceptions -Wl,-init,___CFInitialize \
	-Wl,-compatibility_version,150 -Wl,-current_version,${VERSION} \
	-Wl,-alias_list,${.CURDIR}/SymbolAliases \
	-Wl,-sectcreate,__UNICODE,__csbitmaps,${.CURDIR}/CFCharacterSetBitmaps.bitmap \
	-Wl,-sectcreate,__UNICODE,__properties,${.CURDIR}/CFUniCharPropertyDatabase.data \
	-Wl,-sectcreate,__UNICODE,__data,${.CURDIR}/${unicode_data_file_name} \
	-Wl,-segprot,__UNICODE,r,r \
	-F${EDEN_SDKROOT}/System/Library/Frameworks -framework System \
	-L${EDEN_SDKROOT}/usr/lib -licucore -Xlinker -reexport-lobjc \
	${CF_COMPILER_RT}
SUBDIR =

${.OBJDIR}/mach-o/arch.h:
	mkdir -p ${.OBJDIR}/mach-o
	cp -f ${DEVEL}/Default.xctoolchain/include/mach-o/arch.h ${.TARGET}

${FRAMEWORK}: ${.OBJDIR}/mach-o/arch.h

FRAMEWORK_LIB = ${.OBJDIR}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/${FRAMEWORK}
${FRAMEWORK}.framework.dSYM: ${FRAMEWORK}
	${DSYMUTIL} ${FRAMEWORK_LIB} -o ${.TARGET}
	cp -Rf ${.OBJDIR}/${.TARGET} ${EDEN_SDKROOT}/System/Library/Frameworks/

fmwk-install-hook:
	mkdir -p ${EDEN_SDKROOT}/System/Library/Frameworks \
	  ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${EDEN_SDKROOT}/System/Library/Frameworks/${FRAMEWORK}.framework \
	  ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${EDEN_SDKROOT}/System/Library/Frameworks
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks
.for _fwdir in ${EDEN_SDKROOT}/System/Library/Frameworks ${SYSROOT_DIR}/System/Library/Frameworks
	sed -e 's/\$$(EXECUTABLE_NAME)/${FRAMEWORK}/' -e 's/\$$(CURRENT_PROJECT_VERSION)/${VERSION}/' \
	  ${.CURDIR}/Info.plist > ${_fwdir}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}/Resources/Info.plist
.endfor

# Apple's CoreFoundation vends the toll-free bridged ObjC classes (NSArray,
# NSDictionary, ...); ravyn's Foundation defines them, so CF must re-export
# them for host binaries that bind those class symbols to CF's ordinal.
# Foundation is built after CF, so this runs as a post-link step invoked
# from Frameworks/Makefile once both frameworks exist. Foundation is linked
# by path: the SDK ships a stub Foundation that -F search order would pick.
#
# Single-framework CMake rebuilds set FMWK_SUBDIR and bypass Frameworks/Makefile's
# top-level post-link hook.  When Foundation is already staged, run the same
# re-export step automatically so rebuilding CoreFoundation does not drop the
# bridged classes from its export table.
.if !defined(CF_CLASS_REEXPORTS) && defined(FMWK_SUBDIR) && !empty(FMWK_SUBDIR) && \
    exists(${SYSROOT_DIR}/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation)
CF_CLASS_REEXPORTS=yes
.endif
.if defined(CF_CLASS_REEXPORTS) && !empty(CF_CLASS_REEXPORTS)
F53_CLASSES_OBJ = ${.OBJDIR}/F53BridgedClasses.o
cf-class-reexports: ${FRAMEWORK} ${F53_CLASSES_OBJ}
	${NM} -gU ${.OBJDIR}/lib${LIB}.a | awk '$$2 != "U" && NF >= 3 {print $$3}' | sort -u > ${.OBJDIR}/cf-defined.syms
	grep -v -x -f ${.OBJDIR}/cf-defined.syms ${.CURDIR}/A8ObjCClassReexports > ${.OBJDIR}/cf-reexports.syms
	${CC} -shared -dylib -o ${FRAMEWORK_LIB}.reexports \
	  ${F53_CLASSES_OBJ} \
	  -Wl,-force_load,${.OBJDIR}/lib${LIB}.a ${LDFLAGS} \
	  -Wl,-reexported_symbols_list,${.OBJDIR}/cf-reexports.syms \
	  -F${SYSROOT_DIR}/System/Library/Frameworks \
	  -F${EDEN_SDKROOT}/System/Library/Frameworks \
	  ${SYSROOT_DIR}/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation
	${NM} -m ${FRAMEWORK_LIB}.reexports | grep -q 'indirect.*_OBJC_CLASS_\$$_NSDictionary'
	mv -f ${FRAMEWORK_LIB}.reexports ${FRAMEWORK_LIB}
	${MAKE} -C ${.CURDIR} fmwk-install-hook EDEN_SDKROOT=${SYSROOT_DIR}

${F53_CLASSES_OBJ}: ${.CURDIR}/F53BridgedClasses.m
	${CC} -c -o ${.TARGET} ${CFLAGS} -F${EDEN_SDKROOT}/System/Library/Frameworks ${.CURDIR}/F53BridgedClasses.m
.endif

.include <rvn.framework.mk>

.if defined(CF_CLASS_REEXPORTS) && !empty(CF_CLASS_REEXPORTS)
.if !make(cf-class-reexports)
all: .WAIT cf-class-reexports
.endif
.endif
