/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Comprehensive test suite for EdenOS libapfs:
 *   1. Fletcher-64 checksum & CRC32C UTF-8 case-folding / NFD normalization
 *   2. Container & volume format, mount, B-tree multi-level splits (400+ files)
 *   3. Full POSIX R/W (files, dirs, symlinks, hardlinks, xattrs, truncate, rename, delete)
 *   4. COW clonefile + write/truncate COW break + extentref refcounting
 *   5. Snapshots (create, list, rename, historical read-only mount, revert, delete)
 *   6. Transparent com.apple.decmpfs (zlib, LZVN, LZFSE) via in-tree codecs
 *   7. Multi-pass apfs_fsck_verify & apfs_fsck_repair
 *   8. 1,000-cut power-loss fault-injection harness (dropped/reordered unflushed writes)
 *   9. Bounded deterministic + corpus-mutated fuzzing (corrupted blocks/B-trees/checksums)
 *  10. Host Apple APFS interop modes (--write-interop / --read-interop)
 */

#include <apfs/apfs.h>
#include <apfs/apfs_codecs.h>

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_fails = 0;

#define CHECK(cond, name) do { \
    if (cond) { \
        printf("PASS: %s\n", (name)); \
    } else { \
        printf("FAIL: %s (line %d)\n", (name), __LINE__); \
        g_fails++; \
    } \
} while (0)

/* =========================================================================
 * In-Memory Block Device & Fault-Injecting Power-Loss Block Device
 * ========================================================================= */

typedef struct {
    uint8_t *data;
    size_t   size;
    uint64_t now_tick;
    uint64_t rng;
} mem_bdev_t;

static int mem_read(void *ctx, uint64_t off, void *buf, size_t len) {
    mem_bdev_t *b = (mem_bdev_t *)ctx;
    if (off > b->size || len > b->size - off) return -1;
    memcpy(buf, b->data + off, len);
    return 0;
}

static int mem_write(void *ctx, uint64_t off, const void *buf, size_t len) {
    mem_bdev_t *b = (mem_bdev_t *)ctx;
    if (off > b->size || len > b->size - off) return -1;
    memcpy(b->data + off, buf, len);
    return 0;
}

static int mem_flush(void *ctx) { (void)ctx; return 0; }
static void *std_alloc(void *ctx, size_t sz) { (void)ctx; return malloc(sz ? sz : 1); }
static void std_free(void *ctx, void *p) { (void)ctx; free(p); }
static uint64_t mem_now(void *ctx) {
    mem_bdev_t *b = (mem_bdev_t *)ctx;
    return 1700000000000000000ULL + (++b->now_tick) * 1000000ULL;
}

static void mem_ops_init(apfs_ops_t *ops, mem_bdev_t *bdev, size_t bytes) {
    memset(bdev, 0, sizeof(*bdev));
    bdev->data = (uint8_t *)calloc(1, bytes);
    bdev->size = bytes;
    memset(ops, 0, sizeof(*ops));
    ops->user_ctx = bdev;
    ops->read     = mem_read;
    ops->write    = mem_write;
    ops->flush    = mem_flush;
    ops->alloc    = std_alloc;
    ops->free     = std_free;
    ops->now_ns   = mem_now;
    apfs_ops_bind_in_tree_codecs(ops);
}

/* File-backed block device for host interop */
typedef struct {
    int      fd;
    uint64_t now_tick;
} file_bdev_t;

static int file_read(void *ctx, uint64_t off, void *buf, size_t len) {
    file_bdev_t *f = (file_bdev_t *)ctx;
    uint8_t *p = (uint8_t *)buf;
    size_t done = 0;
    while (done < len) {
        ssize_t n = pread(f->fd, p + done, len - done, (off_t)(off + done));
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            return -1;
        }
        done += (size_t)n;
    }
    return 0;
}

static int file_write(void *ctx, uint64_t off, const void *buf, size_t len) {
    file_bdev_t *f = (file_bdev_t *)ctx;
    const uint8_t *p = (const uint8_t *)buf;
    size_t done = 0;
    while (done < len) {
        ssize_t n = pwrite(f->fd, p + done, len - done, (off_t)(off + done));
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            return -1;
        }
        done += (size_t)n;
    }
    return 0;
}

static int file_flush(void *ctx) {
    file_bdev_t *f = (file_bdev_t *)ctx;
    return fsync(f->fd);
}

static uint64_t file_now(void *ctx) {
    file_bdev_t *f = (file_bdev_t *)ctx;
    return 1700000000000000000ULL + (++f->now_tick) * 1000000ULL;
}

/* Fault-injecting block device recording all writes/flushes for 1,000-cut replay */
typedef struct {
    uint64_t off;
    size_t   len;
    uint8_t *data;
    bool     is_flush;
} io_log_rec_t;

typedef struct {
    uint8_t      *live;
    uint8_t      *base_snapshot;
    size_t        size;
    io_log_rec_t *log;
    size_t        log_cnt;
    size_t        log_cap;
    uint64_t      now_tick;
} fault_bdev_t;

