/*
 * Re-implementation of the sysdir API based on
 *    https://www.manpagez.com/man/3/sysdir/ and
 *    https://github.com/artichoke/sysdir-rs/blob/trunk/src/sys.rs
 * Copyright (C) 2026 Zoe Knox <zoe@pixin.net>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */


#include "sysdir.h"
#include <NSSystemDirectories.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <unistd.h>


static const char* _base_paths[__SYSDIR_DIRECTORY_MAX] = {
    "NULL",
    "Applications",
    "Applications/Demos",
    "Library/Developer/Applications",
    "Applications/Utilities",
    "Library",
    "Library/Developer",
    "Users",
    "Library/Documentation",
    "Documents",
    "Library/CoreServices",
    "Library/Autosave Information",
    "Desktop",
    "Library/Caches",
    "Library/Application Support",
    "Downloads",
    "Library/Input Methods",
    "Movies",
    "Music",
    "Pictures",
    "Library/Printers/PPDs",
    "Public",
    "Library/Preference Panes",
    "__special__", /* handled specially */
    "__special__" /* handled specially */
};

static char*
_domain_path(sysdir_search_path_domain_mask_t mask);

static unsigned int
_prepend_next_root(char* path);

sysdir_search_path_enumeration_state
sysdir_start_search_path_enumeration(
        sysdir_search_path_directory_t dir,
        sysdir_search_path_domain_mask_t domain_mask);

sysdir_search_path_enumeration_state
sysdir_get_next_search_path_enumeration(
        sysdir_search_path_enumeration_state state,
        char* path);




static char*
_domain_path(sysdir_search_path_domain_mask_t mask)
{
    switch (mask & 0x000F) {
        case SYSDIR_DOMAIN_MASK_USER: return (char*)"~";
        case SYSDIR_DOMAIN_MASK_LOCAL: return (char*)""; /* /, but avoid doubles */
        case SYSDIR_DOMAIN_MASK_NETWORK: return (char*)"/Network";
        case SYSDIR_DOMAIN_MASK_SYSTEM: return (char*)"/System";
        case SYSDIR_DOMAIN_MASK_ALL: break;
    }

    return NULL;
}

static unsigned int
_prepend_next_root(char* path)
{
    const char* next_root = getenv("NEXT_ROOT");
    unsigned int path_len = 0;

    if (!next_root)
        return 0;

    if (getuid() != geteuid() || getgid() != getegid())
        /* FIXME: or if codesigned with entitlements */
        return 0;

    path_len = strlen(next_root);
    memcpy(path, next_root, path_len);
    char* ch = &path[path_len];
    if (*ch != '/')
        path[path_len++] = '/';

    return path_len;
}
    

/*
 * Enumeration state (opaque to callers; non-zero while entries remain):
 *   bits  0-7   directory (including the ALL_* expansions, 100/101)
 *   bits 16-19  domains still to visit (user, local, network, system bits)
 *   bits 20-23  position inside an ALL_* expansion
 *   bit  31     "last entry already returned"
 * Only the four real domain bits of the caller's mask matter, so masks such
 * as NSAllDomainsMask & ~NSUserDomainMask (launchctl's "-D all") work.
 * Domain-major order: each domain yields every directory of an expansion.
 */
#define ST_DIR(s)       ((sysdir_search_path_directory_t)((s) & 0xFF))
#define ST_DOMAINS(s)   (((s) >> 16) & 0xF)
#define ST_SUB(s)       (((s) >> 20) & 0xF)
#define ST_DONE         0x80000000u
#define ST_MAKE(d, m, sub) ((sysdir_search_path_enumeration_state) \
        ((unsigned)(d) | ((unsigned)(m) << 16) | ((unsigned)(sub) << 20)))

static const sysdir_search_path_directory_t _all_apps[] = {
    SYSDIR_DIRECTORY_APPLICATION, SYSDIR_DIRECTORY_ADMIN_APPLICATION,
    SYSDIR_DIRECTORY_DEVELOPER_APPLICATION, SYSDIR_DIRECTORY_DEMO_APPLICATION,
};
static const sysdir_search_path_directory_t _all_libs[] = {
    SYSDIR_DIRECTORY_LIBRARY, SYSDIR_DIRECTORY_DEVELOPER,
};

static int
_has_entry(sysdir_search_path_directory_t dir, sysdir_search_path_domain_mask_t domain)
{
    if (dir == SYSDIR_DIRECTORY_USER)
        return domain != SYSDIR_DOMAIN_MASK_USER;
    if (domain != SYSDIR_DOMAIN_MASK_USER &&
        (dir == SYSDIR_DIRECTORY_DOCUMENT || dir == SYSDIR_DIRECTORY_DESKTOP ||
         dir == SYSDIR_DIRECTORY_AUTOSAVED_INFORMATION ||
         dir == SYSDIR_DIRECTORY_DOWNLOADS || dir == SYSDIR_DIRECTORY_MOVIES ||
         dir == SYSDIR_DIRECTORY_MUSIC || dir == SYSDIR_DIRECTORY_PICTURES ||
         dir == SYSDIR_DIRECTORY_SHARED_PUBLIC))
        return 0;
    return 1;
}

