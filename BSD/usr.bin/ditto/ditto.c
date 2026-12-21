/* SPDX-License-Identifier: MPL-2.0 */
/*
 * ditto -- copy directory hierarchies, create and extract archives (Apple parity).
 *
 * Supports:
 *   - Copy mode: preserves symlinks, hardlinks, permissions, mtime, chflags, xattrs.
 *   - Archive create (-c) & extract (-x):
 *       default: CPIO (odc), -z (gzip), -j (bzip2)
 *       -k: PKZip format (with AppleDouble/metadata sidecar for xattrs, chflags, hardlinks)
 *       --keepParent: include basename of src as top-level directory in archive
 *       --sequesterRsrc: store sidecar metadata under __MACOSX/._<name>
 *       -V / -v: verbose, -n / --nooverwrite, --noqtn, --norsrc
 */

#include <archive.h>
#include <archive_entry.h>
#include <copyfile.h>
#include <dirent.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <libgen.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/xattr.h>
#include <unistd.h>

enum {
    OPT_KEEP_PARENT = 256,
    OPT_SEQUESTER_RSRC,
    OPT_NORSRC,
    OPT_NOQTN,
    OPT_RSRC,
    OPT_FORMAT,
};

static int opt_verbose = 0;
static int opt_no_overwrite = 0;
static int opt_create = 0;
static int opt_extract = 0;
static int opt_pkzip = 0;
static int opt_gzip = 0;
static int opt_bzip2 = 0;
static int opt_keep_parent = 0;
static int opt_sequester = 0;
static int opt_norsrc = 0;
static int opt_noqtn = 0;
static const char *opt_format = NULL;

/* --- Hardlink tracker (dev, ino) -> first path --- */
struct hl_entry {
    dev_t dev;
    ino_t ino;
    char *path;
};

struct hl_table {
    struct hl_entry *items;
    size_t count;
    size_t cap;
};

static const char *hl_lookup_or_add(struct hl_table *t, dev_t dev, ino_t ino, const char *path) {
    for (size_t i = 0; i < t->count; i++) {
        if (t->items[i].dev == dev && t->items[i].ino == ino)
            return t->items[i].path;
    }
    if (t->count == t->cap) {
        size_t nc = t->cap ? t->cap * 2 : 32;
        struct hl_entry *p = realloc(t->items, nc * sizeof(*p));
        if (!p) return NULL;
        t->items = p;
        t->cap = nc;
    }
    t->items[t->count].dev = dev;
    t->items[t->count].ino = ino;
    t->items[t->count].path = strdup(path);
    t->count++;
    return NULL;
}

static void hl_free(struct hl_table *t) {
    for (size_t i = 0; i < t->count; i++)
        free(t->items[i].path);
    free(t->items);
    memset(t, 0, sizeof(*t));
}

/* --- Metadata sidecar format for PKZip round-trip (xattrs + chflags + hardlink) --- */
/* Magic: "EDAD" (4) + version (4=1) + flags (4) + hlink_len (4) + nxattrs (4) + hlink + xattrs */
static void wr_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)((v >> 16) & 0xff);
    p[2] = (uint8_t)((v >> 8) & 0xff);
    p[3] = (uint8_t)(v & 0xff);
}
static uint32_t rd_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

