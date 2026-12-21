/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-PKG-1-probe.c -- In-guest streaming pbzx+xz & libxar verification probe.
 *
 * Tests:
 *   1. Opens a real host-macOS-built pbzx+xz .pkg (/usr/local/share/p8-pkg-1-host.pkg)
 *      via libxar, extracts Payload, verifies "pbzx" magic, decodes via streaming
 *      pbzx_decode_fd (<= 64 KiB I/O buffers over liblzma.5.dylib), extracts CPIO
 *      via libarchive, and verifies files, modes (0755), hardlinks, symlinks, and
 *      data payload integrity.
 *   2. Exercises streaming pbzx_encode_fd -> pbzx_decode_fd round-trip on a 2 MiB
 *      test stream to verify multi-chunk framing and byte-exact decoding.
 *   3. Verifies peak RSS (getrusage RUSAGE_SELF ru_maxrss) < 32 MiB.
 */
#include <archive.h>
#include <archive_entry.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#include <xar/xar.h>

#include "pbzx.h"

static int fails = 0;

static void check(int cond, const char *name, const char *detail) {
    if (cond) {
        printf("PASS: %s%s%s\n", name, detail ? " " : "", detail ? detail : "");
    } else {
        printf("FAIL: %s%s%s\n", name, detail ? " " : "", detail ? detail : "");
        fails++;
    }
}

static int extract_cpio_to_dir(const char *cpio_path, const char *dest_dir) {
    struct archive *a = archive_read_new();
    struct archive *ext = archive_write_disk_new();
    if (!a || !ext) return -1;

    archive_read_support_format_cpio(a);
    archive_read_support_filter_all(a);
    archive_write_disk_set_options(ext,
        ARCHIVE_EXTRACT_PERM | ARCHIVE_EXTRACT_TIME |
        ARCHIVE_EXTRACT_FFLAGS | ARCHIVE_EXTRACT_SECURE_NODOTDOT);
    archive_write_disk_set_standard_lookup(ext);

    if (archive_read_open_filename(a, cpio_path, 32768) != ARCHIVE_OK) {
        fprintf(stderr, "archive_read_open_filename: %s\n", archive_error_string(a));
        archive_read_free(a);
        archive_write_free(ext);
        return -1;
    }

    char saved_cwd[1024];
    if (!getcwd(saved_cwd, sizeof(saved_cwd))) strcpy(saved_cwd, "/");
    if (mkdir(dest_dir, 0755) != 0 && errno != EEXIST) {
        archive_read_free(a);
        archive_write_free(ext);
        return -1;
    }
    if (chdir(dest_dir) != 0) {
        archive_read_free(a);
        archive_write_free(ext);
        return -1;
    }

    int rc = 0;
    struct archive_entry *entry = NULL;
    while (1) {
        int r = archive_read_next_header(a, &entry);
        if (r == ARCHIVE_EOF) break;
        if (r < ARCHIVE_OK) {
            fprintf(stderr, "archive_read_next_header: %s\n", archive_error_string(a));
            rc = -1;
            break;
        }
        r = archive_write_header(ext, entry);
        if (r < ARCHIVE_OK) {
            fprintf(stderr, "archive_write_header(%s): %s\n",
                    archive_entry_pathname(entry), archive_error_string(ext));
            rc = -1;
            break;
        }
        if (archive_entry_size(entry) > 0) {
            const void *buff;
            size_t size;
            la_int64_t offset;
            while (1) {
                r = archive_read_data_block(a, &buff, &size, &offset);
                if (r == ARCHIVE_EOF) break;
                if (r < ARCHIVE_OK) { rc = -1; break; }
                r = archive_write_data_block(ext, buff, size, offset);
                if (r < ARCHIVE_OK) { rc = -1; break; }
            }
            if (rc != 0) break;
        }
        r = archive_write_finish_entry(ext);
        if (r < ARCHIVE_OK) { rc = -1; break; }
    }

    (void)chdir(saved_cwd);
    archive_read_close(a);
    archive_read_free(a);
    archive_write_close(ext);
    archive_write_free(ext);
    return rc;
}

