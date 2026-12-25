/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * win_info_owner_test.c -- Host unit test for ca_win_info_t owner_pid and
 * app_name wire contract and sls_win_info_fill_owner() helper.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../../../CoreServices/SkyLightServer/CARenderProto.h"
#include "../../../../CoreServices/SkyLightServer/CARenderServerCore.h"

static int g_fails = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL: %s (line %d)\n", (msg), __LINE__);                              \
            g_fails++;                                                                             \
        }                                                                                          \
    } while (0)

int main(void) {
    /* ca_msg_win_list_rep_t + Mach audit trailer must fit inside 4096B client receive buffers
     * (e.g. SystemUIServer) as well as SkyLightServer RECV_BUFSZ (8192). */
    CHECK(sizeof(ca_msg_win_list_rep_t) + sizeof(mach_msg_audit_trailer_t) <= 4096u,
          "ca_msg_win_list_rep_t + audit trailer fits inside 4096B Mach receive buffer");

    ca_win_info_t wi;
    memset(&wi, 0xA5, sizeof(wi));
    sls_win_info_fill_owner(&wi, 4242, "Alacritty");
    CHECK(wi.owner_pid == 4242, "positive pid preserved");
    CHECK(strcmp(wi.app_name, "Alacritty") == 0, "short app_name copied");

    /* Negative or zero pid clamps to 0; NULL app_name becomes empty string. */
    sls_win_info_fill_owner(&wi, -7, NULL);
    CHECK(wi.owner_pid == 0, "negative pid clamped to 0");
    CHECK(wi.app_name[0] == '\0', "NULL app_name produces empty string");

    /* Overlong app_name truncates safely at CA_APP_NAME_MAX - 1 with NUL terminator. */
    char long_name[CA_APP_NAME_MAX + 32];
    memset(long_name, 'A', sizeof(long_name) - 1u);
    long_name[sizeof(long_name) - 1u] = '\0';
    sls_win_info_fill_owner(&wi, 99, long_name);
    CHECK(wi.owner_pid == 99, "pid set alongside long name");
    CHECK(strlen(wi.app_name) == CA_APP_NAME_MAX - 1u,
          "long app_name truncated to CA_APP_NAME_MAX - 1");
    CHECK(wi.app_name[CA_APP_NAME_MAX - 1u] == '\0', "long app_name is NUL terminated");

    /* NULL pointer is safe no-op. */
    sls_win_info_fill_owner(NULL, 1, "Ignored");

    printf("win_info_owner_test: FAILS=%d\n", g_fails);
    return g_fails ? 1 : 0;
}