static uint8_t *pack_sidecar_meta(const char *fs_path, uint32_t st_flags,
                                  const char *hardlink_target, size_t *out_len) {
    *out_len = 0;
    ssize_t list_sz = listxattr(fs_path, NULL, 0, XATTR_NOFOLLOW);
    char *xnames = NULL;
    if (list_sz > 0) {
        xnames = malloc((size_t)list_sz + 1);
        if (xnames) {
            list_sz = listxattr(fs_path, xnames, (size_t)list_sz, XATTR_NOFOLLOW);
            if (list_sz < 0) { free(xnames); xnames = NULL; list_sz = 0; }
        }
    } else {
        list_sz = 0;
    }

    uint32_t nxattrs = 0;
    size_t xtotal = 0;
    for (ssize_t pos = 0; pos < list_sz; ) {
        const char *nm = xnames + pos;
        size_t nlen = strlen(nm);
        pos += (ssize_t)nlen + 1;
        if (opt_noqtn && strcmp(nm, "com.apple.quarantine") == 0) continue;
        if (opt_norsrc && strcmp(nm, "com.apple.ResourceFork") == 0) continue;
        ssize_t vsz = getxattr(fs_path, nm, NULL, 0, 0, XATTR_NOFOLLOW);
        if (vsz < 0) continue;
        nxattrs++;
        xtotal += 4 + nlen + 4 + (size_t)vsz;
    }

    uint32_t hlen = hardlink_target ? (uint32_t)strlen(hardlink_target) : 0;
    if (st_flags == 0 && hlen == 0 && nxattrs == 0) {
        free(xnames);
        return NULL;
    }

    size_t total = 20 + hlen + xtotal;
    uint8_t *buf = malloc(total);
    if (!buf) { free(xnames); return NULL; }

    memcpy(buf + 0, "EDAD", 4);
    wr_be32(buf + 4, 1);
    wr_be32(buf + 8, st_flags);
    wr_be32(buf + 12, hlen);
    wr_be32(buf + 16, nxattrs);
    size_t off = 20;
    if (hlen > 0) {
        memcpy(buf + off, hardlink_target, hlen);
        off += hlen;
    }
    for (ssize_t pos = 0; pos < list_sz; ) {
        const char *nm = xnames + pos;
        size_t nlen = strlen(nm);
        pos += (ssize_t)nlen + 1;
        if (opt_noqtn && strcmp(nm, "com.apple.quarantine") == 0) continue;
        if (opt_norsrc && strcmp(nm, "com.apple.ResourceFork") == 0) continue;
        ssize_t vsz = getxattr(fs_path, nm, NULL, 0, 0, XATTR_NOFOLLOW);
        if (vsz < 0) continue;
        wr_be32(buf + off, (uint32_t)nlen); off += 4;
        memcpy(buf + off, nm, nlen); off += nlen;
        wr_be32(buf + off, (uint32_t)vsz); off += 4;
        if (vsz > 0) {
            (void)getxattr(fs_path, nm, buf + off, (size_t)vsz, 0, XATTR_NOFOLLOW);
            off += (size_t)vsz;
        }
    }
    free(xnames);
    *out_len = off;
    return buf;
}

static void make_sidecar_name(const char *rel, char *out, size_t out_sz) {
    const char *sl = strrchr(rel, '/');
    const char *prefix = opt_sequester ? "__MACOSX/" : "";
    if (sl) {
        size_t dlen = (size_t)(sl - rel);
        snprintf(out, out_sz, "%s%.*s/._%s", prefix, (int)dlen, rel, sl + 1);
    } else {
        snprintf(out, out_sz, "%s._%s", prefix, rel);
    }
}

static bool is_sidecar_name(const char *name, char *target_rel, size_t target_sz) {
    const char *p = name;
    if (strncmp(p, "__MACOSX/", 9) == 0)
        p += 9;
    const char *sl = strrchr(p, '/');
    const char *base = sl ? sl + 1 : p;
    if (strncmp(base, "._", 2) != 0)
        return false;
    if (sl) {
        size_t dlen = (size_t)(sl - p);
        snprintf(target_rel, target_sz, "%.*s/%s", (int)dlen, p, base + 2);
    } else {
        snprintf(target_rel, target_sz, "%s", base + 2);
    }
    return true;
}