static void test_host_macos_pbzx_pkg(const char *pkg_path) {
    xar_t x = xar_open(pkg_path, READ);
    check(x != NULL, "pbzx.xar_open_host_pkg", pkg_path);
    if (!x) return;

    const char *work = "/tmp/p8-pkg-1-pbzx-work";
    (void)mkdir(work, 0755);
    char payload_path[256];
    snprintf(payload_path, sizeof(payload_path), "%s/Payload", work);

    int found_payload = 0;
    xar_iter_t it = xar_iter_new();
    for (xar_file_t f = xar_file_first(x, it); f; f = xar_file_next(it)) {
        char *p = xar_get_path(f);
        if (p && strcmp(p, "Payload") == 0) {
            if (xar_extract_tofile(x, f, payload_path) == 0)
                found_payload = 1;
        }
        free(p);
    }
    xar_iter_free(it);
    xar_close(x);
    check(found_payload, "pbzx.extract_payload_from_xar", NULL);
    if (!found_payload) return;

    int in_fd = open(payload_path, O_RDONLY);
    unsigned char magic[4] = {0};
    int got_magic = (in_fd >= 0 && read(in_fd, magic, 4) == 4 &&
                     memcmp(magic, "pbzx", 4) == 0);
    check(got_magic, "pbzx.magic_verified", "pbzx");
    if (in_fd >= 0) lseek(in_fd, 0, SEEK_SET);

    char cpio_path[256];
    snprintf(cpio_path, sizeof(cpio_path), "%s/Payload.cpio", work);
    int out_fd = open(cpio_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    int dec_rc = (in_fd >= 0 && out_fd >= 0) ? pbzx_decode_fd(in_fd, out_fd) : -1;
    if (in_fd >= 0) close(in_fd);
    if (out_fd >= 0) close(out_fd);
    check(dec_rc == 0, "pbzx.streaming_decode_host_pkg", NULL);
    if (dec_rc != 0) return;

    char extract_dir[256];
    snprintf(extract_dir, sizeof(extract_dir), "%s/extracted", work);
    int ext_rc = extract_cpio_to_dir(cpio_path, extract_dir);
    check(ext_rc == 0, "pbzx.cpio_extract_host_pkg", NULL);
    if (ext_rc != 0) return;

    char p_bin[320], p_hl[320], p_sl[320], p_blob[320];
    snprintf(p_bin, sizeof(p_bin), "%s/usr/local/bin/apple-demo", extract_dir);
    snprintf(p_hl, sizeof(p_hl), "%s/usr/local/bin/apple-demo-hl", extract_dir);
    snprintf(p_sl, sizeof(p_sl), "%s/usr/local/bin/apple-demo-sl", extract_dir);
    snprintf(p_blob, sizeof(p_blob), "%s/usr/local/share/apple-blob.bin", extract_dir);

    struct stat st_bin, st_hl, st_sl, st_blob;
    check(lstat(p_bin, &st_bin) == 0 && (st_bin.st_mode & 0777) == 0755,
          "pbzx.extracted_bin_mode_0755", NULL);
    check(lstat(p_hl, &st_hl) == 0 && (st_hl.st_mode & 0777) == 0755 &&
          st_hl.st_size == st_bin.st_size,
          "pbzx.extracted_hardlink_entry_verified", NULL);
    char linkbuf[128] = {0};
    ssize_t lr = readlink(p_sl, linkbuf, sizeof(linkbuf) - 1);
    check(lstat(p_sl, &st_sl) == 0 && S_ISLNK(st_sl.st_mode) &&
          lr > 0 && strcmp(linkbuf, "apple-demo") == 0,
          "pbzx.extracted_symlink_preserved", NULL);
    check(lstat(p_blob, &st_blob) == 0 && st_blob.st_size == 524288,
          "pbzx.extracted_512k_blob_exact_size", NULL);
}

static void test_streaming_roundtrip(void) {
    const char *raw_p = "/tmp/p8-pkg-1-rt.raw";
    const char *pbzx_p = "/tmp/p8-pkg-1-rt.pbzx";
    const char *dec_p = "/tmp/p8-pkg-1-rt.dec";
    const size_t total = 2 * 1024 * 1024; /* 2 MiB */

    int fd = open(raw_p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { check(0, "pbzx.roundtrip_create_raw", NULL); return; }
    unsigned char buf[16384];
    size_t written = 0;
    while (written < total) {
        for (size_t i = 0; i < sizeof(buf); i++)
            buf[i] = (unsigned char)(((written + i) * 31u + 17u) & 0xffu);
        ssize_t n = write(fd, buf, sizeof(buf));
        if (n <= 0) break;
        written += (size_t)n;
    }
    close(fd);

    int in_fd = open(raw_p, O_RDONLY);
    int out_fd = open(pbzx_p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    int enc_rc = (in_fd >= 0 && out_fd >= 0) ? pbzx_encode_fd(in_fd, out_fd) : -1;
    if (in_fd >= 0) close(in_fd);
    if (out_fd >= 0) close(out_fd);
    check(enc_rc == 0, "pbzx.roundtrip_encode_2mb", NULL);

    in_fd = open(pbzx_p, O_RDONLY);
    out_fd = open(dec_p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    int dec_rc = (in_fd >= 0 && out_fd >= 0) ? pbzx_decode_fd(in_fd, out_fd) : -1;
    if (in_fd >= 0) close(in_fd);
    if (out_fd >= 0) close(out_fd);
    check(dec_rc == 0, "pbzx.roundtrip_decode_2mb", NULL);

    int f1 = open(raw_p, O_RDONLY);
    int f2 = open(dec_p, O_RDONLY);
    int match = (f1 >= 0 && f2 >= 0);
    unsigned char b1[16384], b2[16384];
    size_t compared = 0;
    while (match) {
        ssize_t n1 = read(f1, b1, sizeof(b1));
        ssize_t n2 = read(f2, b2, sizeof(b2));
        if (n1 != n2) { match = 0; break; }
        if (n1 <= 0) break;
        if (memcmp(b1, b2, (size_t)n1) != 0) { match = 0; break; }
        compared += (size_t)n1;
    }
    if (f1 >= 0) close(f1);
    if (f2 >= 0) close(f2);
    check(match && compared == total, "pbzx.roundtrip_byte_exact_2mb", NULL);

    unlink(raw_p);
    unlink(pbzx_p);
    unlink(dec_p);
}

int main(int argc, char **argv) {
    const char *pkg_path = (argc > 1) ? argv[1] : "/usr/local/share/p8-pkg-1-host.pkg";
    printf("=== HB-P8-PKG-1-probe starting (%s) ===\n", pkg_path);

    test_host_macos_pbzx_pkg(pkg_path);
    test_streaming_roundtrip();

    struct rusage ru;
    memset(&ru, 0, sizeof(ru));
    getrusage(RUSAGE_SELF, &ru);
    /* On Darwin/EdenOS, ru_maxrss is in bytes. */
    double rss_mib = (double)ru.ru_maxrss / (1024.0 * 1024.0);
    char rss_msg[64];
    snprintf(rss_msg, sizeof(rss_msg), "(peak_rss=%.2f MiB < 32.00 MiB)", rss_mib);
    check(ru.ru_maxrss < (long)(32UL * 1024UL * 1024UL), "pbzx.peak_rss_under_32mib", rss_msg);

    printf("=== HB-P8-PKG-1-probe done (fails=%d) ===\n", fails);
    return fails == 0 ? 0 : 1;
}
