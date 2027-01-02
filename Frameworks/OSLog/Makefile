# SPDX-License-Identifier: MPL-2.0
FRAMEWORK = OSLog
FMWK_VERSION = A
MK_WERROR = no
SUBDIR =

SRCS = OSLog.m elog_reader.c
HEADERS = OSLog.h Entry.h EntryLog.h EntrySignpost.h EntryActivity.h \
          EntryBoundary.h MessageComponent.h Position.h Enumerator.h Store.h

CFLAGS = -I${.CURDIR} -I${.CURDIR}/.. -I${EDEN_SDKROOT}/usr/include -I${SYSROOT_DIR}/usr/include \
         -fobjc-arc -fblocks -Wno-nullability-completeness
LDFLAGS = -F${SYSROOT_DIR}/System/Library/Frameworks \
          -L${EDEN_SDKROOT}/usr/lib -L${SYSROOT_DIR}/usr/lib \
          -Wl,-install_name,/System/Library/Frameworks/OSLog.framework/Versions/A/OSLog \
          -Wl,-current_version,1.0.0 -Wl,-compatibility_version,1.0.0 \
          -framework CoreFoundation -framework Foundation \
          -lsqlite3 -lzstd -lobjc -lSystem

.include <rvn.framework.mk>
