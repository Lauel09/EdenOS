/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * zip_export.c -- Self-contained ZIP archive writer (zlib deflate) for `apptrace export`.
 */
#include "apptrace.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>

typedef struct {
    char *arc_name;
    uint32_t crc;
    uint32_t comp_size;
    uint32_t uncomp_size;
    uint16_t method;
    uint32_t local_off;
    uint16_t dos_time;
    uint16_t dos_date;
} zip_cd_entry_t;

typedef struct {
    FILE *fp;
    zip_cd_entry_t *entries;
    size_t count;
    size_t cap;
} zip_writer_t;

static void put_le16(FILE *fp, uint16_t v) {
    unsigned char b[2] = { (unsigned char)(v & 0xff), (unsigned char)((v >> 8) & 0xff) };
    fwrite(b, 1, 2, fp);
}

static void put_le32(FILE *fp, uint32_t v) {
    unsigned char b[4] = {
        (unsigned char)(v & 0xff),
        (unsigned char)((v >> 8) & 0xff),
        (unsigned char)((v >> 16) & 0xff),
        (unsigned char)((v >> 24) & 0xff),
    };
    fwrite(b, 1, 4, fp);
}

static void to_dos_datetime(time_t t, uint16_t *dos_time, uint16_t *dos_date) {
    struct tm tm_v;
    localtime_r(&t, &tm_v);
    int yr = tm_v.tm_year + 1900;
    if (yr < 1980) yr = 1980;
    *dos_date = (uint16_t)(((yr - 1980) << 9) | ((tm_v.tm_mon + 1) << 5) | tm_v.tm_mday);
    *dos_time = (uint16_t)((tm_v.tm_hour << 11) | (tm_v.tm_min << 5) | (tm_v.tm_sec / 2));
}

static int zip_add_file(zip_writer_t *zw, const char *disk_path, const char *arc_name) {
    struct stat st;
    if (stat(disk_path, &st) != 0 || !S_ISREG(st.st_mode)) return 0;

    size_t raw_len = 0;
    char *raw = apptrace_read_file_all(disk_path, 0, &raw_len);
    if (!raw && st.st_size > 0) return -1;
    const Bytef *src = (const Bytef *)(raw ? raw : "");

    uint32_t crc = (uint32_t)crc32(0L, Z_NULL, 0);
    if (raw_len > 0) crc = (uint32_t)crc32(crc, src, (uInt)raw_len);

    uint16_t method = 0; /* store */
    unsigned char *comp = NULL;
    size_t comp_len = raw_len;

    if (raw_len >= 64) {
        z_stream zs;
        memset(&zs, 0, sizeof(zs));
        if (deflateInit2(&zs, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8,
                         Z_DEFAULT_STRATEGY) == Z_OK) {
            uLong bound = deflateBound(&zs, (uLong)raw_len);
            comp = (unsigned char *)malloc((size_t)bound);
            if (comp) {
                zs.next_in = (Bytef *)src;
                zs.avail_in = (uInt)raw_len;
                zs.next_out = comp;
                zs.avail_out = (uInt)bound;
                int ret = deflate(&zs, Z_FINISH);
                if (ret == Z_STREAM_END && zs.total_out < raw_len) {
                    method = 8; /* deflate */
                    comp_len = (size_t)zs.total_out;
                } else {
                    free(comp);
                    comp = NULL;
                }
            }
            deflateEnd(&zs);
        }
    }

    uint16_t dos_time = 0, dos_date = 0;
    to_dos_datetime(st.st_mtime, &dos_time, &dos_date);
    long off_pos = ftell(zw->fp);
    if (off_pos < 0) {
        free(comp);
        free(raw);
        return -1;
    }

    size_t name_len = strlen(arc_name);
    /* Local file header */
    put_le32(zw->fp, 0x04034b50u);
    put_le16(zw->fp, 20);
    put_le16(zw->fp, 0x0800u); /* UTF-8 */
    put_le16(zw->fp, method);
    put_le16(zw->fp, dos_time);
    put_le16(zw->fp, dos_date);
    put_le32(zw->fp, crc);
    put_le32(zw->fp, (uint32_t)comp_len);
    put_le32(zw->fp, (uint32_t)raw_len);
    put_le16(zw->fp, (uint16_t)name_len);
    put_le16(zw->fp, 0);
    fwrite(arc_name, 1, name_len, zw->fp);
    if (comp_len > 0) {
        fwrite(method == 8 ? (const void *)comp : (const void *)src, 1, comp_len, zw->fp);
    }

    free(comp);
    free(raw);

    if (zw->count == zw->cap) {
        size_t ncap = zw->cap ? zw->cap * 2 : 32;
        zip_cd_entry_t *ne = (zip_cd_entry_t *)realloc(zw->entries, ncap * sizeof(*ne));
        if (!ne) return -1;
        zw->entries = ne;
        zw->cap = ncap;
    }
    zip_cd_entry_t *e = &zw->entries[zw->count++];
    e->arc_name = strdup(arc_name);
    e->crc = crc;
    e->comp_size = (uint32_t)comp_len;
    e->uncomp_size = (uint32_t)raw_len;
    e->method = method;
    e->local_off = (uint32_t)off_pos;
    e->dos_time = dos_time;
    e->dos_date = dos_date;
    return ferror(zw->fp) ? -1 : 0;
}

