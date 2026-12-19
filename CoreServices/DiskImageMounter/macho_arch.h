/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_MACHO_ARCH_H
#define EDEN_MACHO_ARCH_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool is_macho;
    bool matches_host;
    char expected_arch[32];
    char found_archs[128];
    char warning[256];
} macho_arch_result_t;

const char *macho_current_arch_name(void);

/*
 * Inspects a Mach-O binary (thin or fat/universal) at exec_path and verifies
 * whether it contains a slice matching the running CPU architecture.
 * Returns 0 if the file was inspected (even if arch mismatched), -1 on I/O error.
 */
int macho_validate_executable(const char *exec_path, macho_arch_result_t *res);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_MACHO_ARCH_H */