sysdir_search_path_enumeration_state
sysdir_start_search_path_enumeration(
        sysdir_search_path_directory_t dir,
        sysdir_search_path_domain_mask_t domain_mask)
{
    unsigned domains = (unsigned)domain_mask & 0xF;

    if (domains == 0 || dir <= 0 || dir >= __SYSDIR_DIRECTORY_MAX)
        return 0;
    return ST_MAKE(dir, domains, 0);
}

sysdir_search_path_enumeration_state
sysdir_get_next_search_path_enumeration(
        sysdir_search_path_enumeration_state state,
        char* path)
{
    if (path)
        path[0] = '\0';

    while (state != 0 && !(state & ST_DONE)) {
        sysdir_search_path_directory_t dir = ST_DIR(state);
        unsigned domains = ST_DOMAINS(state), sub = ST_SUB(state), nsub = 0;
        sysdir_search_path_directory_t actual = dir;
        sysdir_search_path_domain_mask_t cur;
        sysdir_search_path_enumeration_state next;

        if (domains == 0)
            break;
        cur = (sysdir_search_path_domain_mask_t)(domains & (~domains + 1));
        if (dir == SYSDIR_DIRECTORY_ALL_APPLICATIONS) {
            nsub = sizeof(_all_apps) / sizeof(_all_apps[0]);
            actual = _all_apps[sub];
        } else if (dir == SYSDIR_DIRECTORY_ALL_LIBRARIES) {
            nsub = sizeof(_all_libs) / sizeof(_all_libs[0]);
            actual = _all_libs[sub];
        }

        if (nsub && sub + 1 < nsub)
            next = ST_MAKE(dir, domains, sub + 1);
        else if (domains & ~(unsigned)cur)
            next = ST_MAKE(dir, domains & ~(unsigned)cur, 0);
        else
            next = 0;

        if (_has_entry(actual, cur)) {
            if (path) {
                int path_len = _prepend_next_root(path);
                path[path_len] = '\0';
                char* p = _domain_path(cur);
                if (p) {
                    strncat(path, p, PATH_MAX - path_len - 1);
                    path_len += strlen(p);
                }
                if (path_len + 1 < PATH_MAX - 1)
                    path[path_len++] = '/';
                path[path_len] = '\0';
                strncat(path, _base_paths[actual], PATH_MAX - path_len - 1);
            }
            return next ? next : (ST_DONE | dir);
        }
        state = next;
    }
    return 0;
}

/*
 * Pre-sysdir wrappers.  Apple's libsystem_info exports these names; launchctl
 * uses them to enumerate /System/Library and /Library LaunchDaemons.  The NS
 * and sysdir enumerations have identical values (NSSystemDirectories.h and
 * sysdir.h), so these are direct casts, not substitutes.
 */
NSSearchPathEnumerationState
NSStartSearchPathEnumeration(NSSearchPathDirectory dir,
    NSSearchPathDomainMask domainMask)
{
    return sysdir_start_search_path_enumeration(
        (sysdir_search_path_directory_t)dir,
        (sysdir_search_path_domain_mask_t)domainMask);
}

NSSearchPathEnumerationState
NSGetNextSearchPathEnumeration(NSSearchPathEnumerationState state, char *path)
{
    return sysdir_get_next_search_path_enumeration(state, path);
}


#if TEST
#include <assert.h>

/* Apple's loop: every non-zero return carries a path. */
static int
collect(sysdir_search_path_directory_t dir, sysdir_search_path_domain_mask_t mask,
        char out[][PATH_MAX], int max)
{
    char path[PATH_MAX];
    int n = 0;
    sysdir_search_path_enumeration_state st = sysdir_start_search_path_enumeration(dir, mask);
    while ((st = sysdir_get_next_search_path_enumeration(st, path)) != 0) {
        assert(path[0] != '\0');
        if (n < max)
            strcpy(out[n], path);
        n++;
    }
    return n;
}

int main(int argc, char** argv)
{
    char p[8][PATH_MAX];
    int n;

    n = collect(SYSDIR_DIRECTORY_LIBRARY, SYSDIR_DOMAIN_MASK_SYSTEM, p, 8);
    assert(n == 1 && strcmp(p[0], "/System/Library") == 0);

    n = collect(SYSDIR_DIRECTORY_LIBRARY,
        SYSDIR_DOMAIN_MASK_LOCAL | SYSDIR_DOMAIN_MASK_SYSTEM, p, 8);
    for (int i = 0; i < n && i < 8; i++)
        printf("local|system: %s\n", p[i]);
    assert(n == 2 && strcmp(p[0], "/Library") == 0 &&
        strcmp(p[1], "/System/Library") == 0);

    /* launchctl "-D all" for the System session: NSAllDomainsMask & ~User. */
    n = collect(SYSDIR_DIRECTORY_LIBRARY, 0xFFFE, p, 8);
    assert(n == 3 && strcmp(p[0], "/Library") == 0 &&
        strcmp(p[1], "/Network/Library") == 0 &&
        strcmp(p[2], "/System/Library") == 0);

    n = collect(SYSDIR_DIRECTORY_DESKTOP, SYSDIR_DOMAIN_MASK_SYSTEM, p, 8);
    assert(n == 0);

    n = collect(SYSDIR_DIRECTORY_APPLICATION, SYSDIR_DOMAIN_MASK_ALL, p, 8);
    for (int i = 0; i < n && i < 8; i++)
        printf("%s\n", p[i]);
    assert(n >= 3);
    printf("sysdir tests passed\n");
    return 0;
}
#endif