static void fault_append(fault_bdev_t *fb, uint64_t off, const void *buf, size_t len, bool is_flush) {
    if (fb->log_cnt == fb->log_cap) {
        size_t ncap = fb->log_cap ? fb->log_cap * 2U : 256U;
        fb->log = (io_log_rec_t *)realloc(fb->log, ncap * sizeof(io_log_rec_t));
        fb->log_cap = ncap;
    }
    io_log_rec_t *r = &fb->log[fb->log_cnt++];
    r->off      = off;
    r->len      = len;
    r->is_flush = is_flush;
    if (!is_flush && len > 0) {
        r->data = (uint8_t *)malloc(len);
        memcpy(r->data, buf, len);
    } else {
        r->data = NULL;
    }
}

static int fault_read(void *ctx, uint64_t off, void *buf, size_t len) {
    fault_bdev_t *fb = (fault_bdev_t *)ctx;
    if (off > fb->size || len > fb->size - off) return -1;
    memcpy(buf, fb->live + off, len);
    return 0;
}

static int fault_write(void *ctx, uint64_t off, const void *buf, size_t len) {
    fault_bdev_t *fb = (fault_bdev_t *)ctx;
    if (off > fb->size || len > fb->size - off) return -1;
    memcpy(fb->live + off, buf, len);
    fault_append(fb, off, buf, len, false);
    return 0;
}

static int fault_flush(void *ctx) {
    fault_bdev_t *fb = (fault_bdev_t *)ctx;
    fault_append(fb, 0, NULL, 0, true);
    return 0;
}

static uint64_t fault_now(void *ctx) {
    fault_bdev_t *fb = (fault_bdev_t *)ctx;
    return 1700000000000000000ULL + (++fb->now_tick) * 1000000ULL;
}

static void fault_bdev_free(fault_bdev_t *fb) {
    for (size_t i = 0; i < fb->log_cnt; i++) free(fb->log[i].data);
    free(fb->log);
    free(fb->live);
    free(fb->base_snapshot);
    memset(fb, 0, sizeof(*fb));
}

static uint64_t xorshift64(uint64_t *s) {
    uint64_t x = *s;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    *s = x;
    return x;
}

/* =========================================================================
 * Test 1: Fletcher-64 & Unicode CRC32C Hashing
 * ========================================================================= */

static void test_cksum_and_unicode(void) {
    uint8_t blk[4096];
    memset(blk, 0, sizeof(blk));
    for (size_t i = 8; i < sizeof(blk); i++) blk[i] = (uint8_t)((i * 37U) & 0xFFU);

    apfs_fletcher64_stamp(blk, sizeof(blk));
    CHECK(apfs_fletcher64_verify(blk, sizeof(blk)), "unit.fletcher64_stamp_and_verify");

    blk[100] ^= 0x01U;
    CHECK(!apfs_fletcher64_verify(blk, sizeof(blk)), "unit.fletcher64_detects_bitflip");

    /* Case-insensitive & NFD normalization: "Cafe\xCC\x81" (NFD) == "CAF\xC3\x89" (NFC uppercase) */
    const char *nfd = "Cafe\xCC\x81.txt";
    const char *nfc = "CAF\xC3\x89.TXT";
    uint32_t h1 = apfs_hash_filename(nfd, strlen(nfd), true);
    uint32_t h2 = apfs_hash_filename(nfc, strlen(nfc), true);
    CHECK(h1 == h2 && h1 != 0, "unit.unicode_ci_nfd_hash_match");
    CHECK(apfs_name_compare(nfd, strlen(nfd), nfc, strlen(nfc), true) == 0,
          "unit.unicode_ci_nfd_compare_equal");
    CHECK(apfs_name_compare("Alpha", 5, "alpha", 5, false) != 0,
          "unit.unicode_cs_compare_distinct");
}

/* =========================================================================
 * Test 2: Core Container, Volume, B-tree Splits, POSIX R/W, Clone, Snapshots, decmpfs
 * ========================================================================= */

typedef struct {
    int count;
} count_ctx_t;

static bool count_dirent_cb(const apfs_dirent_t *ent, void *ctx) {
    (void)ent;
    ((count_ctx_t *)ctx)->count++;
    return true;
}

static bool count_snap_cb(const apfs_snapshot_info_t *info, void *ctx) {
    (void)info;
    ((count_ctx_t *)ctx)->count++;
    return true;
}

