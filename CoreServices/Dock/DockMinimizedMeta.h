/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_MINIMIZED_META_H
#define DOCK_MINIMIZED_META_H

#include <stdbool.h>
#include <stddef.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int (*dock_pidpath_fn)(pid_t pid, char *buf, size_t buf_sz, void *ctx);
typedef bool (*dock_file_exists_fn)(const char *path, void *ctx);

/* Extract the enclosing .app bundle path (e.g. "/Applications/Alacritty.app")
 * and app display stem ("Alacritty") from an executable or bundle path.
 * Returns true when a .app bundle segment is found. */
bool dock_extract_app_bundle_from_exec_path(const char *exec_path, char *out_bundle,
                                            size_t out_bundle_sz, char *out_app_name,
                                            size_t out_app_sz);

/* Format a user-visible minimized window tooltip label:
 * - Both non-empty & title does not already contain app_name -> "<title> — <app>"
 * - Title already includes app_name or app_name is empty      -> "<title>"
 * - Title is empty & app_name is non-empty                    -> "<app>"
 * - Both empty or whitespace-only                             -> "Window" */
void dock_format_minimized_label(const char *win_title, const char *app_name, char *out_label,
                                 size_t out_sz);

/* Resolve a minimized window's owning .app bundle path and app name without
 * requiring an already-visible Dock tile:
 *   1. proc_pidpath(owner_pid) -> extract .app bundle path & app name
 *   2. Search /Applications, /System/Applications, /System/Library/CoreServices,
 *      /usr/local/Applications, and /usr/local/share for app_name then win_title.
 * Returns true if a bundle path was found. */
bool dock_resolve_minimized_bundle_path(pid_t owner_pid, const char *app_name,
                                        const char *win_title, dock_pidpath_fn pidpath_fn,
                                        dock_file_exists_fn file_exists_fn, void *ctx,
                                        char *out_bundle, size_t out_bundle_sz, char *out_app_name,
                                        size_t out_app_sz);

#ifdef __cplusplus
}
#endif

#endif /* DOCK_MINIMIZED_META_H */
