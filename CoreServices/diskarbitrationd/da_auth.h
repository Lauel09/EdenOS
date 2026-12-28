/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/* Caller authorization policy for diskarbitrationd requests. */

#ifndef EDEN_DA_AUTH_H
#define EDEN_DA_AUTH_H

#include <CoreFoundation/CoreFoundation.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

typedef enum {
    DA_AUTH_OP_MOUNT = 1,
    DA_AUTH_OP_UNMOUNT = 2,
    DA_AUTH_OP_EJECT = 3,
} da_auth_op_t;

typedef struct {
    uid_t uid;
    gid_t gid;
    bool is_admin;
    bool is_console_user;
} da_auth_peer_t;

/* Returns true when uid is root or belongs to the "admin" group. */
bool da_auth_is_admin(uid_t uid, gid_t gid);

/* Returns the uid of the currently logged-in desktop user, or (uid_t)-1. */
uid_t da_auth_console_uid(void);

/* Reads a trusted, root-owned regular marker file without following its final symlink. */
uid_t da_auth_console_uid_from_path(const char *path);

/* Populates peer credentials and policy flags from an accepted UNIX socket. */
bool da_auth_peer_from_socket(int fd, da_auth_peer_t *out_peer);

/* Returns kDAReturnSuccess when the caller may perform the requested operation. */
int32_t da_auth_check_operation(const da_auth_peer_t *peer, da_auth_op_t op, CFDictionaryRef desc,
                                const char *mount_path, uint32_t options, const char *const *args,
                                size_t num_args, uid_t disk_owner_uid, char *status_msg,
                                size_t status_msg_size);

#endif /* EDEN_DA_AUTH_H */