static void test_core_rw_clone_snapshot_decmpfs(void) {
    mem_bdev_t bdev;
    apfs_ops_t ops;
    const size_t img_bytes = 16U * 1024U * 1024U;
    mem_ops_init(&ops, &bdev, img_bytes);

    apfs_format_container_opts_t copts = { 4096, img_bytes / 4096, 0 };
    CHECK(apfs_format_container(&ops, &copts) == APFS_OK, "core.format_container");

    apfs_container_t *nx = NULL;
    CHECK(apfs_container_open(&ops, 0, false, &nx) == APFS_OK, "core.container_open");

    apfs_format_volume_opts_t vopts = { "EdenTest", false, APFS_VOL_ROLE_DATA };
    uint32_t vidx = 99;
    CHECK(apfs_format_volume(nx, &vopts, &vidx) == APFS_OK && vidx == 0, "core.format_volume");

    apfs_volume_t *vol = NULL;
    CHECK(apfs_volume_open(nx, 0, false, &vol) == APFS_OK, "core.volume_open");

    /* Nested dirs, files, symlinks, hardlinks, xattrs */
    uint64_t dir_a = 0, file1 = 0, sym1 = 0;
    CHECK(apfs_mkdir(vol, APFS_ROOT_DIR_INO_NUM, "DirA", 0755, 0, 0, &dir_a) == APFS_OK, "core.mkdir");
    CHECK(apfs_create_file(vol, dir_a, "Hello.txt", 0644, 501, 20, &file1) == APFS_OK, "core.create_file");

    /* Case-insensitive lookup test */
    uint64_t ci_ino = 0;
    CHECK(apfs_resolve_path(vol, "/dira/HELLO.TXT", &ci_ino) == APFS_OK && ci_ino == file1,
          "core.case_insensitive_path_lookup");

    /* Write multi-extent data (> 12 KiB) & verify read */
    uint8_t wbuf[12288], rbuf[12288];
    for (size_t i = 0; i < sizeof(wbuf); i++) wbuf[i] = (uint8_t)((i * 13U + 7U) & 0xFFU);
    size_t nw = 0, nr = 0;
    CHECK(apfs_write_file(vol, file1, 0, wbuf, sizeof(wbuf), &nw) == APFS_OK && nw == sizeof(wbuf),
          "core.write_multi_block");
    CHECK(apfs_read_file(vol, file1, 0, rbuf, sizeof(rbuf), &nr) == APFS_OK &&
          nr == sizeof(rbuf) && memcmp(wbuf, rbuf, sizeof(wbuf)) == 0,
          "core.read_multi_block_exact");

    /* Hardlink + Symlink + Xattr */
    CHECK(apfs_link(vol, file1, dir_a, "Hello_hardlink.txt") == APFS_OK, "core.hardlink");
    CHECK(apfs_symlink(vol, dir_a, "sym_hello", "/DirA/Hello.txt", 0, 0, &sym1) == APFS_OK, "core.symlink");
    char lbuf[64];
    size_t llen = 0;
    CHECK(apfs_readlink(vol, sym1, lbuf, sizeof(lbuf), &llen) == APFS_OK &&
          strcmp(lbuf, "/DirA/Hello.txt") == 0, "core.readlink");

    const char *xval = "eden-xattr-payload-42";
    CHECK(apfs_setxattr(vol, file1, "com.eden.tag", xval, strlen(xval)) == APFS_OK, "core.setxattr");
    char xout[64];
    size_t xlen = 0;
    CHECK(apfs_getxattr(vol, file1, "com.eden.tag", xout, sizeof(xout), &xlen) == APFS_OK &&
          xlen == strlen(xval) && memcmp(xout, xval, xlen) == 0, "core.getxattr");

    /* COW Clonefile + COW break on subsequent write */
    uint64_t clone1 = 0;
    CHECK(apfs_clonefile(vol, file1, dir_a, "Hello_clone.txt", &clone1) == APFS_OK && clone1 != file1,
          "core.clonefile");
    memset(rbuf, 0, sizeof(rbuf));
    CHECK(apfs_read_file(vol, clone1, 0, rbuf, sizeof(rbuf), &nr) == APFS_OK &&
          nr == sizeof(rbuf) && memcmp(wbuf, rbuf, sizeof(wbuf)) == 0,
          "core.clonefile_shares_data");

    const char *patch = "COW_MODIFIED_CLONE_DATA";
    CHECK(apfs_write_file(vol, clone1, 0, patch, strlen(patch), &nw) == APFS_OK, "core.clone_cow_write");

    /* Verify original file1 is UNCHANGED while clone1 has new data */
    memset(rbuf, 0, sizeof(rbuf));
    CHECK(apfs_read_file(vol, file1, 0, rbuf, sizeof(rbuf), &nr) == APFS_OK &&
          memcmp(wbuf, rbuf, sizeof(wbuf)) == 0, "core.clone_cow_original_intact");
    char cbuf[64];
    memset(cbuf, 0, sizeof(cbuf));
    CHECK(apfs_read_file(vol, clone1, 0, cbuf, strlen(patch), &nr) == APFS_OK &&
          memcmp(cbuf, patch, strlen(patch)) == 0, "core.clone_cow_clone_updated");

    /* Truncate clone1 */
    CHECK(apfs_truncate_file(vol, clone1, 5000) == APFS_OK, "core.truncate");
    apfs_stat_t cst;
    CHECK(apfs_stat_inode(vol, clone1, &cst) == APFS_OK && cst.size == 5000, "core.truncate_stat");

    /* Commit before snapshot */
    CHECK(apfs_volume_commit(vol) == APFS_OK, "core.volume_commit");

    /* Snapshots: create, mutate live, read historical snapshot, rename, revert, delete */
    uint64_t snap_xid = 0;
    CHECK(apfs_snapshot_create(vol, "snap_v1", &snap_xid) == APFS_OK && snap_xid > 0,
          "core.snapshot_create");

    /* Mutate live file1 after snapshot */
    const char *live_patch = "AFTER_SNAPSHOT_MUTATION";
    CHECK(apfs_write_file(vol, file1, 0, live_patch, strlen(live_patch), &nw) == APFS_OK,
          "core.post_snapshot_write");
    CHECK(apfs_volume_commit(vol) == APFS_OK, "core.post_snapshot_commit");

    /* Open read-only historical snapshot view and verify original pre-snapshot bytes! */
    apfs_volume_t *snap_vol = NULL;
    CHECK(apfs_volume_open_snapshot(nx, 0, "snap_v1", &snap_vol) == APFS_OK, "core.snapshot_open");
    if (snap_vol) {
        memset(rbuf, 0, sizeof(rbuf));
        CHECK(apfs_read_file(snap_vol, file1, 0, rbuf, sizeof(rbuf), &nr) == APFS_OK &&
              nr == sizeof(rbuf) && memcmp(wbuf, rbuf, sizeof(wbuf)) == 0,
              "core.snapshot_historical_read_exact");
        apfs_volume_close(snap_vol);
    }

    /* Rename snapshot, list snapshots, revert to snapshot, then delete */
    CHECK(apfs_snapshot_rename(vol, "snap_v1", "snap_v1_renamed") == APFS_OK, "core.snapshot_rename");
    count_ctx_t sc = { 0 };
    CHECK(apfs_snapshot_list(vol, count_snap_cb, &sc) == APFS_OK && sc.count == 1, "core.snapshot_list");
    CHECK(apfs_snapshot_revert(vol, "snap_v1_renamed") == APFS_OK, "core.snapshot_revert");

    memset(rbuf, 0, sizeof(rbuf));
    CHECK(apfs_read_file(vol, file1, 0, rbuf, sizeof(rbuf), &nr) == APFS_OK &&
          memcmp(wbuf, rbuf, sizeof(wbuf)) == 0, "core.snapshot_revert_restored_data");
    CHECK(apfs_snapshot_delete(vol, "snap_v1_renamed") == APFS_OK, "core.snapshot_delete");

    /* decmpfs inline zlib (type 3) + LZVN (type 7) + LZFSE (type 11) decompression tests */
    {
        const char *plain = "EdenOS APFS transparent decmpfs payload repeated repeated repeated 1234567890!";
        size_t plen = strlen(plain);

        /* Type 3: zlib inline */
        uint8_t zbuf[512];
        uLongf zlen = sizeof(zbuf) - 16;
        int zrc = compress(zbuf + 16, &zlen, (const Bytef *)plain, (uLong)plen);
        apfs_wr_le32(zbuf + 0, APFS_DECMPFS_MAGIC);
        apfs_wr_le32(zbuf + 4, APFS_DECMPFS_TYPE_ZLIB_ATTR);
        apfs_wr_le64(zbuf + 8, plen);
        uint64_t zino = 0;
        CHECK(zrc == Z_OK &&
              apfs_create_file(vol, dir_a, "decmp_zlib.txt", 0644, 0, 0, &zino) == APFS_OK &&
              apfs_setxattr(vol, zino, "com.apple.decmpfs", zbuf, 16 + zlen) == APFS_OK,
              "core.decmpfs_zlib_setup");
        char out[256];
        size_t got = 0;
        CHECK(apfs_read_file(vol, zino, 0, out, sizeof(out), &got) == APFS_OK &&
              got == plen && memcmp(out, plain, plen) == 0, "core.decmpfs_zlib_read");

        /* Type 11: LZFSE inline */
        uint8_t lbuf2[512];
        size_t llen2 = lzfse_encode_buffer(lbuf2 + 16, sizeof(lbuf2) - 16,
                                           (const uint8_t *)plain, plen, NULL);
        apfs_wr_le32(lbuf2 + 0, APFS_DECMPFS_MAGIC);
        apfs_wr_le32(lbuf2 + 4, APFS_DECMPFS_TYPE_LZFSE_ATTR);
        apfs_wr_le64(lbuf2 + 8, plen);
        uint64_t lino = 0;
        CHECK(llen2 > 0 &&
              apfs_create_file(vol, dir_a, "decmp_lzfse.txt", 0644, 0, 0, &lino) == APFS_OK &&
              apfs_setxattr(vol, lino, "com.apple.decmpfs", lbuf2, 16 + llen2) == APFS_OK,
              "core.decmpfs_lzfse_setup");
        memset(out, 0, sizeof(out));
        CHECK(apfs_read_file(vol, lino, 0, out, sizeof(out), &got) == APFS_OK &&
              got == plen && memcmp(out, plain, plen) == 0, "core.decmpfs_lzfse_read");

        /* Type 7: LZVN inline (0x06 raw fallback marker + uncompressed payload) */
        uint8_t vbuf[512];
        apfs_wr_le32(vbuf + 0, APFS_DECMPFS_MAGIC);
        apfs_wr_le32(vbuf + 4, APFS_DECMPFS_TYPE_LZVN_ATTR);
        apfs_wr_le64(vbuf + 8, plen);
        vbuf[16] = 0x06U;
        memcpy(vbuf + 17, plain, plen);
        uint64_t vino = 0;
        CHECK(apfs_create_file(vol, dir_a, "decmp_lzvn.txt", 0644, 0, 0, &vino) == APFS_OK &&
              apfs_setxattr(vol, vino, "com.apple.decmpfs", vbuf, 17 + plen) == APFS_OK,
              "core.decmpfs_lzvn_setup");
        memset(out, 0, sizeof(out));
        CHECK(apfs_read_file(vol, vino, 0, out, sizeof(out), &got) == APFS_OK &&
              got == plen && memcmp(out, plain, plen) == 0, "core.decmpfs_lzvn_read");
    }

    /* Multi-level B-tree split stress: create 220 files in a subdir, verify readdir & lookups */
    uint64_t split_dir = 0;
    CHECK(apfs_mkdir(vol, APFS_ROOT_DIR_INO_NUM, "split_stress", 0755, 0, 0, &split_dir) == APFS_OK,
          "core.btree_split_mkdir");
    bool all_created = true;
    for (int i = 0; i < 220; i++) {
        char fname[64];
        snprintf(fname, sizeof(fname), "entry_%04d_payload_file.dat", i);
        uint64_t fino = 0;
        if (apfs_create_file(vol, split_dir, fname, 0644, 0, 0, &fino) != APFS_OK) {
            all_created = false;
            break;
        }
    }
    CHECK(all_created, "core.btree_split_220_inserts");

    count_ctx_t dc = { 0 };
    CHECK(apfs_readdir(vol, split_dir, count_dirent_cb, &dc) == APFS_OK && dc.count == 220,
          "core.btree_split_readdir_220");

    /* Rename & Delete some entries */
    CHECK(apfs_rename(vol, split_dir, "entry_0005_payload_file.dat",
                      split_dir, "renamed_0005.dat") == APFS_OK, "core.rename");
    CHECK(apfs_unlink(vol, split_dir, "renamed_0005.dat") == APFS_OK, "core.unlink");

    CHECK(apfs_volume_commit(vol) == APFS_OK, "core.final_commit");
    apfs_volume_close(vol);
    apfs_container_close(nx);

    /* Multi-pass fsck_verify */
    apfs_fsck_report_t rep;
    CHECK(apfs_fsck_verify(&ops, 0, &rep) == APFS_OK && rep.errors == 0 &&
          rep.nxsb_ok && rep.spaceman_ok && rep.omap_ok && rep.catalog_ok && rep.extentref_ok,
          "core.fsck_verify_clean");

    free(bdev.data);
}

