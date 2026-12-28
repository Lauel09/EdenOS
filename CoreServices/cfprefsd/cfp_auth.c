/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/* Caller authorization helpers for cfprefsd. */

#include "cfp_auth.h"

#include <grp.h>
#include <pwd.h>
#include <stddef.h>
#include <unistd.h>

bool cfprefsd_caller_is_admin(uid_t uid, gid_t gid) {
    if (uid == 0) {
        return true;
    }
    struct group *gr = getgrnam("admin");
    if (!gr) {
        return false;
    }
    gid_t agid = gr->gr_gid;
    if (gid == agid) {
        return true;
    }
    struct passwd *pw = getpwuid(uid);
    if (!pw || !pw->pw_name) {
        return false;
    }
    int groups[256];
    int ngroups = (int)(sizeof(groups) / sizeof(groups[0]));
    if (getgrouplist(pw->pw_name, (int)pw->pw_gid, groups, &ngroups) < 0) {
        ngroups = (int)(sizeof(groups) / sizeof(groups[0]));
    }
    for (int i = 0; i < ngroups; i++) {
        if (groups[i] == (int)agid) {
            return true;
        }
    }
    return false;
}

bool cfprefsd_request_allowed(int64_t op, bool any_user, uid_t uid, gid_t gid) {
    if (!any_user) {
        return true;
    }
    if (op == CFPREFS_OP_SET) {
        return cfprefsd_caller_is_admin(uid, gid);
    }
    return true;
}
