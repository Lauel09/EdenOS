/* SPDX-License-Identifier: MPL-2.0 */
/* libsystem_secinit: C60 semantics from host probes (tools/tests/C60-probe.c). File ops are recorded nowhere on Eden: save/symlink report recorded (1). */
#include <errno.h>
#include <stddef.h>

void _libsecinit_initializer(void) { }
int libsecinit_delete_all_data_container_content_for_current_user(void) { return 51; }
int libsecinit_fileoperation_save(const char *src, const char *dst) { (void)src; (void)dst; return 1; }
int libsecinit_fileoperation_set_attributes(const char *path, int flags) { (void)path; (void)flags; errno = EINVAL; return EINVAL; }
int libsecinit_fileoperation_symlink(const char *src, const char *dst) { return (src && dst) ? 1 : 0; }