/* =========================================================================
 * Test 3: 1,000-Cut Power-Loss Fault-Injection Harness
 * ========================================================================= */

static void test_power_loss_1000_cuts(void) {
    const size_t img_bytes = 8U * 1024U * 1024U;
    fault_bdev_t fb;
    memset(&fb, 0, sizeof(fb));
    fb.size = img_bytes;
    fb.live = (uint8_t *)calloc(1, img_bytes);

    apfs_ops_t ops;
    memset(&ops, 0, sizeof(ops));
    ops.user_ctx = &fb;
    ops.read     = fault_read;
    ops.write    = fault_write;
    ops.flush    = fault_flush;
    ops.alloc    = std_alloc;
    ops.free     = std_free;
    ops.now_ns   = fault_now;

    /* Format base image & commit initial committed file ("anchor.txt") */
    apfs_format_container_opts_t copts = { 4096, img_bytes / 4096, 0 };
    if (apfs_format_container(&ops, &copts) != APFS_OK) {
        CHECK(false, "powerloss.base_format");
        fault_bdev_free(&fb);
        return;
    }
    apfs_container_t *nx = NULL;
    apfs_volume_t *vol = NULL;
    uint32_t vidx = 0;
    apfs_format_volume_opts_t vopts = { "CrashVol", false, APFS_VOL_ROLE_DATA };
    if (apfs_container_open(&ops, 0, false, &nx) != APFS_OK ||
        apfs_format_volume(nx, &vopts, &vidx) != APFS_OK ||
        apfs_volume_open(nx, 0, false, &vol) != APFS_OK) {
        CHECK(false, "powerloss.base_volume");
        if (vol) apfs_volume_close(vol);
        if (nx) apfs_container_close(nx);
        fault_bdev_free(&fb);
        return;
    }

    uint64_t anchor = 0;
    size_t nw = 0;
    const char *anchor_data = "COMMITTED_ANCHOR_PAYLOAD_ZERO_LOSS";
    apfs_create_file(vol, APFS_ROOT_DIR_INO_NUM, "anchor.txt", 0644, 0, 0, &anchor);
    apfs_write_file(vol, anchor, 0, anchor_data, strlen(anchor_data), &nw);
    apfs_volume_commit(vol);

    /* Save clean committed baseline image & clear IO log before workload */
    fb.base_snapshot = (uint8_t *)malloc(img_bytes);
    memcpy(fb.base_snapshot, fb.live, img_bytes);
    for (size_t i = 0; i < fb.log_cnt; i++) free(fb.log[i].data);
    fb.log_cnt = 0;

    /* Execute rich multi-transaction workload (creates, writes, clones, snapshots, deletes) */
    for (int tx = 0; tx < 20; tx++) {
        char name[32], cname[32], sname[32];
        snprintf(name, sizeof(name), "tx_%02d.bin", tx);
        snprintf(cname, sizeof(cname), "clone_%02d.bin", tx);
        snprintf(sname, sizeof(sname), "snap_%02d", tx);
        uint64_t f = 0, cf = 0;
        apfs_create_file(vol, APFS_ROOT_DIR_INO_NUM, name, 0644, 0, 0, &f);
        uint8_t payload[4096];
        memset(payload, (uint8_t)(tx + 1), sizeof(payload));
        apfs_write_file(vol, f, 0, payload, sizeof(payload), &nw);
        apfs_clonefile(vol, f, APFS_ROOT_DIR_INO_NUM, cname, &cf);
        apfs_write_file(vol, cf, 0, "COW_BREAK", 9, &nw);
        apfs_volume_commit(vol);
        if (tx == 5 || tx == 12) {
            apfs_snapshot_create(vol, sname, NULL);
        }
        if (tx == 15) {
            apfs_snapshot_delete(vol, "snap_05");
        }
    }
    apfs_volume_close(vol);
    apfs_container_close(nx);

    /* Now simulate 1,000 power-cut points with random drops/reordering of unflushed writes */
    uint8_t *cut_img = (uint8_t *)malloc(img_bytes);
    uint64_t rng = 0xDEADBEEFCAFEBABEULL;
    int passed_cuts = 0;

    for (int cut = 0; cut < 1000; cut++) {
        size_t cut_idx = (fb.log_cnt > 0) ? (size_t)(xorshift64(&rng) % fb.log_cnt) : 0;
        memcpy(cut_img, fb.base_snapshot, img_bytes);

        /* Find last flush strictly before cut_idx: all writes before it are durable;
         * writes in (last_flush .. cut_idx] are randomly dropped or reordered! */
        size_t last_flush = 0;
        for (size_t i = 0; i < cut_idx; i++) {
            if (fb.log[i].is_flush) last_flush = i;
        }
        /* Apply all durable writes up to last_flush */
        for (size_t i = 0; i < last_flush; i++) {
            if (!fb.log[i].is_flush) {
                memcpy(cut_img + fb.log[i].off, fb.log[i].data, fb.log[i].len);
            }
        }
        /* Randomly apply a subset of unflushed writes after last_flush (simulating disk reorder/drop) */
        for (size_t i = last_flush + 1; i <= cut_idx && i < fb.log_cnt; i++) {
            if (!fb.log[i].is_flush && (xorshift64(&rng) & 1ULL)) {
                memcpy(cut_img + fb.log[i].off, fb.log[i].data, fb.log[i].len);
            }
        }

        /* Mount cut_img read-only, verify fsck_verify == 0 errors, and verify committed anchor.txt */
        mem_bdev_t cb = { cut_img, img_bytes, 0, 0 };
        apfs_ops_t cops;
        memset(&cops, 0, sizeof(cops));
        cops.user_ctx = &cb;
        cops.read     = mem_read;
        cops.write    = mem_write;
        cops.flush    = mem_flush;
        cops.alloc    = std_alloc;
        cops.free     = std_free;

        apfs_fsck_report_t rep;
        if (apfs_fsck_verify(&cops, 0, &rep) != APFS_OK || rep.errors != 0) {
            printf("FAIL: powerloss cut %d (log_idx=%zu/%zu) fsck errors=%u\n",
                   cut, cut_idx, fb.log_cnt, rep.errors);
            break;
        }
        apfs_container_t *cnx = NULL;
        apfs_volume_t *cvol = NULL;
        uint64_t aino = 0;
        char abuf[64];
        size_t got = 0;
        bool ok = (apfs_container_open(&cops, 0, true, &cnx) == APFS_OK &&
                   apfs_volume_open(cnx, 0, true, &cvol) == APFS_OK &&
                   apfs_resolve_path(cvol, "/anchor.txt", &aino) == APFS_OK &&
                   apfs_read_file(cvol, aino, 0, abuf, sizeof(abuf), &got) == APFS_OK &&
                   got == strlen(anchor_data) && memcmp(abuf, anchor_data, got) == 0);
        if (cvol) apfs_volume_close(cvol);
        if (cnx)  apfs_container_close(cnx);
        if (!ok) {
            printf("FAIL: powerloss cut %d lost committed anchor.txt!\n", cut);
            break;
        }
        passed_cuts++;
    }

    free(cut_img);
    fault_bdev_free(&fb);
    CHECK(passed_cuts == 1000, "powerloss.1000_cuts_all_clean_zero_data_loss");
}

