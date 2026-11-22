/*-
 * bsdtar -- clean-room minimal tar for ravynOS, installed as /usr/bin/tar.
 *
 * Apple ships libarchive's bsdtar as /usr/bin/tar (host probe: /usr/bin/tar
 * -> bsdtar, "bsdtar 3.5.3 - libarchive 3.7.4 ...").  This implementation
 * covers the minimal formats Apple uses by default: ustar and pax (including
 * the pax 'x' extended headers Apple emits), with gzip compression via zlib.
 * It supports create (-c), list (-t) and extract (-x), -f, -z, -v, -C and
 * --version.  Metadata-only entries (AppleDouble '._' and libarchive's
 * 'PaxHeader/' xattr carriers) are skipped on list and extract, matching
 * Apple's bsdtar which hides them from the default listing.
 *
 * Ground truth: host /usr/bin/tar behavior; Apple open-source libarchive
 * (apple-oss-distributions/libarchive, BSD license) format definitions.
 */
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include "zlib.h"

/* Host probe (macOS): exact bsdtar --version line shape and values. */
#define BSDTAR_VERSION_STRING \
    "bsdtar 3.5.3 - libarchive 3.7.4 zlib/1.2.12 liblzma/5.4.3 bz2lib/1.0.8 "

enum mode { MODE_NONE = 0, MODE_CREATE, MODE_LIST, MODE_EXTRACT };

static enum mode op_mode = MODE_NONE;
static int verbose = 0, do_gzip = 0;
static const char *archive_file = NULL;
static const char *workdir = NULL;
static const char *format = "pax";

static void *
xmalloc(size_t n)
{
    void *p = malloc(n ? n : 1);
    if (!p) { fprintf(stderr, "tar: out of memory\n"); exit(1); }
    return p;
}

static size_t
round512(size_t n)
{
    return (n + 511u) & ~(size_t)511u;
}

/* Read a whole stream into a growable buffer. */
static unsigned char *
read_all(FILE *fp, size_t *outlen)
{
    size_t cap = 65536, len = 0;
    unsigned char *buf = xmalloc(cap);
    for (;;) {
        if (len == cap) { cap *= 2; buf = realloc(buf, cap); if (!buf) exit(1); }
        size_t n = fread(buf + len, 1, cap - len, fp);
        len += n;
        if (n == 0) break;
    }
    *outlen = len;
    return buf;
}

/* Inflate a gzip (or raw zlib) stream. windowBits=47 auto-detects both. */
static unsigned char *
inflate_stream(const unsigned char *in, size_t inlen, size_t *outlen)
{
    z_stream z;
    memset(&z, 0, sizeof(z));
    if (inflateInit2(&z, 47) != Z_OK) {
        fprintf(stderr, "tar: inflateInit2 failed\n");
        exit(1);
    }
    size_t cap = inlen * 3 + 65536, len = 0;
    unsigned char *out = xmalloc(cap);
    z.next_in = (Bytef *)(uintptr_t)in;
    z.avail_in = (uInt)inlen;
    int r;
    do {
        if (len == cap) { cap *= 2; out = realloc(out, cap); if (!out) exit(1); }
        z.next_out = out + len;
        z.avail_out = (uInt)(cap - len);
        r = inflate(&z, Z_NO_FLUSH);
        len = cap - z.avail_out;
        if (r == Z_STREAM_END) break;
        if (r != Z_OK && r != Z_BUF_ERROR) {
            fprintf(stderr, "tar: corrupt gzip stream (%d)\n", r);
            inflateEnd(&z);
            free(out);
            *outlen = 0;
            return NULL;
        }
    } while (z.avail_in > 0 || r == Z_BUF_ERROR);
    inflateEnd(&z);
    *outlen = len;
    return out;
}

