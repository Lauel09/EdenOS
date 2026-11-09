#ifndef __BOOTFILES_H__
#define __BOOTFILES_H__

/*
 * Minimal <bootfiles.h> for launchctl.
 *
 * launchctl.c includes this header only for kBootRootActiveKey.  The value
 * is copied from Kernel/IOKitUser/kext.subproj/bootfiles.h:41 (also in
 * Kernel/kext_tools/FILES/3rd/bootfiles.h:41).
 */

#define kBootRootActiveKey "bootroot-active"

#endif /* __BOOTFILES_H__ */
