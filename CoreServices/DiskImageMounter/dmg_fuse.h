/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDENOS_DMG_FUSE_H
#define EDENOS_DMG_FUSE_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    DMG_FS_UNKNOWN = 0,
    DMG_FS_HFSPLUS = 1,
    DMG_FS_APFS    = 2
} dmg_fs_type_t;

typedef struct {
    bool          is_udif;
    dmg_fs_type_t fs_type;
    char          volume_name[256];
    char          compression[32];
} dmg_probe_info_t;

/* Probe a .dmg (UDIF raw/UDRO/UDZO/UDBZ/ULFO) or bare raw HFS+/APFS image
 * without extracting any files to disk. Returns 0 on success. */
int dmg_probe_image(const char *path, dmg_probe_info_t *out_info);

/* Live-mount a .dmg (or bare raw HFS+/APFS image) read-only at mountpoint via
 * EdenFUSE (libfuse). Blocks until mounted (or daemonizes if !foreground). */
int dmg_fuse_serve(const char *path, const char *mountpoint, bool foreground);

#ifdef __cplusplus
}
#endif

#endif /* EDENOS_DMG_FUSE_H */
