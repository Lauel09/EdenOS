# fsck_hfs links the Kernel stage's static libIOKit.a (Kernel/IOKitUser).
# Build it only once that artifact exists: on arm64 the Kernel lane has
# not produced an arm64 libIOKit.a yet, and a missing -l input would stop
# the whole sbin recursion (launchd comes later in this list).
IOKITUSER_LIB = ${MAKEOBJDIRPREFIX}${ROOT_SOURCE_DIR}/Kernel/IOKitUser/libIOKit.a
SUBDIR = mount_hfs
.if exists(${IOKITUSER_LIB})
SUBDIR += fsck_hfs newfs_hfs
.elif "${TARGET_ARCH}" == "x86_64"
# x86_64 always builds libIOKit.a in the Kernel stage; a missing artifact
# here means a broken invocation (e.g. MAKEOBJDIRPREFIX unset), not a
# legitimate skip. Warn loudly instead of silently dropping the tools.
.warning "libIOKit.a not found at ${IOKITUSER_LIB}; fsck_hfs/newfs_hfs skipped on x86_64"
.endif
SUBDIR += fsck mount launchd dmesg reboot shutdown

.include <bsd.subdir.mk>