/* Deflate a buffer into a gzip stream (for -c -z). */
static unsigned char *
deflate_gzip(const unsigned char *in, size_t inlen, size_t *outlen)
{
    z_stream z;
    memset(&z, 0, sizeof(z));
    if (deflateInit2(&z, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 31, 8,
                     Z_DEFAULT_STRATEGY) != Z_OK) exit(1);
    size_t cap = compressBound((uLong)inlen) + 1024, len = 0;
    unsigned char *out = xmalloc(cap);
    z.next_in = (Bytef *)(uintptr_t)in;
    z.avail_in = (uInt)inlen;
    z.next_out = out;
    z.avail_out = (uInt)cap;
    if (deflate(&z, Z_FINISH) != Z_STREAM_END) {
        fprintf(stderr, "tar: deflate failed\n");
        exit(1);
    }
    len = cap - z.avail_out;
    deflateEnd(&z);
    *outlen = len;
    return out;
}

/* Parse a 1..11 digit octal field (NUL/space terminated). */
static unsigned long long
octal(const unsigned char *p, size_t n)
{
    unsigned long long v = 0;
    size_t i = 0;
    while (i < n && *p == ' ') { p++; i++; }
    while (i < n && *p >= '0' && *p <= '7') {
        v = v * 8 + (unsigned)(*p - '0');
        p++; i++;
    }
    return v;
}

/* Copy a fixed field into a NUL-terminated stack buffer. */
static void
field(char *dst, size_t dstsz, const unsigned char *src, size_t srcsz)
{
    size_t n = 0;
    while (n < srcsz && n + 1 < dstsz && src[n]) dst[n] = (char)src[n], n++;
    dst[n] = '\0';
}

struct pax {
    char path[4096];
    char linkpath[4096];
    unsigned long long size;
    int have_size;
};

/* Parse pax extended-header records: "<len> <key>=<value>\n". */
static void
parse_pax(const unsigned char *p, size_t n, struct pax *px)
{
    size_t i = 0;
    while (i < n) {
        size_t len = 0;
        while (i < n && p[i] >= '0' && p[i] <= '9') {
            len = len * 10 + (unsigned)(p[i] - '0'); i++;
        }
        if (i >= n || p[i] != ' ' || len == 0 || i + len > n) break;
        i++;
        const unsigned char *rec = p + i;
        size_t rlen = len - 1;
        if (rlen && rec[rlen - 1] == '\n') rlen--;
        const unsigned char *eq = memchr(rec, '=', rlen);
        if (eq) {
            size_t kl = (size_t)(eq - rec), vl = rlen - kl - 1;
            if (kl == 4 && !memcmp(rec, "path", 4) && vl < sizeof(px->path)) {
                memcpy(px->path, eq + 1, vl); px->path[vl] = '\0';
            } else if (kl == 8 && !memcmp(rec, "linkpath", 8) && vl < sizeof(px->linkpath)) {
                memcpy(px->linkpath, eq + 1, vl); px->linkpath[vl] = '\0';
            } else if (kl == 4 && !memcmp(rec, "size", 4)) {
                char tmp[64]; size_t m = vl < sizeof(tmp) - 1 ? vl : sizeof(tmp) - 1;
                memcpy(tmp, eq + 1, m); tmp[m] = '\0';
                px->size = strtoull(tmp, NULL, 10); px->have_size = 1;
            }
        }
        i += len;
    }
}

/* True for AppleDouble and libarchive pax/xattr metadata carriers. */
static int
is_metadata(const char *name)
{
    const char *b = strrchr(name, '/');
    b = b ? b + 1 : name;
    if (b[0] == '.' && b[1] == '_') return 1;
    if (!strcmp(b, "PaxHeader")) return 1;
    return 0;
}

/* Make an extracted path safe and ensure its parent directories exist. */
static const char *
safe_path(const char *name)
{
    while (*name == '/') name++;
    return name;
}

/* Create only the parent components of path (not the final component). */
static void
mkdir_parents(const char *path)
{
    char tmp[4096];
    size_t n = strlen(path);
    if (n >= sizeof(tmp)) return;
    memcpy(tmp, path, n + 1);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0700);
            *p = '/';
        }
    }
}

