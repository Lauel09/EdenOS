/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/* Issue #222: only root/admin may write AnyUser preferences. */

#include "cfp_auth.h"

#include <grp.h>
#include <stdbool.h>
#include <stdio.h>

static int g_fails = 0;
static void check(const char *name, int cond) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

int main(void) {
    const uid_t nonadmin_uid = 12345;
    const gid_t nonadmin_gid = 12345;

    check("root_is_admin", cfprefsd_caller_is_admin(0, 0));
    check("nonadmin_is_not_admin", !cfprefsd_caller_is_admin(nonadmin_uid, nonadmin_gid));

    check("nonadmin_anyuser_write_denied",
          !cfprefsd_request_allowed(CFPREFS_OP_SET, true, nonadmin_uid, nonadmin_gid));
    check("root_anyuser_write_allowed", cfprefsd_request_allowed(CFPREFS_OP_SET, true, 0, 0));

    struct group *admin = getgrnam("admin");
    if (admin) {
        check("admin_group_anyuser_write_allowed",
              cfprefsd_request_allowed(CFPREFS_OP_SET, true, nonadmin_uid, admin->gr_gid));
    }

    check("nonadmin_anyuser_read_allowed",
          cfprefsd_request_allowed(CFPREFS_OP_GET, true, nonadmin_uid, nonadmin_gid));
    check("nonadmin_anyuser_key_list_allowed",
          cfprefsd_request_allowed(CFPREFS_OP_COPY_KEY_LIST, true, nonadmin_uid, nonadmin_gid));
    check("nonadmin_anyuser_shmem_info_allowed",
          cfprefsd_request_allowed(CFPREFS_OP_SHMEM_INFO, true, nonadmin_uid, nonadmin_gid));
    check("nonadmin_anyuser_sync_allowed",
          cfprefsd_request_allowed(CFPREFS_OP_SYNC, true, nonadmin_uid, nonadmin_gid));
    check("nonadmin_current_user_write_allowed",
          cfprefsd_request_allowed(CFPREFS_OP_SET, false, nonadmin_uid, nonadmin_gid));
    check("nonadmin_app_value_allowed",
          cfprefsd_request_allowed(CFPREFS_OP_APP_VALUE, true, nonadmin_uid, nonadmin_gid));

    printf("cfp_auth_test fails=%d\n", g_fails);
    return g_fails ? 1 : 0;
}
