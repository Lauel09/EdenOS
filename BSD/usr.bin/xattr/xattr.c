/* SPDX-License-Identifier: MPL-2.0 */
/*
 * xattr -- display and manipulate extended attributes (Apple parity).
 * Wraps Darwin getxattr/setxattr/listxattr/removexattr (<sys/xattr.h>).
 */

#include <ctype.h>
#include <dirent.h>
#include <err.h>
#include <errno.h>
#include <getopt.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>

enum xattr_mode {
    MODE_LIST = 0,
    MODE_PRINT,
    MODE_WRITE,
    MODE_DELETE,
    MODE_CLEAR,
};

struct xattr_opts {
    enum xattr_mode mode;
    bool long_fmt;
    bool recursive;
    bool nofollow;
    bool verbose;
    bool hex_mode;
    const char *attr_name;
    const uint8_t *write_val;
    size_t write_len;
    bool multi_file;
};

static bool is_printable_text(const uint8_t *buf, size_t len) {
    for (size_t i = 0; i < len; i++) {
        uint8_t c = buf[i];
        if (c == 0) return false;
        if (!isprint(c) && c != '\t' && c != '\n' && c != '\r')
            return false;
    }
    return true;
}

static void print_hex_dump(const uint8_t *buf, size_t len) {
    for (size_t off = 0; off < len; off += 16) {
        printf("%08zX ", off);
        for (size_t i = 0; i < 16; i++) {
            if (off + i < len)
                printf(" %02X", buf[off + i]);
            else
                fputs("   ", stdout);
        }
        fputs("  |", stdout);
        for (size_t i = 0; i < 16 && off + i < len; i++) {
            uint8_t c = buf[off + i];
            putchar((c >= 0x20 && c < 0x7f) ? (int)c : '.');
        }
        fputs("|\n", stdout);
    }
    printf("%08zX\n", len);
}

static void print_hex_bytes(const uint8_t *buf, size_t len) {
    for (size_t i = 0; i < len; i++) {
        if (i > 0) putchar(' ');
        printf("%02X", buf[i]);
    }
    putchar('\n');
}

static int parse_hex_string(const char *s, uint8_t **out_buf, size_t *out_len) {
    size_t cap = strlen(s) / 2 + 1;
    uint8_t *buf = malloc(cap ? cap : 1);
    if (!buf) return -1;
    size_t n = 0;
    const char *p = s;
    while (*p) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        if (!isxdigit((unsigned char)p[0]) || !isxdigit((unsigned char)p[1])) {
            free(buf);
            return -1;
        }
        char pair[3] = { p[0], p[1], '\0' };
        buf[n++] = (uint8_t)strtoul(pair, NULL, 16);
        p += 2;
    }
    *out_buf = buf;
    *out_len = n;
    return 0;
}

static int process_one(const char *path, const struct xattr_opts *o) {
    int xflags = o->nofollow ? XATTR_NOFOLLOW : 0;
    bool show_file = o->verbose || o->multi_file || o->recursive;

    switch (o->mode) {
    case MODE_LIST: {
        ssize_t nsz = listxattr(path, NULL, 0, xflags);
        if (nsz < 0) {
            warn("%s", path);
            return 1;
        }
        if (nsz == 0)
            return 0;
        char *names = malloc((size_t)nsz + 1);
        if (!names) return 1;
        nsz = listxattr(path, names, (size_t)nsz, xflags);
        if (nsz < 0) {
            warn("%s", path);
            free(names);
            return 1;
        }
        ssize_t pos = 0;
        while (pos < nsz) {
            const char *name = names + pos;
            size_t nlen = strlen(name);
            pos += (ssize_t)nlen + 1;
            if (!o->long_fmt) {
                if (show_file) printf("%s: ", path);
                printf("%s\n", name);
            } else {
                ssize_t vsz = getxattr(path, name, NULL, 0, 0, xflags);
                if (vsz < 0) {
                    warn("%s: %s", path, name);
                    continue;
                }
                uint8_t *val = malloc((size_t)vsz + 1);
                if (!val) continue;
                if (vsz > 0)
                    vsz = getxattr(path, name, val, (size_t)vsz, 0, xflags);
                if (vsz < 0) {
                    free(val);
                    continue;
                }
                val[vsz] = 0;
                if (show_file) printf("%s: ", path);
                if (o->hex_mode || !is_printable_text(val, (size_t)vsz)) {
                    printf("%s:\n", name);
                    print_hex_dump(val, (size_t)vsz);
                } else {
                    printf("%s: %.*s\n", name, (int)vsz, (const char *)val);
                }
                free(val);
            }
        }
        free(names);
        return 0;
    }

    case MODE_PRINT: {
        ssize_t vsz = getxattr(path, o->attr_name, NULL, 0, 0, xflags);
        if (vsz < 0) {
            warnx("%s: No such xattr: %s", path, o->attr_name);
            return 1;
        }
        uint8_t *val = malloc((size_t)vsz + 1);
        if (!val) return 1;
        if (vsz > 0)
            vsz = getxattr(path, o->attr_name, val, (size_t)vsz, 0, xflags);
        if (vsz < 0) {
            warn("%s", path);
            free(val);
            return 1;
        }
        val[vsz] = 0;
        if (show_file) printf("%s: ", path);
        if (o->hex_mode || !is_printable_text(val, (size_t)vsz)) {
            print_hex_bytes(val, (size_t)vsz);
        } else {
            fwrite(val, 1, (size_t)vsz, stdout);
            if (vsz == 0 || val[vsz - 1] != '\n')
                putchar('\n');
        }
        free(val);
        return 0;
    }

    case MODE_WRITE: {
        if (setxattr(path, o->attr_name, o->write_val, o->write_len, 0, xflags) < 0) {
            warn("%s", path);
            return 1;
        }
        return 0;
    }

    case MODE_DELETE: {
        if (removexattr(path, o->attr_name, xflags) < 0) {
            if (errno == ENOATTR) {
                if (!o->recursive) {
                    warnx("%s: No such xattr: %s", path, o->attr_name);
                    return 1;
                }
                return 0;
            }
            warn("%s", path);
            return 1;
        }
        return 0;
    }

    case MODE_CLEAR: {
        ssize_t nsz = listxattr(path, NULL, 0, xflags);
        if (nsz < 0) {
            warn("%s", path);
            return 1;
        }
        if (nsz == 0)
            return 0;
        char *names = malloc((size_t)nsz + 1);
        if (!names) return 1;
        nsz = listxattr(path, names, (size_t)nsz, xflags);
        if (nsz < 0) {
            free(names);
            return 1;
        }
        int rc = 0;
        ssize_t pos = 0;
        while (pos < nsz) {
            const char *name = names + pos;
            pos += (ssize_t)strlen(name) + 1;
            if (removexattr(path, name, xflags) < 0 && errno != ENOATTR) {
                warn("%s: %s", path, name);
                rc = 1;
            }
        }
        free(names);
        return rc;
    }
    }
    return 0;
}

