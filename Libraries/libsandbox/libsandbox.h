/* SPDX-License-Identifier: MPL-2.0 */
/*
 * libsandbox.h -- Clean-room /usr/lib/libsandbox.1.dylib interface for EdenOS.
 *
 * Implements the SBPL parameter, profile compilation, and apply surface
 * consumed by Electron/Chromium apps (e.g., VSCodium). Under EdenOS FREEDOM
 * policy, sandbox_apply() validates its argument and succeeds without locking
 * down owner file or process access.
 */

#ifndef EDEN_LIBSANDBOX_H
#define EDEN_LIBSANDBOX_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sandbox_params sandbox_params_t;

typedef struct sandbox_profile {
	char *builtin;
	uint8_t *data;
	size_t size;
} sandbox_profile_t;

sandbox_params_t *sandbox_create_params(void);
int sandbox_set_param(sandbox_params_t *params, const char *key,
    const char *value);
void sandbox_free_params(sandbox_params_t *params);

sandbox_profile_t *sandbox_compile_string(const char *data,
    sandbox_params_t *params, char **errorbuf);
int sandbox_apply(sandbox_profile_t *profile);
void sandbox_free_profile(sandbox_profile_t *profile);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_LIBSANDBOX_H */
