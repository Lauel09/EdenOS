/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * DiskArbitration shared disk probing & description serialization helpers.
 * Used by both DiskArbitration.framework (fallback) and diskarbitrationd.
 */

#ifndef __DISKARBITRATION_PROBE_H__
#define __DISKARBITRATION_PROBE_H__

#include <CoreFoundation/CoreFoundation.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Normalize "/dev/disk0s2" or "/dev/rdisk0s2" or "disk0s2" -> "disk0s2".
 * Returns true if valid disk BSD name. */
bool da_normalize_bsd_name(const char *input, char *out, size_t out_size);

/* Resolve a statfs mount's BSD disk name, handling XNU's "root_device"
 * by matching stat(mntonname).st_dev against /dev/disk* st_rdev. */
bool da_resolve_mount_bsd_name(const char *mntfromname, const char *mntonname,
                               char *out, size_t out_size);

/* Extract whole disk name: "disk0s2" -> "disk0", "disk1" -> "disk1".
 * Returns true if valid. */
bool da_whole_disk_name(const char *bsd_name, char *out, size_t out_size);

/* True if bsd_name is a whole disk (e.g. "disk0", no "sN" suffix). */
bool da_is_whole_disk_name(const char *bsd_name);

/* Build live DADisk description CFDictionary for a single BSD disk name
 * (combining IOKit IOMedia, getfsstat/statfs, /dev/disk*, DKIOC ioctls,
 * and HFS+/FAT/GPT/MBR on-disk headers). Caller must CFRelease(). */
CFDictionaryRef da_probe_disk_description(const char *bsd_name);

/* Enumerate all currently visible disk* devices and return a CFDictionary
 * mapping CFStringRef (bsd_name) -> CFDictionaryRef (description).
 * Caller must CFRelease(). */
CFDictionaryRef da_probe_all_disks(void);

/* Convert a DADisk description dictionary into a plist-serializable CFDataRef
 * (encoding CFURLRef and CFUUIDRef as tagged strings) and back. */
CFDataRef da_serialize_plist(CFPropertyListRef plist);
CFPropertyListRef da_deserialize_plist(const void *bytes, size_t len);

/* Prepare a description dict for plist serialization (CFURL -> string, CFUUID -> string). */
CFDictionaryRef da_desc_to_wire(CFDictionaryRef desc);

/* Restore a wire description dict back to live DADisk types (CFURLRef, CFUUIDRef). */
CFDictionaryRef da_desc_from_wire(CFDictionaryRef wire);

/* Compute CFArrayRef of keys whose values changed between old_desc and new_desc.
 * Returns NULL if identical. Caller must CFRelease() if non-NULL. */
CFArrayRef da_diff_descriptions(CFDictionaryRef old_desc, CFDictionaryRef new_desc);

/* Perform direct local mount / unmount / eject operations.
 * Returns DAReturn (0 = success), optionally fills status_msg. */
int32_t da_perform_mount(const char *bsd_name,
                         const char *mount_path,
                         uint32_t options,
                         const char * const *args,
                         size_t num_args,
                         char *status_msg,
                         size_t status_msg_size);

int32_t da_perform_unmount(const char *bsd_name,
                           uint32_t options,
                           char *status_msg,
                           size_t status_msg_size);

int32_t da_perform_eject(const char *bsd_name,
                         uint32_t options,
                         char *status_msg,
                         size_t status_msg_size);

#ifdef __cplusplus
}
#endif

#endif /* __DISKARBITRATION_PROBE_H__ */
