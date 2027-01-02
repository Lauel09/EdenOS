# fsck_hfs links the Kernel stage's static libIOKit.a (Kernel/IOKitUser).
# The Kernel stage always precedes BSD (world order), on every arch, so
# a missing artifact here is a broken invocation (e.g.
# MAKEOBJDIRPREFIX unset), never a legitimate skip: fail loudly
# instead of silently dropping the HFS tools (lane X2; x86_64 warned
# since X1, arm64 skipped silently until now).
IOKITUSER_LIB = ${MAKEOBJDIRPREFIX}${ROOT_SOURCE_DIR}/Kernel/IOKitUser/libIOKit.a
SUBDIR = mount_hfs
.if exists(${IOKITUSER_LIB})
SUBDIR += fsck_hfs newfs_hfs
.else
.error "libIOKit.a not found at ${IOKITUSER_LIB}; build the Kernel stage first (fsck_hfs/newfs_hfs require it)"
.endif
# audit:allow (newfs_msdos here is our own in-tree BSD/sbin target, not a FreeBSD host tool)
SUBDIR += fsck mount mount_exfat mount_apfs newfs_msdos fsck_msdos mount_msdos launchd dmesg reboot shutdown ping

.include <bsd.subdir.mk>