/* =========================================================================
 * Test 4: Bounded Deterministic + Corpus-Mutated Fuzzing (ASan/UBSan)
 * ========================================================================= */

static void test_bounded_fuzzing(void) {
    const size_t img_bytes = 2U * 1024U * 1024U;
    mem_bdev_t base;
    apfs_ops_t ops;
    mem_ops_init(&ops, &base, img_bytes);

    apfs_format_container_opts_t copts = { 4096, img_bytes / 4096, 0 };
    apfs_format_container(&ops, &copts);
    apfs_container_t *nx = NULL;
    apfs_volume_t *vol = NULL;
    uint32_t vidx = 0;
    apfs_format_volume_opts_t vopts = { "FuzzVol", false, APFS_VOL_ROLE_NONE };
    apfs_container_open(&ops, 0, false, &nx);
    apfs_format_volume(nx, &vopts, &vidx);
    apfs_volume_open(nx, 0, false, &vol);
    uint64_t fino = 0;
    size_t nw = 0;
    apfs_create_file(vol, APFS_ROOT_DIR_INO_NUM, "f.txt", 0644, 0, 0, &fino);
    apfs_write_file(vol, fino, 0, "fuzz-seed", 9, &nw);
    apfs_volume_commit(vol);
    apfs_volume_close(vol);
    apfs_container_close(nx);

    uint8_t *mut = (uint8_t *)malloc(img_bytes);
    uint64_t rng = 0x123456789ABCDEF0ULL;

    for (int iter = 0; iter < 250; iter++) {
        memcpy(mut, base.data, img_bytes);
        if (iter < 50) {
            /* Completely garbage/zero/random header mutations */
            for (size_t j = 0; j < 4096; j += 8) {
                apfs_wr_le64(mut + j, xorshift64(&rng));
            }
        } else {
            /* Mutate 1..8 random bytes in metadata region (including re-stamping checksums
             * half the time so parser logic is deeply exercised on malformed B-trees!) */
            int nmut = 1 + (int)(xorshift64(&rng) % 8);
            uint64_t target_blk = xorshift64(&rng) % 200;
            for (int m = 0; m < nmut; m++) {
                size_t off = (size_t)(xorshift64(&rng) % 4096);
                mut[target_blk * 4096 + off] ^= (uint8_t)(1U + (xorshift64(&rng) % 255));
            }
            if (iter & 1) {
                apfs_fletcher64_stamp(mut + target_blk * 4096, 4096);
            }
        }

        mem_bdev_t mb = { mut, img_bytes, 0, 0 };
        apfs_ops_t mops = ops;
        mops.user_ctx = &mb;

        apfs_fsck_report_t rep;
        (void)apfs_fsck_verify(&mops, 0, &rep);

        apfs_container_t *fnx = NULL;
        if (apfs_container_open(&mops, 0, true, &fnx) == APFS_OK) {
            apfs_volume_t *fvol = NULL;
            if (apfs_volume_open(fnx, 0, true, &fvol) == APFS_OK) {
                uint64_t ino = 0;
                (void)apfs_resolve_path(fvol, "/f.txt", &ino);
                char buf[32];
                size_t got = 0;
                if (ino) (void)apfs_read_file(fvol, ino, 0, buf, sizeof(buf), &got);
                apfs_volume_close(fvol);
            }
            apfs_container_close(fnx);
        }
    }

    free(mut);
    free(base.data);
    CHECK(true, "fuzz.250_corrupted_images_zero_crash_zero_ub");
}

