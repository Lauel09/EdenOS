FRAMEWORK = SystemConfiguration
FMWK_VERSION = A
MK_WERROR = no
SUBDIR =

SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}

SRCS = EdenSC.c SCSchemaDefinitions.c configUser.c DHCP.c SCLocation.c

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

CFLAGS += -I${.CURDIR:H} -I${.CURDIR} -I${.OBJDIR} -fblocks -Wno-nullability-completeness
.if "${TARGET_ARCH}" == "arm64" || "${TARGET_ARCH}" == "aarch64"
TARGET_TRIPLE = aarch64-apple-darwin
MIG_ARCH = arm64
.else
TARGET_TRIPLE = x86_64-apple-darwin
MIG_ARCH = x86_64
.endif
CFLAGS += --target=${TARGET_TRIPLE}
LDFLAGS += --target=${TARGET_TRIPLE} \
	-F${SYSROOT_DIR}/System/Library/Frameworks \
	-framework CoreFoundation -lSystem \
	-Wl,-compatibility_version,1.0.0 \
	-Wl,-current_version,1385.0.7

configUser.c: ${.CURDIR}/config.defs ${.CURDIR}/config_types.h
	grep -v "UseSpecialReplyPort" ${.CURDIR}/config.defs > ${.OBJDIR}/config.defs.mig
	mig -arch ${MIG_ARCH} -I${.CURDIR} \
		-header ${.OBJDIR}/config.h \
		-user ${.OBJDIR}/configUser.c \
		-server /dev/null \
		${.OBJDIR}/config.defs.mig

config.h: configUser.c

EdenSC.o: config.h

fmwk-install-hook:
.for dir in ${EDEN_SDKROOT}/System/Library/Frameworks ${SYSROOT_DIR}/System/Library/Frameworks
	mkdir -p ${dir}
	rm -rf ${dir}/${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
