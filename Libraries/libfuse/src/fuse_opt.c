/*
 * SPDX-License-Identifier: ISC
 *
 * Copyright (c) 2013 Sylvestre Gallon <ccna.syl@gmail.com>
 * Ported from OpenBSD lib/libfuse/fuse_opt.c for EdenOS.
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <fuse/fuse_opt.h>

static int
alloc_argv(struct fuse_args *args)
{
    if (args->allocated) return 0;
    char **nargv = calloc((size_t)args->argc + 1, sizeof(char *));
    if (!nargv) return -1;
    for (int i = 0; i < args->argc; i++) {
        nargv[i] = args->argv[i] ? strdup(args->argv[i]) : NULL;
        if (args->argv[i] && !nargv[i]) {
            for (int j = 0; j < i; j++) free(nargv[j]);
            free(nargv);
            return -1;
        }
    }
    args->argv = nargv;
    args->allocated = 1;
    return 0;
}

int
fuse_opt_add_arg(struct fuse_args *args, const char *arg)
{
    if (!args || !arg) return -1;
    if (alloc_argv(args) != 0) return -1;

    char *dup = strdup(arg);
    if (!dup) return -1;

    char **nargv = realloc(args->argv, ((size_t)args->argc + 2) * sizeof(char *));
    if (!nargv) {
        free(dup);
        return -1;
    }
    args->argv = nargv;
    args->argv[args->argc++] = dup;
    args->argv[args->argc] = NULL;
    return 0;
}

int
fuse_opt_insert_arg(struct fuse_args *args, int pos, const char *arg)
{
    if (!args || !arg || pos < 0 || pos > args->argc) return -1;
    if (alloc_argv(args) != 0) return -1;

    char *dup = strdup(arg);
    if (!dup) return -1;

    char **nargv = realloc(args->argv, ((size_t)args->argc + 2) * sizeof(char *));
    if (!nargv) {
        free(dup);
        return -1;
    }
    args->argv = nargv;
    memmove(&args->argv[pos + 1], &args->argv[pos],
            ((size_t)(args->argc - pos) + 1) * sizeof(char *));
    args->argv[pos] = dup;
    args->argc++;
    return 0;
}

void
fuse_opt_free_args(struct fuse_args *args)
{
    if (!args) return;
    if (args->allocated && args->argv) {
        for (int i = 0; i < args->argc; i++) {
            free(args->argv[i]);
        }
        free(args->argv);
    }
    args->argc = 0;
    args->argv = NULL;
    args->allocated = 0;
}

int
fuse_opt_add_opt(char **opts, const char *opt)
{
    if (!opts || !opt) return -1;
    size_t oldlen = *opts ? strlen(*opts) : 0;
    size_t addlen = strlen(opt);
    char *n = realloc(*opts, oldlen + (oldlen ? 1 : 0) + addlen + 1);
    if (!n) return -1;
    if (oldlen) {
        n[oldlen] = ',';
        memcpy(n + oldlen + 1, opt, addlen + 1);
    } else {
        memcpy(n, opt, addlen + 1);
    }
    *opts = n;
    return 0;
}

int
fuse_opt_add_opt_escaped(char **opts, const char *opt)
{
    return fuse_opt_add_opt(opts, opt);
}

static const struct fuse_opt *
find_opt(const struct fuse_opt *opts, const char *arg, size_t *prefix_len)
{
    if (!opts || !arg) return NULL;
    for (const struct fuse_opt *o = opts; o->templ != NULL; o++) {
        const char *pct = strchr(o->templ, '%');
        if (!pct) {
            if (strcmp(o->templ, arg) == 0) {
                if (prefix_len) *prefix_len = strlen(o->templ);
                return o;
            }
        } else {
            size_t plen = (size_t)(pct - o->templ);
            if (strncmp(o->templ, arg, plen) == 0) {
                if (prefix_len) *prefix_len = plen;
                return o;
            }
        }
    }
    return NULL;
}

int
fuse_opt_match(const struct fuse_opt *opts, const char *opt)
{
    return find_opt(opts, opt, NULL) != NULL ? 1 : 0;
}

int
fuse_opt_parse(struct fuse_args *args, void *data,
               const struct fuse_opt *opts, fuse_opt_proc_t proc)
{
    if (!args || !args->argv || args->argc == 0) return 0;

    struct fuse_args out = FUSE_ARGS_INIT(0, NULL);
    if (fuse_opt_add_arg(&out, args->argv[0]) != 0) return -1;

    for (int i = 1; i < args->argc; i++) {
        const char *arg = args->argv[i];
        size_t plen = 0;
        const struct fuse_opt *m = find_opt(opts, arg, &plen);

        if (m) {
            if (m->offset == (unsigned long)-1) {
                if (m->value == FUSE_OPT_KEY_KEEP) {
                    if (fuse_opt_add_arg(&out, arg) != 0) goto fail;
                } else if (m->value == FUSE_OPT_KEY_DISCARD) {
                    continue;
                } else if (proc) {
                    int r = proc(data, arg, m->value, &out);
                    if (r < 0) goto fail;
                    if (r == 1 && fuse_opt_add_arg(&out, arg) != 0) goto fail;
                }
            } else if (data) {
                const char *pct = strchr(m->templ, '%');
                if (!pct) {
                    *(int *)((char *)data + m->offset) = m->value;
                } else if (pct[1] == 's') {
                    char *val = strdup(arg + plen);
                    if (!val) goto fail;
                    *(char **)((char *)data + m->offset) = val;
                } else if (pct[1] == 'd' || pct[1] == 'i') {
                    *(int *)((char *)data + m->offset) = (int)strtol(arg + plen, NULL, 0);
                } else if (pct[1] == 'u') {
                    *(unsigned int *)((char *)data + m->offset) = (unsigned int)strtoul(arg + plen, NULL, 0);
                }
            }
        } else if (proc) {
            int key = (arg[0] == '-') ? FUSE_OPT_KEY_OPT : FUSE_OPT_KEY_NONOPT;
            int r = proc(data, arg, key, &out);
            if (r < 0) goto fail;
            if (r == 1 && fuse_opt_add_arg(&out, arg) != 0) goto fail;
        } else {
            if (fuse_opt_add_arg(&out, arg) != 0) goto fail;
        }
    }

    fuse_opt_free_args(args);
    *args = out;
    return 0;

fail:
    fuse_opt_free_args(&out);
    return -1;
}

int
fuse_parse_cmdline(struct fuse_args *args, char **mountpoint,
                   int *multithreaded, int *foreground)
{
    if (mountpoint) *mountpoint = NULL;
    if (multithreaded) *multithreaded = 0;
    if (foreground) *foreground = 0;
    if (!args || !args->argv) return -1;

    struct fuse_args out = FUSE_ARGS_INIT(0, NULL);
    if (args->argc > 0 && fuse_opt_add_arg(&out, args->argv[0]) != 0) return -1;

    for (int i = 1; i < args->argc; i++) {
        const char *a = args->argv[i];
        if (strcmp(a, "-f") == 0) {
            if (foreground) *foreground = 1;
        } else if (strcmp(a, "-d") == 0) {
            if (foreground) *foreground = 1;
        } else if (strcmp(a, "-s") == 0) {
            if (multithreaded) *multithreaded = 0;
        } else if (strcmp(a, "-o") == 0 && i + 1 < args->argc) {
            if (fuse_opt_add_arg(&out, a) != 0 ||
                fuse_opt_add_arg(&out, args->argv[++i]) != 0) {
                fuse_opt_free_args(&out);
                return -1;
            }
        } else if (a[0] != '-' && mountpoint && !*mountpoint) {
            *mountpoint = strdup(a);
        } else {
            if (fuse_opt_add_arg(&out, a) != 0) {
                fuse_opt_free_args(&out);
                return -1;
            }
        }
    }

    fuse_opt_free_args(args);
    *args = out;
    return 0;
}