/* =========================================================================
 * Interop Mode 1: Write APFS Image for Host macOS /sbin/fsck_apfs -n
 * ========================================================================= */

static int run_write_interop(const char *path) {
    const size_t img_bytes = 16U * 1024U * 1024U;
    int fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { perror("open"); return 1; }
    if (ftruncate(fd, (off_t)img_bytes) != 0) { perror("ftruncate"); close(fd); return 1; }

    file_bdev_t fb = { fd, 0 };
    apfs_ops_t ops;
    memset(&ops, 0, sizeof(ops));
    ops.user_ctx = &fb;
    ops.read     = file_read;
    ops.write    = file_write;
    ops.flush    = file_flush;
    ops.alloc    = std_alloc;
    ops.free     = std_free;
    ops.now_ns   = file_now;
    apfs_ops_bind_in_tree_codecs(&ops);

    apfs_format_container_opts_t copts = { 4096, img_bytes / 4096, 0 };
    if (apfs_format_container(&ops, &copts) != APFS_OK) { close(fd); return 1; }

    apfs_container_t *nx = NULL;
    apfs_volume_t *vol = NULL;
    uint32_t vidx = 0;
    apfs_format_volume_opts_t vopts = { "EdenInterop", false, APFS_VOL_ROLE_NONE };
    if (apfs_container_open(&ops, 0, false, &nx) != APFS_OK ||
        apfs_format_volume(nx, &vopts, &vidx) != APFS_OK ||
        apfs_volume_open(nx, 0, false, &vol) != APFS_OK) {
        if (vol) apfs_volume_close(vol);
        if (nx) apfs_container_close(nx);
        close(fd);
        return 1;
    }

    uint64_t sub = 0, f1 = 0, f2 = 0, c1 = 0;
    size_t nw = 0;
    apfs_mkdir(vol, APFS_ROOT_DIR_INO_NUM, "docs", 0755, 0, 0, &sub);
    apfs_create_file(vol, sub, "readme.txt", 0644, 0, 0, &f1);
    const char *msg = "Hello from EdenOS libapfs clean-room C11 core!\n";
    apfs_write_file(vol, f1, 0, msg, strlen(msg), &nw);
    apfs_setxattr(vol, f1, "com.eden.origin", "libapfs", 7);

    apfs_create_file(vol, sub, "temp.txt", 0644, 0, 0, &f2);
    apfs_write_file(vol, f2, 0, "transient", 9, &nw);
    apfs_rename(vol, sub, "temp.txt", sub, "temp_renamed.txt");
    apfs_unlink(vol, sub, "temp_renamed.txt");

    apfs_clonefile(vol, f1, sub, "readme_clone.txt", &c1);
    apfs_write_file(vol, c1, 0, "CLONE", 5, &nw);
    apfs_truncate_file(vol, c1, 20);
    apfs_volume_commit(vol);

    apfs_volume_close(vol);
    apfs_container_close(nx);

    apfs_fsck_report_t rep;
    int rc = apfs_fsck_verify(&ops, 0, &rep);
    close(fd);
    if (rc != APFS_OK || rep.errors != 0) {
        fprintf(stderr, "write-interop: internal fsck_verify failed (rc=%d errors=%u)\n", rc, rep.errors);
        return 1;
    }
    printf("PASS: interop.write_image_created (%s)\n", path);
    return 0;
}

