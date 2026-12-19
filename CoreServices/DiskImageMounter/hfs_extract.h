/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_HFS_EXTRACT_H
#define EDEN_HFS_EXTRACT_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Returns true if the file at path starts with an HFS+/HFSX or HFS-wrapped HFS+ volume. */
bool hfs_is_raw_volume(const char *image_path);

/*
 * Extracts the volume name (UTF-8) from an HFS+/HFSX image file.
 * Returns 0 on success, -1 on failure.
 */
int hfs_read_volume_name(const char *image_path, char *out_name, size_t out_name_size);

/*
 * Extracts all files, directories, and symlinks from an HFS+/HFSX image file
 * into dest_dir (creating dest_dir if needed), preserving POSIX permissions
 * and symlinks.
 * Returns 0 on success, -1 on failure (writing a message into err_buf if non-NULL).
 */
int hfs_extract_volume(const char *image_path,
                       const char *dest_dir,
                       char *err_buf,
                       size_t err_buf_size);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_HFS_EXTRACT_H */