static int zip_walk_dir(zip_writer_t *zw, const char *dir_path, const char *prefix) {
    DIR *d = opendir(dir_path);
    if (!d) return -1;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        char full[APPTRACE_PATH_MAX];
        char arc[APPTRACE_PATH_MAX];
        snprintf(full, sizeof(full), "%s/%s", dir_path, de->d_name);
        if (prefix && *prefix)
            snprintf(arc, sizeof(arc), "%s/%s", prefix, de->d_name);
        else
            snprintf(arc, sizeof(arc), "%s", de->d_name);
        struct stat st;
        if (lstat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (zip_walk_dir(zw, full, arc) != 0) {
                closedir(d);
                return -1;
            }
        } else if (S_ISREG(st.st_mode)) {
            if (zip_add_file(zw, full, arc) != 0) {
                closedir(d);
                return -1;
            }
        }
    }
    closedir(d);
    return 0;
}

int apptrace_cmd_export(const char *report_dir, const char *zip_path) {
    struct stat st;
    if (stat(report_dir, &st) != 0 || !S_ISDIR(st.st_mode)) {
        fprintf(stderr, "apptrace export: report directory not found: %s\n", report_dir);
        return 1;
    }

    fprintf(stderr,
            "WARNING: Exported report logs may contain file names and personal data "
            "(including paths and command arguments). Review before sharing. "
            "Nothing is uploaded automatically.\n");

    char base_name[256];
    char clean_dir[APPTRACE_PATH_MAX];
    snprintf(clean_dir, sizeof(clean_dir), "%s", report_dir);
    size_t clen = strlen(clean_dir);
    while (clen > 1 && clean_dir[clen - 1] == '/') clean_dir[--clen] = '\0';
    const char *slash = strrchr(clean_dir, '/');
    snprintf(base_name, sizeof(base_name), "%s",
             (slash && slash[1]) ? slash + 1 : "apptrace-report");

    char tmp_zip[APPTRACE_PATH_MAX + 32];
    snprintf(tmp_zip, sizeof(tmp_zip), "%s.tmp.%d", zip_path, (int)getpid());
    FILE *fp = fopen(tmp_zip, "wb");
    if (!fp) {
        fprintf(stderr, "apptrace export: cannot create %s: %s\n", zip_path, strerror(errno));
        return 1;
    }

    zip_writer_t zw;
    memset(&zw, 0, sizeof(zw));
    zw.fp = fp;

    int rc = zip_walk_dir(&zw, clean_dir, base_name);
    if (rc == 0) {
        long cd_start = ftell(fp);
        for (size_t i = 0; i < zw.count; i++) {
            const zip_cd_entry_t *e = &zw.entries[i];
            size_t nlen = strlen(e->arc_name);
            put_le32(fp, 0x02014b50u);
            put_le16(fp, 20);
            put_le16(fp, 20);
            put_le16(fp, 0x0800u);
            put_le16(fp, e->method);
            put_le16(fp, e->dos_time);
            put_le16(fp, e->dos_date);
            put_le32(fp, e->crc);
            put_le32(fp, e->comp_size);
            put_le32(fp, e->uncomp_size);
            put_le16(fp, (uint16_t)nlen);
            put_le16(fp, 0);
            put_le16(fp, 0);
            put_le16(fp, 0);
            put_le16(fp, 0);
            put_le32(fp, 0);
            put_le32(fp, e->local_off);
            fwrite(e->arc_name, 1, nlen, fp);
        }
        long cd_end = ftell(fp);
        uint32_t cd_size = (uint32_t)(cd_end - cd_start);
        put_le32(fp, 0x06054b50u);
        put_le16(fp, 0);
        put_le16(fp, 0);
        put_le16(fp, (uint16_t)zw.count);
        put_le16(fp, (uint16_t)zw.count);
        put_le32(fp, cd_size);
        put_le32(fp, (uint32_t)cd_start);
        put_le16(fp, 0);
        if (ferror(fp)) rc = -1;
    }

    if (fclose(fp) != 0) rc = -1;
    for (size_t i = 0; i < zw.count; i++) free(zw.entries[i].arc_name);
    free(zw.entries);

    if (rc != 0) {
        unlink(tmp_zip);
        fprintf(stderr, "apptrace export: failed to write archive %s\n", zip_path);
        return 1;
    }
    if (rename(tmp_zip, zip_path) != 0) {
        unlink(tmp_zip);
        fprintf(stderr, "apptrace export: rename failed: %s\n", strerror(errno));
        return 1;
    }
    printf("Exported %zu file(s) from %s to %s\n", zw.count, clean_dir, zip_path);
    return 0;
}