static void apply_sidecar_meta(const char *dest_root, const char *target_rel,
                               const uint8_t *buf, size_t len) {
    if (len < 20 || memcmp(buf, "EDAD", 4) != 0 || rd_be32(buf + 4) != 1)
        return;
    uint32_t st_flags = rd_be32(buf + 8);
    uint32_t hlen = rd_be32(buf + 12);
    uint32_t nxattrs = rd_be32(buf + 16);
    size_t off = 20;
    if (off + hlen > len) return;

    char target_path[PATH_MAX];
    snprintf(target_path, sizeof(target_path), "%s/%s", dest_root, target_rel);

    if (hlen > 0) {
        char hrel[PATH_MAX], hpath[PATH_MAX];
        if (hlen >= sizeof(hrel)) hlen = sizeof(hrel) - 1;
        memcpy(hrel, buf + off, hlen);
        hrel[hlen] = '\0';
        snprintf(hpath, sizeof(hpath), "%s/%s", dest_root, hrel);
        struct stat hst;
        if (lstat(hpath, &hst) == 0) {
            unlink(target_path);
            (void)link(hpath, target_path);
        }
    }
    off += hlen;

    for (uint32_t i = 0; i < nxattrs && off + 8 <= len; i++) {
        uint32_t nlen = rd_be32(buf + off); off += 4;
        if (off + nlen + 4 > len) break;
        char nm[XATTR_MAXNAMELEN + 1];
        if (nlen >= sizeof(nm)) break;
        memcpy(nm, buf + off, nlen);
        nm[nlen] = '\0';
        off += nlen;
        uint32_t vlen = rd_be32(buf + off); off += 4;
        if (off + vlen > len) break;
        if (!(opt_noqtn && strcmp(nm, "com.apple.quarantine") == 0))
            (void)setxattr(target_path, nm, buf + off, vlen, 0, XATTR_NOFOLLOW);
        off += vlen;
    }

    if (st_flags != 0)
        (void)lchflags(target_path, st_flags);
}

/* Deferred sidecars (applied after all files are extracted so target exists) */
struct deferred_sidecar {
    char    *target_rel;
    uint8_t *data;
    size_t   len;
};

struct sidecar_vec {
    struct deferred_sidecar *items;
    size_t count;
    size_t cap;
};

static void sidecar_push(struct sidecar_vec *v, const char *rel, const uint8_t *data, size_t len) {
    if (v->count == v->cap) {
        size_t nc = v->cap ? v->cap * 2 : 16;
        struct deferred_sidecar *p = realloc(v->items, nc * sizeof(*p));
        if (!p) return;
        v->items = p;
        v->cap = nc;
    }
    v->items[v->count].target_rel = strdup(rel);
    v->items[v->count].data = malloc(len);
    if (v->items[v->count].data)
        memcpy(v->items[v->count].data, data, len);
    v->items[v->count].len = len;
    v->count++;
}

static void sidecar_free(struct sidecar_vec *v) {
    for (size_t i = 0; i < v->count; i++) {
        free(v->items[i].target_rel);
        free(v->items[i].data);
    }
    free(v->items);
    memset(v, 0, sizeof(*v));
}

/* --- Copy mode (preserving symlinks, hardlinks, perms, chflags, xattrs) --- */
static void copy_xattrs(const char *src, const char *dst) {
    ssize_t sz = listxattr(src, NULL, 0, XATTR_NOFOLLOW);
    if (sz <= 0) return;
    char *names = malloc((size_t)sz + 1);
    if (!names) return;
    sz = listxattr(src, names, (size_t)sz, XATTR_NOFOLLOW);
    if (sz <= 0) { free(names); return; }
    for (ssize_t pos = 0; pos < sz; ) {
        const char *nm = names + pos;
        pos += (ssize_t)strlen(nm) + 1;
        if (opt_noqtn && strcmp(nm, "com.apple.quarantine") == 0) continue;
        if (opt_norsrc && strcmp(nm, "com.apple.ResourceFork") == 0) continue;
        ssize_t vsz = getxattr(src, nm, NULL, 0, 0, XATTR_NOFOLLOW);
        if (vsz < 0) continue;
        uint8_t *val = malloc((size_t)vsz + 1);
        if (!val) continue;
        if (vsz == 0 || getxattr(src, nm, val, (size_t)vsz, 0, XATTR_NOFOLLOW) >= 0)
            (void)setxattr(dst, nm, val, (size_t)vsz, 0, XATTR_NOFOLLOW);
        free(val);
    }
    free(names);
}

