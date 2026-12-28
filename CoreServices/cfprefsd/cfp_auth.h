/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/* Caller authorization helpers for cfprefsd. */

#ifndef EDEN_CFPREFSD_AUTH_H
#define EDEN_CFPREFSD_AUTH_H

#include <stdbool.h>
#include <stdint.h>
#include <sys/types.h>

enum {
    CFPREFS_OP_GET = 1,
    CFPREFS_OP_SET = 2,
    CFPREFS_OP_SYNC = 3,
    CFPREFS_OP_COPY_KEY_LIST = 4,
    CFPREFS_OP_APP_VALUE = 5,
    CFPREFS_OP_SHMEM_INFO = 6,
};

/* Returns true when uid is root or belongs to the "admin" group. */
bool cfprefsd_caller_is_admin(uid_t uid, gid_t gid);

/* Any-user writes require root/admin; reads and per-user writes stay allowed. */
bool cfprefsd_request_allowed(int64_t op, bool any_user, uid_t uid, gid_t gid);

#endif /* EDEN_CFPREFSD_AUTH_H */