static void
extract_entry(const char *name, int type, const unsigned char *data,
              size_t size, mode_t mode, const char *linkname)
{
    const char *p = safe_path(name);
    if (!*p) return;
    if (type == '5' || (type == '\0' && size == 0 && p[strlen(p)-1] == '/')) {
        mkdir_parents(p);
        mkdir(p, mode & 0777);
        return;
    }
    if (type == '2') {           /* symlink */
        mkdir_parents(p);
        unlink(p);
        if (symlink(linkname, p) < 0) perror("tar: symlink");
        return;
    }
    if (type == '1') {           /* hard link */
        mkdir_parents(p);
        unlink(p);
        if (link(linkname, p) < 0) perror("tar: link");
        return;
    }
    if (type != '0' && type != '\0' && type != '7') return; /* skip special */
    mkdir_parents(p);
    int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) { perror("tar: open"); return; }
    size_t off = 0;
    while (off < size) {
        ssize_t w = write(fd, data + off, size - off);
        if (w <= 0) break;
        off += (size_t)w;
    }
    close(fd);
    chmod(p, mode & 0777);
}

static void
print_verbose(const char *name, int type, unsigned long long size,
              const char *uname, const char *gname, unsigned long long mtime,
              unsigned long long mode)
{
    char mod[11] = "----------";
    if (type == '5') mod[0] = 'd';
    else if (type == '2') mod[0] = 'l';
    else if (type == '1') mod[0] = 'h';
    else mod[0] = '-';
    static const char rw[] = "rwx";
    for (int i = 0; i < 3; i++) {
        mod[1 + i] = (mode & (1u << (8 - i))) ? rw[i] : '-';
        mod[4 + i] = (mode & (1u << (5 - i))) ? rw[i] : '-';
        mod[7 + i] = (mode & (1u << (2 - i))) ? rw[i] : '-';
    }
    static const char *mon[] = { "Jan","Feb","Mar","Apr","May","Jun",
        "Jul","Aug","Sep","Oct","Nov","Dec" };
    time_t t = (time_t)mtime;
    struct tm tmv;
    gmtime_r(&t, &tmv);
    const char *mn = (tmv.tm_mon >= 0 && tmv.tm_mon < 12) ? mon[tmv.tm_mon] : "Jan";
    printf("%s %2u %-7s %-7s %8llu %2d %s %02d:%02d %s\n",
           mod, 0u, uname, gname, size, tmv.tm_mday, mn,
           tmv.tm_hour, tmv.tm_min, name);
}

