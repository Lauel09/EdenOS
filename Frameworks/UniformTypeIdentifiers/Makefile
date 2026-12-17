MK_WERROR = no
FRAMEWORK = UniformTypeIdentifiers
FMWK_VERSION = A
SRCS = UTType.m UTTypeTable.m
HEADERS = \
	UniformTypeIdentifiers.h \
	UTDefines.h \
	UTTagClass.h \
	UTType.h \
	UTCoreTypes.h

RESOURCES = Info.plist

SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

CFLAGS += -I${.CURDIR:H} -I${.CURDIR} -fobjc-arc -fblocks -Wno-nullability-completeness
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
TARGET_TRIPLE = aarch64-apple-darwin
.else
TARGET_TRIPLE = x86_64-apple-darwin
.endif
CFLAGS += --target=${TARGET_TRIPLE}
LDFLAGS += --target=${TARGET_TRIPLE} \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-framework Foundation -framework CoreFoundation -lSystem \
	-Wl,-compatibility_version,1.0.0 -Wl,-current_version,709

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks

.include <rvn.framework.mk>
