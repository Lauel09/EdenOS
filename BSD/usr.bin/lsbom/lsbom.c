/* SPDX-License-Identifier: MPL-2.0 */
/*
 * lsbom -- list contents of a BOM (Bill of Materials) file (Apple parity).
 * Links /usr/lib/libbom.dylib (in-tree xcbuild/libbom + bom_paths).
 */

#include <bom/bom.h>
#include <bom/bom_paths.h>

#include <err.h>
#include <getopt.h>
#include <grp.h>
#include <pwd.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

struct lsbom_opts {
    bool inc_files;
    bool inc_dirs;
    bool inc_links;
    bool inc_cdev;
    bool inc_bdev;
    bool inc_all;
    bool only_paths;
    bool print_mtime;
    bool no_modes;
    const char *print_fmt;
    const char *arch;
};

static void format_size_human(uint64_t sz, char *buf, size_t bufsz) {
    if (sz < 1024ULL) {
        snprintf(buf, bufsz, "%llu", (unsigned long long)sz);
    } else if (sz < 1024ULL * 1024ULL) {
        snprintf(buf, bufsz, "%.1fK", (double)sz / 1024.0);
    } else if (sz < 1024ULL * 1024ULL * 1024ULL) {
        snprintf(buf, bufsz, "%.1fM", (double)sz / (1024.0 * 1024.0));
    } else {
        snprintf(buf, bufsz, "%.1fG", (double)sz / (1024.0 * 1024.0 * 1024.0));
    }
}

static void format_time_str(uint32_t mtime, char *buf, size_t bufsz) {
    time_t t = (time_t)mtime;
    char *s = ctime(&t);
    if (!s) {
        snprintf(buf, bufsz, "%u", mtime);
        return;
    }
    snprintf(buf, bufsz, "%s", s);
    size_t len = strlen(buf);
    while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r'))
        buf[--len] = '\0';
}

static const char *uid_to_name(uint32_t uid, char *buf, size_t bufsz) {
    struct passwd *pw = getpwuid((uid_t)uid);
    if (pw && pw->pw_name) return pw->pw_name;
    snprintf(buf, bufsz, "%u", uid);
    return buf;
}

static const char *gid_to_name(uint32_t gid, char *buf, size_t bufsz) {
    struct group *gr = getgrgid((gid_t)gid);
    if (gr && gr->gr_name) return gr->gr_name;
    snprintf(buf, bufsz, "%u", gid);
    return buf;
}

static void print_custom(const struct bom_path_entry *e, const char *fmt) {
    char ubuf[32], gbuf[32], mbuf[16], tbuf[64], sbuf[32];
    bool is_file_or_link = (e->type == BOM_PATH_TYPE_FILE || e->type == BOM_PATH_TYPE_LINK);

    for (size_t i = 0; fmt[i] != '\0'; i++) {
        if (i > 0) putchar('\t');
        switch (fmt[i]) {
        case 'c':
            if (is_file_or_link) printf("%u", e->checksum);
            break;
        case 'f':
            fputs(e->path, stdout);
            break;
        case 'F':
            printf("\"%s\"", e->path);
            break;
        case 'g':
            printf("%u", e->gid);
            break;
        case 'G':
            fputs(gid_to_name(e->gid, gbuf, sizeof(gbuf)), stdout);
            break;
        case 'm':
            printf("%o", (unsigned int)e->mode);
            break;
        case 'M':
            strmode(e->mode, mbuf);
            fputs(mbuf, stdout);
            break;
        case 's':
            if (is_file_or_link) printf("%llu", (unsigned long long)e->size);
            break;
        case 'S':
            if (is_file_or_link) {
                format_size_human(e->size, sbuf, sizeof(sbuf));
                fputs(sbuf, stdout);
            }
            break;
        case 't':
            if (is_file_or_link) printf("%u", e->mtime);
            break;
        case 'T':
            if (is_file_or_link) {
                format_time_str(e->mtime, tbuf, sizeof(tbuf));
                fputs(tbuf, stdout);
            }
            break;
        case 'u':
            printf("%u", e->uid);
            break;
        case 'U':
            fputs(uid_to_name(e->uid, ubuf, sizeof(ubuf)), stdout);
            break;
        case '/':
            printf("%u/%u", e->uid, e->gid);
            break;
        case '?':
            printf("%s/%s", uid_to_name(e->uid, ubuf, sizeof(ubuf)),
                   gid_to_name(e->gid, gbuf, sizeof(gbuf)));
            break;
        default:
            break;
        }
    }
    putchar('\n');
}