static int walk_path(const char *path, const struct xattr_opts *o) {
    int rc = process_one(path, o);
    if (!o->recursive)
        return rc;

    struct stat st;
    if (lstat(path, &st) < 0 || !S_ISDIR(st.st_mode))
        return rc;

    DIR *d = opendir(path);
    if (!d) {
        warn("%s", path);
        return 1;
    }
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
            continue;
        char child[PATH_MAX];
        snprintf(child, sizeof(child), "%s/%s", path, de->d_name);
        if (walk_path(child, o) != 0)
            rc = 1;
    }
    closedir(d);
    return rc;
}

static void usage(void) {
    fprintf(stderr,
        "usage: xattr [-l] [-r] [-s] [-v] [-x] file [file ...]\n"
        "       xattr -p [-l] [-r] [-s] [-v] [-x] attr_name file [file ...]\n"
        "       xattr -w [-r] [-s] [-x] attr_name attr_value file [file ...]\n"
        "       xattr -d [-r] [-s] attr_name file [file ...]\n"
        "       xattr -c [-r] [-s] file [file ...]\n");
    exit(1);
}

int main(int argc, char *argv[]) {
    struct xattr_opts o;
    memset(&o, 0, sizeof(o));
    o.mode = MODE_LIST;

    int ch;
    while ((ch = getopt(argc, argv, "cdhlprsvwx")) != -1) {
        switch (ch) {
        case 'c': o.mode = MODE_CLEAR; break;
        case 'd': o.mode = MODE_DELETE; break;
        case 'p': o.mode = MODE_PRINT; break;
        case 'w': o.mode = MODE_WRITE; break;
        case 'l': o.long_fmt = true; break;
        case 'r': o.recursive = true; break;
        case 's': o.nofollow = true; break;
        case 'v': o.verbose = true; break;
        case 'x': o.hex_mode = true; break;
        case 'h':
        default:
            usage();
        }
    }

    argc -= optind;
    argv += optind;

    uint8_t *hex_alloc = NULL;
    if (o.mode == MODE_PRINT || o.mode == MODE_DELETE) {
        if (argc < 2) usage();
        o.attr_name = argv[0];
        argv++;
        argc--;
    } else if (o.mode == MODE_WRITE) {
        if (argc < 3) usage();
        o.attr_name = argv[0];
        if (o.hex_mode) {
            if (parse_hex_string(argv[1], &hex_alloc, &o.write_len) != 0)
                errx(1, "invalid hexadecimal value");
            o.write_val = hex_alloc;
        } else {
            o.write_val = (const uint8_t *)argv[1];
            o.write_len = strlen(argv[1]);
        }
        argv += 2;
        argc -= 2;
    } else {
        if (argc < 1) usage();
    }

    o.multi_file = (argc > 1);
    int rc = 0;
    for (int i = 0; i < argc; i++) {
        if (walk_path(argv[i], &o) != 0)
            rc = 1;
    }
    free(hex_alloc);
    return rc;
}