static int copy_tree(const char *src, const char *dst, struct hl_table *hl) {
    struct stat st;
    if (lstat(src, &st) < 0) {
        warn("%s", src);
        return -1;
    }

    if (opt_verbose)
        printf("copying %s\n", src);

    if (S_ISDIR(st.st_mode)) {
        if (mkdir(dst, st.st_mode & 07777) < 0 && errno != EEXIST) {
            warn("mkdir %s", dst);
            return -1;
        }
        DIR *d = opendir(src);
        if (!d) { warn("%s", src); return -1; }
        struct dirent *de;
        int rc = 0;
        while ((de = readdir(d)) != NULL) {
            if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
                continue;
            char csrc[PATH_MAX], cdst[PATH_MAX];
            snprintf(csrc, sizeof(csrc), "%s/%s", src, de->d_name);
            snprintf(cdst, sizeof(cdst), "%s/%s", dst, de->d_name);
            if (copy_tree(csrc, cdst, hl) != 0)
                rc = -1;
        }
        closedir(d);
        chmod(dst, st.st_mode & 07777);
        copy_xattrs(src, dst);
        if (st.st_flags) (void)chflags(dst, st.st_flags);
        return rc;
    }

    if (opt_no_overwrite) {
        struct stat dstst;
        if (lstat(dst, &dstst) == 0)
            return 0;
    }

    if (S_ISLNK(st.st_mode)) {
        char target[PATH_MAX];
        ssize_t n = readlink(src, target, sizeof(target) - 1);
        if (n < 0) { warn("readlink %s", src); return -1; }
        target[n] = '\0';
        unlink(dst);
        if (symlink(target, dst) < 0) { warn("symlink %s", dst); return -1; }
        copy_xattrs(src, dst);
        return 0;
    }

    if (S_ISREG(st.st_mode)) {
        if (st.st_nlink > 1) {
            const char *prev = hl_lookup_or_add(hl, st.st_dev, st.st_ino, dst);
            if (prev) {
                unlink(dst);
                if (link(prev, dst) == 0)
                    return 0;
            }
        }
        int in_fd = open(src, O_RDONLY);
        if (in_fd < 0) { warn("%s", src); return -1; }
        unlink(dst);
        int out_fd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, st.st_mode & 07777);
        if (out_fd < 0) { warn("%s", dst); close(in_fd); return -1; }
        char buf[65536];
        ssize_t n;
        int rc = 0;
        while ((n = read(in_fd, buf, sizeof(buf))) > 0) {
            if (write(out_fd, buf, (size_t)n) != n) { warn("write %s", dst); rc = -1; break; }
        }
        fchmod(out_fd, st.st_mode & 07777);
        close(in_fd);
        close(out_fd);
        struct timeval tv[2] = {
            { st.st_atime, 0 },
            { st.st_mtime, 0 },
        };
        (void)utimes(dst, tv);
        copy_xattrs(src, dst);
        if (st.st_flags) (void)chflags(dst, st.st_flags);
        return rc;
    }

    return 0;
}