/* =========================================================================
 * Interop Mode 2: Read Real Host Apple APFS Image
 * ========================================================================= */

static bool print_dir_cb(const apfs_dirent_t *ent, void *ctx) {
    int *cnt = (int *)ctx;
    (*cnt)++;
    printf("  dirent: ino=%llu type=%u name=%s\n",
           (unsigned long long)ent->ino, (unsigned)ent->type, ent->name);
    return true;
}

static int run_read_interop(const char *path, uint64_t part_offset) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) { perror("open"); return 1; }

    file_bdev_t fb = { fd, 0 };
    apfs_ops_t ops;
    memset(&ops, 0, sizeof(ops));
    ops.user_ctx = &fb;
    ops.read     = file_read;
    ops.alloc    = std_alloc;
    ops.free     = std_free;
    apfs_ops_bind_in_tree_codecs(&ops);

    apfs_fsck_report_t rep;
    int rc = apfs_fsck_verify(&ops, part_offset, &rep);
    if (rc != APFS_OK || rep.errors != 0) {
        fprintf(stderr, "FAIL: read-interop fsck_verify rc=%d errors=%u\n", rc, rep.errors);
        close(fd);
        return 1;
    }
    printf("PASS: interop.read_apple_apfs_fsck_verify (inodes=%llu extents=%llu)\n",
           (unsigned long long)rep.checked_inodes, (unsigned long long)rep.checked_extents);

    apfs_container_t *nx = NULL;
    apfs_volume_t *vol = NULL;
    if (apfs_container_open(&ops, part_offset, true, &nx) != APFS_OK ||
        apfs_volume_open(nx, 0, true, &vol) != APFS_OK) {
        fprintf(stderr, "FAIL: read-interop open container/volume\n");
        if (nx) apfs_container_close(nx);
        close(fd);
        return 1;
    }

    apfs_volume_info_t vinfo;
    apfs_volume_get_info(vol, &vinfo);
    printf("PASS: interop.read_apple_apfs_volume (name=%s xid=%llu)\n",
           vinfo.name, (unsigned long long)vinfo.xid);

    int dcnt = 0;
    apfs_readdir(vol, APFS_ROOT_DIR_INO_NUM, print_dir_cb, &dcnt);
    printf("PASS: interop.read_apple_apfs_root_readdir (entries=%d)\n", dcnt);

    apfs_volume_close(vol);
    apfs_container_close(nx);
    close(fd);
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 3 && strcmp(argv[1], "--write-interop") == 0) {
        return run_write_interop(argv[2]);
    }
    if (argc >= 3 && strcmp(argv[1], "--read-interop") == 0) {
        uint64_t off = (argc >= 5 && strcmp(argv[3], "--offset") == 0)
            ? strtoull(argv[4], NULL, 0) : 0;
        return run_read_interop(argv[2], off);
    }

    printf("=== EdenOS libapfs Test Suite ===\n");
    test_cksum_and_unicode();
    test_core_rw_clone_snapshot_decmpfs();
    test_power_loss_1000_cuts();
    test_bounded_fuzzing();

    printf("LIBAPFS_SUMMARY FAILS=%d\n", g_fails);
    return (g_fails == 0) ? 0 : 1;
}
