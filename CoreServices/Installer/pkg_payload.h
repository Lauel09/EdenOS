/* SPDX-License-Identifier: MPL-2.0 */
/*
 * pkg_payload.h — Payload decompression (via sysroot libz / liblzma),
 * CPIO extraction (odc / newc / crc), and atomic filesystem installation.
 */

#ifndef EDEN_INSTALLER_PKG_PAYLOAD_H
#define EDEN_INSTALLER_PKG_PAYLOAD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef void (*pkg_progress_fn)(uint64_t done, uint64_t total, void *ctx);
typedef void (*pkg_app_found_fn)(const char *installed_app_path, void *ctx);

/* Recursively remove a file or directory tree. Returns 0 on success. */
int pkg_remove_tree(const char *path);

/* Create directory and any missing parent directories (mode 0755). */
int pkg_mkdir_p(const char *path, uint32_t mode);

/* Compute total byte size of a directory tree. */
uint64_t pkg_tree_bytes(const char *path);

/*
 * Extract a macOS .pkg Payload file (gzip/zlib CPIO, pbzx+xz/gzip/raw CPIO,
 * or uncompressed CPIO) into dest_dir preserving POSIX modes and symlinks.
 * Returns 0 on success, -1 on error (with err_buf populated).
 */
int pkg_extract_payload(const char *payload_path,
                        const char *dest_dir,
                        size_t *out_entry_count,
                        char *err_buf,
                        size_t err_size);

/*
 * Atomically install extracted payload tree src_root into dst_root,
 * preserving POSIX permissions, symlinks, and directory structure.
 * Any .app bundles are installed via atomic stage-and-rename swap and
 * reported via app_cb.
 */
int pkg_atomic_install_tree(const char *src_root,
                            const char *dst_root,
                            size_t *out_file_count,
                            pkg_progress_fn progress_cb,
                            pkg_app_found_fn app_cb,
                            void *ctx,
                            char *err_buf,
                            size_t err_size);

#endif /* EDEN_INSTALLER_PKG_PAYLOAD_H */