/* --- Archive create (-c) --- */
static int add_tree_to_archive(struct archive *a, const char *fs_path,
                               const char *rel_path, struct hl_table *hl) {
    struct stat st;
    if (lstat(fs_path, &st) < 0) {
        warn("%s", fs_path);
        return -1;
    }

    if (rel_path[0] != '\0') {
        const char *hl_target = NULL;
        if (S_ISREG(st.st_mode) && st.st_nlink > 1)
            hl_target = hl_lookup_or_add(hl, st.st_dev, st.st_ino, rel_path);

        struct archive_entry *e = archive_entry_new();
        archive_entry_set_pathname(e, rel_path);
        archive_entry_copy_stat(e, &st);

        if (S_ISLNK(st.st_mode)) {
            char target[PATH_MAX];
            ssize_t n = readlink(fs_path, target, sizeof(target) - 1);
            if (n < 0) { warn("readlink %s", fs_path); archive_entry_free(e); return -1; }
            target[n] = '\0';
            archive_entry_set_symlink(e, target);
            archive_entry_set_size(e, 0);
        } else if (!opt_pkzip && hl_target) {
            /* CPIO / PAX native hardlink */
            archive_entry_set_hardlink(e, hl_target);
            archive_entry_set_size(e, 0);
        } else if (S_ISDIR(st.st_mode)) {
            archive_entry_set_size(e, 0);
        }

        /* Attach xattrs directly for PAX/CPIO; for PKZip emit sidecar entry */
        if (!opt_pkzip) {
            ssize_t xsz = listxattr(fs_path, NULL, 0, XATTR_NOFOLLOW);
            if (xsz > 0) {
                char *xnames = malloc((size_t)xsz + 1);
                if (xnames && listxattr(fs_path, xnames, (size_t)xsz, XATTR_NOFOLLOW) == xsz) {
                    for (ssize_t pos = 0; pos < xsz; ) {
                        const char *nm = xnames + pos;
                        pos += (ssize_t)strlen(nm) + 1;
                        if (opt_noqtn && strcmp(nm, "com.apple.quarantine") == 0) continue;
                        if (opt_norsrc && strcmp(nm, "com.apple.ResourceFork") == 0) continue;
                        ssize_t vsz = getxattr(fs_path, nm, NULL, 0, 0, XATTR_NOFOLLOW);
                        if (vsz >= 0) {
                            uint8_t *val = malloc((size_t)vsz + 1);
                            if (val) {
                                if (vsz == 0 || getxattr(fs_path, nm, val, (size_t)vsz, 0, XATTR_NOFOLLOW) >= 0)
                                    archive_entry_xattr_add_entry(e, nm, val, (size_t)vsz);
                                free(val);
                            }
                        }
                    }
                }
                free(xnames);
            }
        }

        if (opt_verbose)
            printf("adding %s\n", rel_path);

        if (archive_write_header(a, e) != ARCHIVE_OK) {
            warnx("%s: %s", fs_path, archive_error_string(a));
            archive_entry_free(e);
            return -1;
        }
        if (S_ISREG(st.st_mode) && (opt_pkzip || !hl_target)) {
            int fd = open(fs_path, O_RDONLY);
            if (fd < 0) { warn("%s", fs_path); archive_entry_free(e); return -1; }
            char buf[65536];
            ssize_t n;
            while ((n = read(fd, buf, sizeof(buf))) > 0) {
                if (archive_write_data(a, buf, (size_t)n) < 0) {
                    warnx("%s: %s", fs_path, archive_error_string(a));
                    close(fd);
                    archive_entry_free(e);
                    return -1;
                }
            }
            close(fd);
        }
        archive_write_finish_entry(a);
        archive_entry_free(e);

        /* For PKZip, emit sidecar if file has xattrs, chflags, or hardlink target */
        if (opt_pkzip) {
            size_t mlen = 0;
            uint8_t *mdata = pack_sidecar_meta(fs_path, (uint32_t)st.st_flags, hl_target, &mlen);
            if (mdata && mlen > 0) {
                char sc_name[PATH_MAX];
                make_sidecar_name(rel_path, sc_name, sizeof(sc_name));
                struct archive_entry *se = archive_entry_new();
                archive_entry_set_pathname(se, sc_name);
                archive_entry_set_filetype(se, AE_IFREG);
                archive_entry_set_perm(se, 0644);
                archive_entry_set_size(se, (la_int64_t)mlen);
                if (archive_write_header(a, se) == ARCHIVE_OK) {
                    archive_write_data(a, mdata, mlen);
                    archive_write_finish_entry(a);
                }
                archive_entry_free(se);
            }
            free(mdata);
        }
    }

    if (S_ISDIR(st.st_mode)) {
        DIR *d = opendir(fs_path);
        if (!d) { warn("%s", fs_path); return -1; }
        struct dirent *de;
        int rc = 0;
        while ((de = readdir(d)) != NULL) {
            if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
                continue;
            char cpath[PATH_MAX], crel[PATH_MAX];
            snprintf(cpath, sizeof(cpath), "%s/%s", fs_path, de->d_name);
            if (rel_path[0] != '\0')
                snprintf(crel, sizeof(crel), "%s/%s", rel_path, de->d_name);
            else
                snprintf(crel, sizeof(crel), "%s", de->d_name);
            if (add_tree_to_archive(a, cpath, crel, hl) != 0) {
                rc = -1;
                break;
            }
        }
        closedir(d);
        return rc;
    }
    return 0;
}