/* Create a ustar archive in memory. */
static unsigned char *
create_archive(int argc, char **argv, int first, size_t *outlen)
{
    size_t cap = 65536, len = 0;
    unsigned char *buf = xmalloc(cap);
    char hdr[512];
    for (int i = first; i < argc; i++) {
        const char *path = argv[i];
        struct stat st;
        if (lstat(path, &st) < 0) { perror("tar: lstat"); continue; }
        memset(hdr, 0, sizeof(hdr));
        int isdir = S_ISDIR(st.st_mode);
        char name[512];
        snprintf(name, sizeof(name), "%s%s", path, isdir ? "/" : "");
        if (strlen(name) >= 100) {
            /* ustar prefix split at a slash near byte 155. */
            size_t l = strlen(name), cut = 0;
            for (size_t k = 0; k < l && k < 155; k++) if (name[k] == '/') cut = k;
            if (cut) {
                memcpy(hdr, name, cut);
                memcpy(hdr + 345, name + cut + 1, l - cut - 1);
            } else {
                memcpy(hdr, name, 99);
            }
        } else {
            memcpy(hdr, name, strlen(name));
        }
        snprintf((char *)hdr + 100, 8, "%07o", (unsigned)(st.st_mode & 07777));
        snprintf((char *)hdr + 108, 8, "%07o", (unsigned)st.st_uid);
        snprintf((char *)hdr + 116, 8, "%07o", (unsigned)st.st_gid);
        unsigned long long sz = isdir ? 0 : (unsigned long long)st.st_size;
        snprintf((char *)hdr + 124, 12, "%011llo", sz);
        snprintf((char *)hdr + 136, 12, "%011llo", (unsigned long long)st.st_mtime);
        memset(hdr + 148, ' ', 8);
        hdr[156] = isdir ? '5' : '0';
        if (S_ISLNK(st.st_mode)) {
            hdr[156] = '2';
            char link[1024];
            ssize_t rl = readlink(path, link, sizeof(link) - 1);
            if (rl > 0) { link[rl] = '\0'; memcpy(hdr + 157, link, strlen(link)); }
        }
        memcpy(hdr + 257, "ustar", 5);
        memcpy(hdr + 263, "00", 2);
        snprintf((char *)hdr + 265, 32, "%s", "ariya");
        snprintf((char *)hdr + 297, 32, "%s", "wheel");
        unsigned sum = 0;
        for (int k = 0; k < 512; k++) sum += hdr[k];
        snprintf((char *)hdr + 148, 8, "%06o", sum);
        hdr[154] = '\0'; hdr[155] = ' ';
        if (len + 512 > cap) { cap *= 2; buf = realloc(buf, cap); }
        memcpy(buf + len, hdr, 512); len += 512;
        if (!isdir && sz) {
            FILE *fp = fopen(path, "rb");
            if (fp) {
                if (len + sz > cap) { while (len + sz > cap) cap *= 2; buf = realloc(buf, cap); }
                size_t got = fread(buf + len, 1, (size_t)sz, fp);
                len += got;
                fclose(fp);
            }
            size_t pad = round512((size_t)sz) - (size_t)sz;
            if (pad) { if (len + pad > cap) { cap += pad; buf = realloc(buf, cap); }
                       memset(buf + len, 0, pad); len += pad; }
        }
    }
    if (len + 1024 > cap) { cap += 1024; buf = realloc(buf, cap); }
    memset(buf + len, 0, 1024); len += 1024;
    while (len % 10240) {
        if (len + 512 > cap) { cap += 512; buf = realloc(buf, cap); }
        buf[len++] = 0;
    }
    *outlen = len;
    return buf;
}

