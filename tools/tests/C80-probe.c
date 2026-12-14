/* SPDX-License-Identifier: MPL-2.0 */
/* C80 probe: getgroups/getgrouplist/getgrouplist_2 parity across passwd users.
 * C80 lines are compared against the host golden; C80x lines are details. */
#include <errno.h>
#include <grp.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

extern int32_t getgrouplist_2(const char *, gid_t, gid_t **);

#define MAXG 64

static int failures;

static void
check(const char *name, int pass)
{
    printf("C80 %s %s\n", name, pass ? "PASS" : "FAIL");
    if (!pass) failures++;
}

static int
nodup(const gid_t *g, int n)
{
    int i, j;

    for (i = 0; i < n; i++)
        for (j = i + 1; j < n; j++)
            if (g[i] == g[j]) return 0;
    return 1;
}

static int
zero_supp(const char *u, int *ok)
{
    struct passwd *pw = getpwnam(u);
    gid_t *g2 = NULL;
    int c;

    if (pw == NULL) {
        printf("C80x zero_supp_%s SKIP no-passwd\n", u);
        return 0;
    }
    errno = 0;
    c = getgrouplist_2(u, pw->pw_gid, &g2);
    printf("C80x zero_supp_%s rc=%d errno=%d first=%d base=%d\n",
        u, c, errno, c >= 1 ? (int)g2[0] : -1, (int)pw->pw_gid);
    if (!(c >= 1 && (int)g2[0] == (int)pw->pw_gid && nodup(g2, c))) *ok = 0;
    free(g2);
    return 1;
}

int
main(void)
{
    struct passwd *pw;
    gid_t g[MAXG], *g2;
    const char *users[] = { "root", "daemon", "nobody", "brew" };
    char name[128];
    int i, m, n, rc, c, zs_seen = 0, zs_ok = 1;

    pw = getpwuid(getuid());
    printf("C80x current uid=%d name=%s\n", (int)getuid(), pw ? pw->pw_name : "(none)");

    errno = 0;
    n = getgroups(0, NULL);
    printf("C80x getgroups0 rc=%d errno=%d\n", n, errno);
    check("getgroups_count", n >= 0);

    if (n >= 0) {
        int cap = n < MAXG ? n : MAXG;
        errno = 0;
        rc = getgroups(cap, g);
        printf("C80x getgroupsN rc=%d cap=%d errno=%d\n", rc, cap, errno);
        check("getgroups_fill", rc == cap);
    } else {
        check("getgroups_fill", 0);
    }

    for (i = 0; i < 4; i++) {
        const char *u = users[i];

        pw = getpwnam(u);
        if (pw == NULL) {
            printf("C80x gl_%s SKIP no-passwd\n", u);
            continue;
        }
        m = MAXG;
        errno = 0;
        rc = getgrouplist(u, (int)pw->pw_gid, (int *)g, &m);
        printf("C80x gl_%s rc=%d ngroups=%d errno=%d\n", u, rc, m, errno);
        if (strcmp(u, "brew") != 0) {
            snprintf(name, sizeof(name), "gl_%s", u);
            check(name, rc == 0 && m >= 1 && (int)g[0] == (int)pw->pw_gid &&
                nodup(g, m));
        }

        if (strcmp(u, "root") != 0) continue;
        g2 = NULL;
        errno = 0;
        c = getgrouplist_2(u, pw->pw_gid, &g2);
        printf("C80x gl2_%s rc=%d errno=%d\n", u, c, errno);
        snprintf(name, sizeof(name), "gl2_%s", u);
        check(name, c >= 1 && (int)g2[0] == (int)pw->pw_gid && nodup(g2, c));
        free(g2);
    }

    pw = getpwnam("root");
    if (pw != NULL) {
        m = 1;
        errno = 0;
        rc = getgrouplist("root", (int)pw->pw_gid, (int *)g, &m);
        printf("C80x gl_small_root rc=%d ngroups=%d errno=%d\n", rc, m, errno);
        check("gl_small_root", rc == -1 && m >= 1);
    } else {
        check("gl_small_root", 0);
    }

    g2 = NULL;
    errno = 0;
    c = getgrouplist_2("c80nosuchuser", 0, &g2);
    printf("C80x gl2_missing rc=%d errno=%d\n", c, errno);
    check("gl2_missing", c == -1);
    free(g2);

    for (i = 0; i < 4; i++) zs_seen += zero_supp(users[i], &zs_ok);
    printf("C80x zero_supp seen=%d ok=%d\n", zs_seen, zs_ok);
    check("zero_supp_all", zs_seen > 0 && zs_ok);

    pw = getpwuid(getuid());
    if (pw != NULL) {
        g2 = NULL;
        errno = 0;
        c = getgrouplist_2(pw->pw_name, pw->pw_gid, &g2);
        printf("C80x id_current ngroups=%d errno=%d\n", c, errno);
        check("id_current", c >= 0);
        free(g2);
    } else {
        errno = 0;
        n = getgroups(0, NULL);
        printf("C80x id_current fallback_getgroups=%d errno=%d\n", n, errno);
        check("id_current", n >= 0);
    }

    printf("C80x failures=%d\n", failures);
    return failures != 0;
}