static int do_create(const char *src, const char *dst) {
    struct archive *a = archive_write_new();
    if (!a) return -1;

    if (opt_pkzip || (opt_format && strcmp(opt_format, "zip") == 0)) {
        opt_pkzip = 1;
        archive_write_set_format_zip(a);
    } else if (opt_format && strcmp(opt_format, "pax") == 0) {
        archive_write_set_format_pax_restricted(a);
        if (opt_gzip) archive_write_add_filter_gzip(a);
        else if (opt_bzip2) archive_write_add_filter_bzip2(a);
    } else {
        /* Apple ditto default archive format is CPIO (odc) */
        archive_write_set_format_cpio(a);
        if (opt_gzip) archive_write_add_filter_gzip(a);
        else if (opt_bzip2) archive_write_add_filter_bzip2(a);
    }

    int open_rc = (strcmp(dst, "-") == 0)
        ? archive_write_open_fd(a, STDOUT_FILENO)
        : archive_write_open_filename(a, dst);
    if (open_rc != ARCHIVE_OK) {
        warnx("%s: %s", dst, archive_error_string(a));
        archive_write_free(a);
        return -1;
    }

    char src_clean[PATH_MAX];
    snprintf(src_clean, sizeof(src_clean), "%s", src);
    size_t slen = strlen(src_clean);
    while (slen > 1 && src_clean[slen - 1] == '/')
        src_clean[--slen] = '\0';

    char rel_root[PATH_MAX];
    if (opt_keep_parent) {
        char copy[PATH_MAX];
        snprintf(copy, sizeof(copy), "%s", src_clean);
        snprintf(rel_root, sizeof(rel_root), "%s", basename(copy));
    } else {
        rel_root[0] = '\0';
    }

    struct hl_table hl;
    memset(&hl, 0, sizeof(hl));
    int rc = add_tree_to_archive(a, src_clean, rel_root, &hl);
    hl_free(&hl);

    archive_write_close(a);
    archive_write_free(a);
    return rc;
}

/* --- Archive extract (-x) --- */
static void mkdir_p(const char *path) {
    char tmp[PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            (void)mkdir(tmp, 0755);
            *p = '/';
        }
    }
    (void)mkdir(tmp, 0755);
}