static int on_entry(const struct bom_path_entry *e, void *user) {
    const struct lsbom_opts *o = (const struct lsbom_opts *)user;

    if (!o->inc_all) {
        if (e->type == BOM_PATH_TYPE_FILE && !o->inc_files) return 0;
        if (e->type == BOM_PATH_TYPE_DIRECTORY && !o->inc_dirs) return 0;
        if (e->type == BOM_PATH_TYPE_LINK && !o->inc_links) return 0;
        if (e->type == BOM_PATH_TYPE_DEVICE) {
            if (S_ISBLK(e->mode) && !o->inc_bdev) return 0;
            if (S_ISCHR(e->mode) && !o->inc_cdev) return 0;
        }
    }

    if (o->only_paths) {
        printf("%s\n", e->path);
        return 0;
    }

    if (o->print_fmt) {
        print_custom(e, o->print_fmt);
        return 0;
    }

    /* Default Apple lsbom output format */
    fputs(e->path, stdout);
    if (!o->no_modes)
        printf("\t%o", (unsigned int)e->mode);
    printf("\t%u/%u", e->uid, e->gid);

    if (e->type == BOM_PATH_TYPE_FILE) {
        printf("\t%llu\t%u", (unsigned long long)e->size, e->checksum);
        if (o->print_mtime) {
            char tbuf[64];
            format_time_str(e->mtime, tbuf, sizeof(tbuf));
            printf("\t%s", tbuf);
        }
    } else if (e->type == BOM_PATH_TYPE_LINK) {
        printf("\t%llu\t%u\t%s", (unsigned long long)e->size, e->checksum,
               e->link_target ? e->link_target : "");
    } else if (e->type == BOM_PATH_TYPE_DEVICE) {
        printf("\t%u", e->dev_type);
    }
    putchar('\n');
    return 0;
}

static void usage(void) {
    fprintf(stderr,
        "usage: lsbom [-b] [-c] [-d] [-f] [-l] [-m] [-s] [-x] [--arch arch] [-p flags] bom ...\n");
    exit(1);
}

int main(int argc, char *argv[]) {
    static const struct option longopts[] = {
        { "arch", required_argument, NULL, 'A' },
        { "help", no_argument,       NULL, 'h' },
        { NULL,   0,                 NULL, 0 }
    };
    struct lsbom_opts opts;
    memset(&opts, 0, sizeof(opts));

    int ch;
    while ((ch = getopt_long(argc, argv, "bcdfhlmp:sx", longopts, NULL)) != -1) {
        switch (ch) {
        case 'b': opts.inc_bdev = true; break;
        case 'c': opts.inc_cdev = true; break;
        case 'd': opts.inc_dirs = true; break;
        case 'f': opts.inc_files = true; break;
        case 'l': opts.inc_links = true; break;
        case 'm': opts.print_mtime = true; break;
        case 'p': opts.print_fmt = optarg; break;
        case 's': opts.only_paths = true; break;
        case 'x': opts.no_modes = true; break;
        case 'A': opts.arch = optarg; break;
        case 'h':
        default:
            usage();
        }
    }

    opts.inc_all = !(opts.inc_files || opts.inc_dirs || opts.inc_links ||
                     opts.inc_cdev || opts.inc_bdev);

    argc -= optind;
    argv += optind;
    if (argc < 1)
        usage();

    int rc = 0;
    for (int i = 0; i < argc; i++) {
        struct bom_context_memory mem = bom_context_memory_file(argv[i], false, 0);
        if (!mem.data) {
            warnx("can't open %s", argv[i]);
            rc = 1;
            continue;
        }
        struct bom_context *ctx = bom_alloc_load(mem);
        if (!ctx) {
            warnx("invalid BOM file: %s", argv[i]);
            rc = 1;
            continue;
        }
        if (bom_paths_iterate(ctx, on_entry, &opts) != 0) {
            warnx("failed to iterate Paths in %s", argv[i]);
            rc = 1;
        }
        bom_free(ctx);
    }
    return rc;
}