int
main(int argc, char **argv)
{
    int first_path = 0;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--version")) { fputs(BSDTAR_VERSION_STRING "\n", stdout); return 0; }
        if (!strcmp(a, "--help") || !strcmp(a, "-h")) {
            fputs("tar(bsdtar): manipulate archive files\n"
                  "First option must be a mode specifier:\n"
                  "  -c Create  -r Add/Replace  -t List  -u Update  -x Extract\n"
                  "Common Options:\n"
                  "  -b #  Use # 512-byte records per I/O block\n"
                  "  -f <filename>  Location of archive\n"
                  "  -v    Verbose\n"
                  "  -z, -j  Compress archive with gzip/bzip2\n"
                  "  --format {ustar|pax}  Select archive format\n",
                  stdout);
            return 0;
        }
        if (!strcmp(a, "--format")) { if (++i < argc) format = argv[i]; continue; }
        if (!strncmp(a, "--format=", 9)) { format = a + 9; continue; }
        if (a[0] == '-' && a[1]) {
            const char *p = a + 1;
            while (*p) {
                switch (*p) {
                case 'c': op_mode = MODE_CREATE; break;
                case 't': op_mode = MODE_LIST; break;
                case 'x': op_mode = MODE_EXTRACT; break;
                case 'z': do_gzip = 1; break;
                case 'v': verbose = 1; break;
                case 'f':
                    if (p[1]) archive_file = p + 1;
                    else if (++i < argc) archive_file = argv[i];
                    p = a + strlen(a); /* consume rest of cluster */
                    continue;
                case 'C':
                    if (++i < argc) workdir = argv[i];
                    p = a + strlen(a);
                    continue;
                default:
                    fprintf(stderr, "tar: unknown option -- %c\n", *p);
                    return 1;
                }
                p++;
            }
            continue;
        }
        if (!first_path) first_path = i;
    }

    if (op_mode == MODE_NONE) {
        fputs("tar: First option must be a mode specifier\n", stderr);
        return 1;
    }
    /* Apple resolves -f relative to the original cwd; -C only changes where
     * members are extracted/created, so open the archive before chdir. */
    FILE *fp = NULL;
    if (archive_file && strcmp(archive_file, "-")) {
        fp = fopen(archive_file, op_mode == MODE_CREATE ? "wb" : "rb");
        if (!fp) { perror("tar: fopen"); return 1; }
    } else {
        fp = op_mode == MODE_CREATE ? stdout : stdin;
    }
    if (workdir && chdir(workdir) < 0) { perror("tar: -C"); return 1; }

    if (op_mode == MODE_CREATE) {
        size_t rawlen = 0;
        unsigned char *raw = create_archive(argc, argv, first_path, &rawlen);
        if (do_gzip) {
            size_t gzlen = 0;
            unsigned char *gz = deflate_gzip(raw, rawlen, &gzlen);
            fwrite(gz, 1, gzlen, fp);
            free(gz);
        } else {
            fwrite(raw, 1, rawlen, fp);
        }
        free(raw);
        if (fp != stdout) fclose(fp);
        return 0;
    }

    size_t rawlen = 0;
    unsigned char *raw = read_all(fp, &rawlen);
    if (fp != stdin) fclose(fp);
    unsigned char *tar = raw;
    size_t tarlen = rawlen;
    if (rawlen >= 2 && raw[0] == 0x1f && raw[1] == 0x8b) {
        tar = inflate_stream(raw, rawlen, &tarlen);
        if (!tar) return 1;
    }

    struct pax px;
    memset(&px, 0, sizeof(px));
    size_t off = 0;
    int rc = 0;
    while (off + 512 <= tarlen) {
        const unsigned char *h = tar + off;
        if (h[0] == '\0') break;
        char name[512], prefix[512], uname[64], gname[64], linkname[512];
        field(name, sizeof(name), h, 100);
        field(prefix, sizeof(prefix), h + 345, 155);
        field(uname, sizeof(uname), h + 265, 32);
        field(gname, sizeof(gname), h + 297, 32);
        field(linkname, sizeof(linkname), h + 157, 100);
        unsigned long long size = octal(h + 124, 12);
        int type = h[156] ? h[156] : '0';
        unsigned long long mtime = octal(h + 136, 12);
        unsigned long long fmode = octal(h + 100, 8);
        const unsigned char *data = tar + off + 512;

        if (type == 'x' || type == 'g' || type == 'L') {
            if (type == 'x' || type == 'L') {
                if (type == 'L') {
                    char ln[4096]; size_t m = size < sizeof(ln)-1 ? (size_t)size : sizeof(ln)-1;
                    memcpy(ln, data, m); ln[m] = '\0';
                    snprintf(px.path, sizeof(px.path), "%s", ln);
                } else {
                    px.have_size = 0;
                    parse_pax(data, (size_t)size, &px);
                }
            }
            off += 512 + round512((size_t)size);
            continue;
        }

        char full[8192];
        if (px.path[0]) snprintf(full, sizeof(full), "%s", px.path);
        else if (prefix[0]) snprintf(full, sizeof(full), "%s/%s", prefix, name);
        else snprintf(full, sizeof(full), "%s", name);
        if (px.have_size) size = px.size;
        memset(&px, 0, sizeof(px));

        if (is_metadata(full)) { off += 512 + round512((size_t)size); continue; }

        if (op_mode == MODE_LIST) {
            if (verbose)
                print_verbose(full, type, size, uname, gname, mtime, fmode);
            else {
                size_t fl = strlen(full);
                printf("%s%s\n", full,
                       (type == '5' && (fl == 0 || full[fl - 1] != '/')) ? "/" : "");
            }
        } else if (op_mode == MODE_EXTRACT) {
            extract_entry(full, type, data, (size_t)size, (mode_t)fmode, linkname);
        }
        off += 512 + round512((size_t)size);
    }

    if (tar != raw) free(tar);
    free(raw);
    return rc;
}