static int do_extract(const char *src, const char *dst) {
    struct archive *a = archive_read_new();
    archive_read_support_filter_all(a);
    archive_read_support_format_all(a);

    int open_rc = (strcmp(src, "-") == 0)
        ? archive_read_open_fd(a, STDIN_FILENO, 65536)
        : archive_read_open_filename(a, src, 65536);
    if (open_rc != ARCHIVE_OK) {
        warnx("%s: %s", src, archive_error_string(a));
        archive_read_free(a);
        return -1;
    }

    mkdir_p(dst);

    struct sidecar_vec sidecars;
    memset(&sidecars, 0, sizeof(sidecars));

    struct archive_entry *e;
    int r, rc = 0;
    while ((r = archive_read_next_header(a, &e)) == ARCHIVE_OK) {
        const char *name = archive_entry_pathname(e);
        if (!name || name[0] == '\0') continue;
        while (strncmp(name, "./", 2) == 0) name += 2;
        if (name[0] == '\0' || strcmp(name, ".") == 0) continue;
        if (name[0] == '/' || strstr(name, "../") != NULL || strcmp(name, "..") == 0) {
            warnx("skipped %s (path traversal)", name);
            archive_read_data_skip(a);
            continue;
        }

        /* Intercept sidecar metadata files (._* or __MACOSX/._*) */
        char target_rel[PATH_MAX];
        if (is_sidecar_name(name, target_rel, sizeof(target_rel))) {
            size_t cap = 4096, len = 0;
            uint8_t *buf = malloc(cap);
            const void *blk;
            size_t bsz;
            la_int64_t boff;
            while (archive_read_data_block(a, &blk, &bsz, &boff) == ARCHIVE_OK) {
                if (len + bsz > cap) {
                    while (len + bsz > cap) cap *= 2;
                    uint8_t *nb = realloc(buf, cap);
                    if (!nb) { free(buf); buf = NULL; break; }
                    buf = nb;
                }
                memcpy(buf + len, blk, bsz);
                len += bsz;
            }
            if (buf && len >= 20 && memcmp(buf, "EDAD", 4) == 0)
                sidecar_push(&sidecars, target_rel, buf, len);
            free(buf);
            continue;
        }
        if (strncmp(name, "__MACOSX/", 9) == 0 || strcmp(name, "__MACOSX") == 0) {
            archive_read_data_skip(a);
            continue;
        }

        char path[PATH_MAX];
        snprintf(path, sizeof(path), "%s/%s", dst, name);
        char parent[PATH_MAX];
        snprintf(parent, sizeof(parent), "%s", path);
        char *sl = strrchr(parent, '/');
        if (sl && sl != parent) {
            *sl = '\0';
            mkdir_p(parent);
        }

        mode_t mode = archive_entry_perm(e);
        if (mode == 0) mode = (archive_entry_filetype(e) == AE_IFDIR) ? 0755 : 0644;

        if (archive_entry_filetype(e) == AE_IFDIR) {
            if (mkdir(path, mode) < 0 && errno != EEXIST)
                warn("mkdir %s", path);
            else
                chmod(path, mode);
        } else if (archive_entry_hardlink(e) != NULL) {
            const char *hl = archive_entry_hardlink(e);
            while (strncmp(hl, "./", 2) == 0) hl += 2;
            char hpath[PATH_MAX];
            snprintf(hpath, sizeof(hpath), "%s/%s", dst, hl);
            unlink(path);
            if (link(hpath, path) < 0)
                warn("link %s -> %s", hpath, path);
        } else if (archive_entry_symlink(e) != NULL) {
            unlink(path);
            if (symlink(archive_entry_symlink(e), path) < 0)
                warn("symlink %s", path);
        } else if (archive_entry_filetype(e) == AE_IFREG) {
            unlink(path);
            int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
            if (fd < 0) { warn("open %s", path); rc = -1; continue; }
            const void *blk;
            size_t bsz;
            la_int64_t boff;
            while (archive_read_data_block(a, &blk, &bsz, &boff) == ARCHIVE_OK) {
                if (write(fd, blk, bsz) != (ssize_t)bsz) { warn("write %s", path); rc = -1; break; }
            }
            fchmod(fd, mode);
            close(fd);
        }

        /* Restore native archive xattrs (PAX/CPIO) */
        if (archive_entry_xattr_count(e) > 0) {
            const char *xname;
            const void *xval;
            size_t xlen;
            archive_entry_xattr_reset(e);
            while (archive_entry_xattr_next(e, &xname, &xval, &xlen) == ARCHIVE_OK) {
                if (opt_noqtn && strcmp(xname, "com.apple.quarantine") == 0) continue;
                (void)setxattr(path, xname, xval, xlen, 0, XATTR_NOFOLLOW);
            }
        }

        unsigned long fset = 0, fclr = 0;
        archive_entry_fflags(e, &fset, &fclr);
        if (fset != 0)
            (void)lchflags(path, (u_int)fset);

        if (opt_verbose)
            printf("extracting %s\n", path);
    }

    if (r != ARCHIVE_EOF) {
        warnx("%s: %s", src, archive_error_string(a));
        rc = -1;
    }
    archive_read_free(a);

    /* Apply deferred PKZip sidecar metadata (hardlinks, xattrs, chflags) */
    for (size_t i = 0; i < sidecars.count; i++) {
        apply_sidecar_meta(dst, sidecars.items[i].target_rel,
                           sidecars.items[i].data, sidecars.items[i].len);
    }
    sidecar_free(&sidecars);
    return rc;
}

