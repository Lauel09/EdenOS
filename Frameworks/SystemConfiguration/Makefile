FRAMEWORK = SystemConfiguration
FMWK_VERSION = A
MK_WERROR = no
SUBDIR =

SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

SRCS = EdenSC.c

HEADERS = \
	CaptiveNetwork.h \
	DHCPClientPreferences.h \
	SCDynamicStore.h \
	SCDynamicStoreCopyDHCPInfo.h \
	SCDynamicStoreCopySpecific.h \
	SCDynamicStoreKey.h \
	SCNetwork.h \
	SCNetworkConfiguration.h \
	SCNetworkConnection.h \
	SCNetworkReachability.h \
	SCPreferences.h \
	SCPreferencesPath.h \
	SCPreferencesSetSpecific.h \
	SCSchemaDefinitions.h \
	SystemConfiguration.h

RESOURCES_FILES = Info.plist
MODULEMAP = Modules/SystemConfiguration.modulemap

CFLAGS += -I${.CURDIR:H} -I${.CURDIR} -fblocks -Wno-nullability-completeness
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
TARGET_TRIPLE = aarch64-apple-darwin
.else
TARGET_TRIPLE = x86_64-apple-darwin
.endif
CFLAGS += --target=${TARGET_TRIPLE}
LDFLAGS += --target=${TARGET_TRIPLE} \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-framework CoreFoundation -lSystem \
	-Wl,-compatibility_version,1.0.0 \
	-Wl,-current_version,1385.0.7

fmwk-install-hook:
	mkdir -p ${SYSROOT_DIR}/System/Library/Frameworks
	rm -rf ${SYSROOT_DIR}/System/Library/Frameworks/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${SYSROOT_DIR}/System/Library/Frameworks

#
# Regeneration of the SCSchemaDefinitions.[ch] files (not part of the
# framework build; run "bmake schema" by hand).
#
schema: SCSchemaDefinitions.h SCSchemaDefinitionsPrivate.h SCSchemaDefinitions.c

/tmp/genSCPreferences: genSCPreferences.c Makefile
	xcrun --sdk macosx.internal cc -g -o /tmp/genSCPreferences genSCPreferences.c

SCSchemaDefinitions.h: /tmp/genSCPreferences
	/tmp/genSCPreferences header	> SCSchemaDefinitions.h

SCSchemaDefinitionsPrivate.h: /tmp/genSCPreferences
	/tmp/genSCPreferences private	> SCSchemaDefinitionsPrivate.h

SCSchemaDefinitions.c: /tmp/genSCPreferences
	/tmp/genSCPreferences cfile	> SCSchemaDefinitions.c

.include <rvn.framework.mk>