static void usage(void) {
    fprintf(stderr,
        "usage: ditto [-vV] [-n] [--norsrc] [--noqtn] src dst\n"
        "       ditto -c [-k | -z | -j] [--keepParent] [--sequesterRsrc] [-vV] src dst\n"
        "       ditto -x [-k] [-vV] src dst\n");
    exit(1);
}

int main(int argc, char *argv[]) {
    static const struct option longopts[] = {
        { "create",        no_argument,       NULL, 'c' },
        { "extract",       no_argument,       NULL, 'x' },
        { "keepParent",    no_argument,       NULL, OPT_KEEP_PARENT },
        { "sequesterRsrc", no_argument,       NULL, OPT_SEQUESTER_RSRC },
        { "norsrc",        no_argument,       NULL, OPT_NORSRC },
        { "rsrc",          no_argument,       NULL, OPT_RSRC },
        { "noqtn",         no_argument,       NULL, OPT_NOQTN },
        { "format",        required_argument, NULL, OPT_FORMAT },
        { "verbose",       no_argument,       NULL, 'v' },
        { "nooverwrite",   no_argument,       NULL, 'n' },
        { "help",          no_argument,       NULL, 'h' },
        { NULL,            0,                 NULL, 0 }
    };

    int ch;
    while ((ch = getopt_long(argc, argv, "cxkzjvVnh", longopts, NULL)) != -1) {
        switch (ch) {
        case 'c': opt_create = 1; break;
        case 'x': opt_extract = 1; break;
        case 'k': opt_pkzip = 1; break;
        case 'z': opt_gzip = 1; break;
        case 'j': opt_bzip2 = 1; break;
        case 'v':
        case 'V': opt_verbose = 1; break;
        case 'n': opt_no_overwrite = 1; break;
        case OPT_KEEP_PARENT: opt_keep_parent = 1; break;
        case OPT_SEQUESTER_RSRC: opt_sequester = 1; break;
        case OPT_NORSRC: opt_norsrc = 1; break;
        case OPT_RSRC: opt_norsrc = 0; break;
        case OPT_NOQTN: opt_noqtn = 1; break;
        case OPT_FORMAT: opt_format = optarg; break;
        case 'h':
        default:
            usage();
        }
    }

    argc -= optind;
    argv += optind;
    if (argc != 2)
        usage();

    int rc;
    if (opt_create) {
        rc = do_create(argv[0], argv[1]);
    } else if (opt_extract) {
        rc = do_extract(argv[0], argv[1]);
    } else {
        struct hl_table hl;
        memset(&hl, 0, sizeof(hl));
        rc = copy_tree(argv[0], argv[1], &hl);
        hl_free(&hl);
    }
    return rc == 0 ? 0 : 1;
}
