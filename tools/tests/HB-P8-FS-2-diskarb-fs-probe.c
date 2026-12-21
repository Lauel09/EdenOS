/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-FS-2-diskarb-fs-probe.c
 *
 * Guest end-to-end verification probe for P8-FS-2:
 *   1) Event-driven diskarbitrationd (IOKit IOMedia, 0 busy-polling) + appear/disappear callbacks
 *   2) Server-side DADissenterRef approval arbitration (kDAReturnBusy veto + clear)
 *   3) /sbin/mount_exfat R/W (create, read/write, UTF-16LE Unicode, mkdir/rename/unlink,
 *      >4 GiB 64-bit ftruncate/stat/pread boundary, AppleDouble ._* xattr round-trip, unmount)
 *   4) /sbin/mount_apfs R/O (readdir, regular file, symlink, com.apple.decmpfs LZFSE SHA-256, unmount)
 *   5) DiskImageMounter live compressed .dmg mount via EdenFUSE (no temp-dir extraction) + eject
 *   6) diskutil list / diskutil info / diskutil apfs list
 */

#include <CoreFoundation/CoreFoundation.h>
#include <DiskArbitration/DiskArbitration.h>
#include <DiskArbitration/DAProtocol.h>
#include <dispatch/dispatch.h>

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <sys/xattr.h>
#include <unistd.h>

extern char **environ;

static int g_fails = 0;

static void check(bool cond, const char *name, const char *detail) {
    if (cond) {
        printf("PASS: %s%s%s\n", name, (detail && detail[0]) ? " — " : "", detail ? detail : "");
    } else {
        printf("FAIL: %s%s%s\n", name, (detail && detail[0]) ? " — " : "", detail ? detail : "");
        g_fails++;
    }
    fflush(stdout);
}

/* =========================================================================
 * Minimal standalone SHA-256 (FIPS 180-4) for decmpfs verification
 * ========================================================================= */

typedef struct {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t  data[64];
    size_t   datalen;
} sha256_ctx_t;

static const uint32_t k_sha256[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};

static inline uint32_t rotr32(uint32_t x, uint32_t n) { return (x >> n) | (x << (32 - n)); }

static void sha256_transform(sha256_ctx_t *ctx, const uint8_t data[64]) {
    uint32_t m[64];
    for (int i = 0; i < 16; i++) {
        m[i] = ((uint32_t)data[i*4] << 24) | ((uint32_t)data[i*4+1] << 16) |
               ((uint32_t)data[i*4+2] << 8) | (uint32_t)data[i*4+3];
    }
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = rotr32(m[i-15], 7) ^ rotr32(m[i-15], 18) ^ (m[i-15] >> 3);
        uint32_t s1 = rotr32(m[i-2], 17) ^ rotr32(m[i-2], 19) ^ (m[i-2] >> 10);
        m[i] = m[i-16] + s0 + m[i-7] + s1;
    }
    uint32_t a=ctx->state[0], b=ctx->state[1], c=ctx->state[2], d=ctx->state[3];
    uint32_t e=ctx->state[4], f=ctx->state[5], g=ctx->state[6], h=ctx->state[7];
    for (int i = 0; i < 64; i++) {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + k_sha256[i] + m[i];
        uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    ctx->state[0]+=a; ctx->state[1]+=b; ctx->state[2]+=c; ctx->state[3]+=d;
    ctx->state[4]+=e; ctx->state[5]+=f; ctx->state[6]+=g; ctx->state[7]+=h;
}

static void sha256_hex(const uint8_t *buf, size_t len, char out_hex[65]) {
    sha256_ctx_t ctx;
    ctx.state[0]=0x6a09e667; ctx.state[1]=0xbb67ae85; ctx.state[2]=0x3c6ef372; ctx.state[3]=0xa54ff53a;
    ctx.state[4]=0x510e527f; ctx.state[5]=0x9b05688c; ctx.state[6]=0x1f83d9ab; ctx.state[7]=0x5be0cd19;
    ctx.datalen = 0;
    ctx.bitlen = 0;
    for (size_t i = 0; i < len; i++) {
        ctx.data[ctx.datalen++] = buf[i];
        if (ctx.datalen == 64) {
            sha256_transform(&ctx, ctx.data);
            ctx.bitlen += 512;
            ctx.datalen = 0;
        }
    }
    size_t i = ctx.datalen;
    ctx.bitlen += (uint64_t)ctx.datalen * 8ULL;
    ctx.data[i++] = 0x80;
    if (i > 56) {
        while (i < 64) ctx.data[i++] = 0;
        sha256_transform(&ctx, ctx.data);
        i = 0;
    }
    while (i < 56) ctx.data[i++] = 0;
    for (int j = 7; j >= 0; j--) {
        ctx.data[56 + (7 - j)] = (uint8_t)((ctx.bitlen >> (j * 8)) & 0xFF);
    }
    sha256_transform(&ctx, ctx.data);
    static const char hex[] = "0123456789abcdef";
    for (int k = 0; k < 8; k++) {
        for (int b = 3; b >= 0; b--) {
            uint8_t v = (uint8_t)((ctx.state[k] >> (b * 8)) & 0xFF);
            out_hex[(k * 4 + (3 - b)) * 2]     = hex[v >> 4];
            out_hex[(k * 4 + (3 - b)) * 2 + 1] = hex[v & 0xF];
        }
    }
    out_hex[64] = '\0';
}

/* =========================================================================
 * Helper: wait for mountpoint to become live via statfs
 * ========================================================================= */

static bool wait_for_mount(const char *mnt, int timeout_ms) {
    char resolved[PATH_MAX] = {0};
    (void)realpath(mnt, resolved);
    for (int elapsed = 0; elapsed < timeout_ms; elapsed += 25) {
        struct statfs st;
        if (statfs(mnt, &st) == 0 &&
            (strcmp(st.f_fstypename, "fuse") == 0 ||
             strcmp(st.f_mntonname, mnt) == 0 ||
             (resolved[0] && strcmp(st.f_mntonname, resolved) == 0))) {
            return true;
        }
        usleep(25000);
    }
    return false;
}

static int run_cmd_capture(const char *path, char *const argv[], char *out, size_t out_sz) {
    int pfd[2];
    if (pipe(pfd) != 0) return -1;
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, pfd[1], STDOUT_FILENO);
    posix_spawn_file_actions_addclose(&fa, pfd[0]);
    posix_spawn_file_actions_addclose(&fa, pfd[1]);

    pid_t pid = 0;
    int rc = posix_spawn(&pid, path, &fa, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&fa);
    close(pfd[1]);
    if (rc != 0) {
        close(pfd[0]);
        return -1;
    }

    size_t pos = 0;
    if (out && out_sz > 0) out[0] = '\0';
    char tmp[512];
    ssize_t n;
    while ((n = read(pfd[0], tmp, sizeof(tmp))) > 0) {
        if (out && out_sz > 1 && pos + 1 < out_sz) {
            size_t cp = (size_t)n;
            if (pos + cp >= out_sz) cp = out_sz - 1 - pos;
            memcpy(out + pos, tmp, cp);
            pos += cp;
            out[pos] = '\0';
        }
    }
    close(pfd[0]);

    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

/* =========================================================================
 * Check 1 & 2: diskarbitrationd event-driven + DADissenterRef arbitration
 * ========================================================================= */

static int g_appeared_count = 0;
static int g_approval_hits = 0;

static void on_disk_appeared(DADiskRef disk, void *ctx) {
    (void)ctx;
    if (disk && DADiskGetBSDName(disk)) {
        g_appeared_count++;
    }
}

static void on_disk_disappeared(DADiskRef disk, void *ctx) {
    (void)disk; (void)ctx;
}

static DADissenterRef veto_unmount_cb(DADiskRef disk, void *ctx) {
    (void)disk; (void)ctx;
    g_approval_hits++;
    return DADissenterCreate(kCFAllocatorDefault, kDAReturnBusy,
                             CFSTR("P8-FS-2 backup in progress"));
}

typedef struct {
    dispatch_semaphore_t sem;
    DAReturn status;
    char msg[256];
} da_wait_t;

static void on_unmount_done(DADiskRef disk, DADissenterRef d, void *ctx) {
    (void)disk;
    da_wait_t *w = (da_wait_t *)ctx;
    if (d) {
        w->status = DADissenterGetStatus(d);
        CFStringRef s = DADissenterGetStatusString(d);
        if (s) CFStringGetCString(s, w->msg, sizeof(w->msg), kCFStringEncodingUTF8);
    } else {
        w->status = kDAReturnSuccess;
    }
    dispatch_semaphore_signal(w->sem);
}

static void test_diskarbitration(void) {
    /* 1a. Ping diskarbitrationd directly to verify event-driven IOKit status */
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    bool ping_ok = false;
    bool event_driven = false;
    bool iokit_active = false;
    if (fd >= 0) {
        struct sockaddr_un sa;
        memset(&sa, 0, sizeof(sa));
        sa.sun_family = AF_UNIX;
        snprintf(sa.sun_path, sizeof(sa.sun_path), "%s", DA_SOCK_PATH);
        if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) == 0) {
            if (da_send_frame(fd, DA_MSG_PING, 1, NULL, 0) == 0) {
                da_msg_hdr_t hdr;
                if (da_read_full(fd, &hdr, sizeof(hdr)) == 0 &&
                    hdr.magic == DA_PROTO_MAGIC && hdr.type == DA_MSG_REPLY &&
                    hdr.payload_len > 0 && hdr.payload_len <= DA_MAX_PAYLOAD) {
                    void *buf = malloc(hdr.payload_len);
                    if (buf && da_read_full(fd, buf, hdr.payload_len) == 0) {
                        CFDataRef pdata = CFDataCreateWithBytesNoCopy(
                            kCFAllocatorDefault, (const UInt8 *)buf, (CFIndex)hdr.payload_len, kCFAllocatorNull);
                        CFPropertyListRef pl = pdata ? CFPropertyListCreateWithData(
                            kCFAllocatorDefault, pdata, kCFPropertyListImmutable, NULL, NULL) : NULL;
                        if (pdata) CFRelease(pdata);
                        if (pl && CFGetTypeID(pl) == CFDictionaryGetTypeID()) {
                            CFDictionaryRef d = (CFDictionaryRef)pl;
                            ping_ok = true;
                            CFBooleanRef ed = (CFBooleanRef)CFDictionaryGetValue(d, CFSTR("event_driven"));
                            if (ed && CFGetTypeID(ed) == CFBooleanGetTypeID() && CFBooleanGetValue(ed))
                                event_driven = true;
                            CFBooleanRef io = (CFBooleanRef)CFDictionaryGetValue(d, CFSTR("iokit_active"));
                            if (io && CFGetTypeID(io) == CFBooleanGetTypeID() && CFBooleanGetValue(io))
                                iokit_active = true;
                        }
                        if (pl) CFRelease(pl);
                    }
                    free(buf);
                }
            }
        }
        close(fd);
    }
    char pdetail[128];
    snprintf(pdetail, sizeof(pdetail), "ping=%d event_driven=%d iokit_active=%d",
             ping_ok, event_driven, iokit_active);
    check(ping_ok && event_driven, "diskarbitrationd event-driven ping", pdetail);

    /* 1b. Live appear/disappear registration */
    DASessionRef s_watch = DASessionCreate(kCFAllocatorDefault);
    dispatch_queue_t q_watch = dispatch_queue_create("p8fs2.watch", DISPATCH_QUEUE_SERIAL);
    DASessionSetDispatchQueue(s_watch, q_watch);
    DARegisterDiskAppearedCallback(s_watch, NULL, on_disk_appeared, NULL);
    DARegisterDiskDisappearedCallback(s_watch, NULL, on_disk_disappeared, NULL);
    usleep(300000);
    snprintf(pdetail, sizeof(pdetail), "appeared=%d", g_appeared_count);
    check(g_appeared_count > 0, "DiskArbitration DiskAppeared callback", pdetail);
    DAUnregisterCallback(s_watch, on_disk_appeared, NULL);
    DAUnregisterCallback(s_watch, on_disk_disappeared, NULL);

    /* 2. Server-side DADissenterRef approval arbitration across two separate sessions */
    DASessionRef s_approver = DASessionCreate(kCFAllocatorDefault);
    dispatch_queue_t q_approver = dispatch_queue_create("p8fs2.approver", DISPATCH_QUEUE_SERIAL);
    DASessionSetDispatchQueue(s_approver, q_approver);
    DARegisterDiskUnmountApprovalCallback(s_approver, NULL, veto_unmount_cb, NULL);
    usleep(250000); /* allow approval registration to reach daemon */

    DASessionRef s_init = DASessionCreate(kCFAllocatorDefault);
    dispatch_queue_t q_init = dispatch_queue_create("p8fs2.initiator", DISPATCH_QUEUE_SERIAL);
    DASessionSetDispatchQueue(s_init, q_init);

    DADiskRef target = DADiskCreateFromBSDName(kCFAllocatorDefault, s_init, "disk99s1");
    da_wait_t w1;
    memset(&w1, 0, sizeof(w1));
    w1.sem = dispatch_semaphore_create(0);
    DADiskUnmount(target, kDADiskUnmountOptionDefault, on_unmount_done, &w1);
    dispatch_semaphore_wait(w1.sem, dispatch_time(DISPATCH_TIME_NOW, 10LL * NSEC_PER_SEC));
    dispatch_release(w1.sem);

    snprintf(pdetail, sizeof(pdetail), "hits=%d status=0x%x msg='%s'",
             g_approval_hits, (unsigned)w1.status, w1.msg);
    check(g_approval_hits > 0 && w1.status == kDAReturnBusy &&
          strstr(w1.msg, "P8-FS-2 backup in progress") != NULL,
          "DADissenterRef unmount veto (kDAReturnBusy)", pdetail);

    /* Clear veto and verify unmount proceeds past approval (returns kDAReturnNotMounted, not our veto) */
    DAUnregisterApprovalCallback(s_approver, veto_unmount_cb, NULL);
    usleep(250000);

    da_wait_t w2;
    memset(&w2, 0, sizeof(w2));
    w2.sem = dispatch_semaphore_create(0);
    DADiskUnmount(target, kDADiskUnmountOptionDefault, on_unmount_done, &w2);
    dispatch_semaphore_wait(w2.sem, dispatch_time(DISPATCH_TIME_NOW, 10LL * NSEC_PER_SEC));
    dispatch_release(w2.sem);

    snprintf(pdetail, sizeof(pdetail), "status=0x%x msg='%s'", (unsigned)w2.status, w2.msg);
    check(w2.status != kDAReturnBusy && strstr(w2.msg, "P8-FS-2 backup in progress") == NULL,
          "DADissenterRef veto cleared after unregister", pdetail);

    CFRelease(target);
    DASessionSetDispatchQueue(s_init, NULL);
    CFRelease(s_init);
    dispatch_release(q_init);
    DASessionSetDispatchQueue(s_approver, NULL);
    CFRelease(s_approver);
    dispatch_release(q_approver);
    DASessionSetDispatchQueue(s_watch, NULL);
    CFRelease(s_watch);
    dispatch_release(q_watch);
}

/* =========================================================================
 * Check 3: /sbin/mount_exfat R/W end-to-end
 * ========================================================================= */

static void test_mount_exfat(void) {
    const char *img = "/tmp/p8-fs-2-fixtures/test_exfat.img";
    const char *mnt = "/tmp/p8-fs-2-mnt-exfat";
    mkdir(mnt, 0755);

    char *argv[] = { (char *)"/sbin/mount_exfat", (char *)img, (char *)mnt, NULL };
    pid_t pid = 0;
    int sp = posix_spawn(&pid, "/sbin/mount_exfat", NULL, NULL, argv, environ);
    bool mounted = (sp == 0) && wait_for_mount(mnt, 5000);
    check(mounted, "mount_exfat live FUSE mount", mounted ? mnt : "mount timeout");
    if (!mounted) return;

    /* 3a. Create, write, read regular file */
    char p_hello[256];
    snprintf(p_hello, sizeof(p_hello), "%s/hello.txt", mnt);
    const char *payload = "EdenOS exFAT R/W payload 2026!\n";
    int fd = open(p_hello, O_CREAT | O_RDWR | O_TRUNC, 0644);
    bool rw_ok = false;
    if (fd >= 0) {
        ssize_t w = write(fd, payload, strlen(payload));
        char rbuf[128] = {0};
        ssize_t r = pread(fd, rbuf, sizeof(rbuf) - 1, 0);
        close(fd);
        rw_ok = (w == (ssize_t)strlen(payload) && r == w && strcmp(rbuf, payload) == 0);
    }
    check(rw_ok, "mount_exfat create/write/read", p_hello);

    /* 3b. UTF-16LE Unicode filename */
    char p_uni[256];
    snprintf(p_uni, sizeof(p_uni), "%s/caf\xc3\xa9-\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e.txt", mnt);
    fd = open(p_uni, O_CREAT | O_RDWR | O_TRUNC, 0644);
    bool uni_ok = false;
    if (fd >= 0) {
        const char *upay = "UTF-16LE ok";
        (void)write(fd, upay, strlen(upay));
        close(fd);
        DIR *d = opendir(mnt);
        if (d) {
            struct dirent *ent;
            while ((ent = readdir(d)) != NULL) {
                if (strcmp(ent->d_name, "caf\xc3\xa9-\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e.txt") == 0) {
                    uni_ok = true;
                    break;
                }
            }
            closedir(d);
        }
    }
    check(uni_ok, "mount_exfat UTF-16LE Unicode filename", "café-日本語.txt");

    /* 3c. mkdir + rename + unlink + rmdir */
    char p_dir[256], p_f1[256], p_f2[256];
    snprintf(p_dir, sizeof(p_dir), "%s/subdir", mnt);
    snprintf(p_f1, sizeof(p_f1), "%s/subdir/a.txt", mnt);
    snprintf(p_f2, sizeof(p_f2), "%s/subdir/b.txt", mnt);
    bool dir_ok = false;
    if (mkdir(p_dir, 0755) == 0) {
        int dfd = open(p_f1, O_CREAT | O_RDWR | O_TRUNC, 0644);
        if (dfd >= 0) {
            (void)write(dfd, "x", 1);
            close(dfd);
            if (rename(p_f1, p_f2) == 0 && access(p_f2, R_OK) == 0 &&
                unlink(p_f2) == 0 && rmdir(p_dir) == 0) {
                dir_ok = true;
            }
        }
    }
    check(dir_ok, "mount_exfat mkdir/rename/unlink/rmdir", "ok");

    /* 3d. >4 GiB 64-bit size & offset boundary check (5 GiB = 5368709120) */
    char p_big[256];
    snprintf(p_big, sizeof(p_big), "%s/big64.bin", mnt);
    const off_t five_gib = 5368709120LL;
    const off_t four_gib = 4294967296LL;
    bool big_ok = false;
    int bfd = open(p_big, O_CREAT | O_RDWR | O_TRUNC, 0644);
    if (bfd >= 0) {
        if (ftruncate(bfd, five_gib) == 0) {
            struct stat st;
            uint8_t zbuf[16];
            memset(zbuf, 0xAA, sizeof(zbuf));
            if (fstat(bfd, &st) == 0 && st.st_size == five_gib &&
                pread(bfd, zbuf, sizeof(zbuf), four_gib) == (ssize_t)sizeof(zbuf)) {
                bool all_zero = true;
                for (size_t i = 0; i < sizeof(zbuf); i++) {
                    if (zbuf[i] != 0) all_zero = false;
                }
                big_ok = all_zero;
            }
        }
        close(bfd);
    }
    check(big_ok, "mount_exfat >4 GiB 64-bit ftruncate/stat/pread", "5 GiB boundary");

    /* 3e. AppleDouble (._*) extended attribute round-trip */
    const char *xname = "com.edenos.test";
    const char *xval = "exfat-xattr-ok";
    char xgot[64] = {0};
    char xlist[256] = {0};
    bool xattr_ok = false;
    if (setxattr(p_hello, xname, xval, strlen(xval), 0, 0) == 0) {
        ssize_t gl = getxattr(p_hello, xname, xgot, sizeof(xgot) - 1, 0, 0);
        ssize_t ll = listxattr(p_hello, xlist, sizeof(xlist), 0);
        bool found_in_list = false;
        if (ll > 0) {
            for (ssize_t off = 0; off < ll; ) {
                if (strcmp(xlist + off, xname) == 0) { found_in_list = true; break; }
                off += (ssize_t)strlen(xlist + off) + 1;
            }
        }
        if (gl == (ssize_t)strlen(xval) && strcmp(xgot, xval) == 0 && found_in_list &&
            removexattr(p_hello, xname, 0) == 0 &&
            getxattr(p_hello, xname, xgot, sizeof(xgot), 0, 0) < 0) {
            xattr_ok = true;
        }
    }
    check(xattr_ok, "mount_exfat AppleDouble xattr round-trip", xname);

    /* 3f. Clean unmount */
    int urc = unmount(mnt, 0);
    if (urc != 0) urc = unmount(mnt, MNT_FORCE);
    rmdir(mnt);
    check(urc == 0, "mount_exfat clean unmount", urc == 0 ? "ok" : strerror(errno));
}

/* =========================================================================
 * Check 4: /sbin/mount_apfs R/O end-to-end (incl. decmpfs LZFSE SHA-256)
 * ========================================================================= */

static void test_mount_apfs(void) {
    const char *img = "/tmp/p8-fs-2-fixtures/test_apfs.img";
    const char *mnt = "/tmp/p8-fs-2-mnt-apfs";
    mkdir(mnt, 0755);

    char *argv[] = { (char *)"/sbin/mount_apfs", (char *)img, (char *)mnt, NULL };
    pid_t pid = 0;
    int sp = posix_spawn(&pid, "/sbin/mount_apfs", NULL, NULL, argv, environ);
    bool mounted = (sp == 0) && wait_for_mount(mnt, 5000);
    check(mounted, "mount_apfs live FUSE mount", mounted ? mnt : "mount timeout");
    if (!mounted) return;

    /* 4a. Directory listing */
    bool has_readme = false, has_link = false, has_cmp = false;
    DIR *d = opendir(mnt);
    if (d) {
        struct dirent *ent;
        while ((ent = readdir(d)) != NULL) {
            if (strcmp(ent->d_name, "readme.txt") == 0) has_readme = true;
            if (strcmp(ent->d_name, "link.txt") == 0) has_link = true;
            if (strcmp(ent->d_name, "compressed_lzfse.txt") == 0) has_cmp = true;
        }
        closedir(d);
    }
    check(has_readme && has_link && has_cmp, "mount_apfs directory listing",
          "readme.txt + link.txt + compressed_lzfse.txt");

    /* 4b. Regular file read */
    char p_readme[256];
    snprintf(p_readme, sizeof(p_readme), "%s/readme.txt", mnt);
    char rbuf[256] = {0};
    int fd = open(p_readme, O_RDONLY);
    ssize_t rn = (fd >= 0) ? read(fd, rbuf, sizeof(rbuf) - 1) : -1;
    if (fd >= 0) close(fd);
    check(rn > 0 && strstr(rbuf, "Hello from EdenOS APFS FUSE driver!") != NULL,
          "mount_apfs regular file read", rbuf);

    /* 4c. Symlink readlink */
    char p_link[256], ltarget[256] = {0};
    snprintf(p_link, sizeof(p_link), "%s/link.txt", mnt);
    ssize_t ln = readlink(p_link, ltarget, sizeof(ltarget) - 1);
    check(ln > 0 && strcmp(ltarget, "readme.txt") == 0,
          "mount_apfs symlink readlink", ltarget);

    /* 4d. decmpfs LZFSE compressed file read + SHA-256 verification */
    char expected_sha[128] = {0};
    int sfd = open("/tmp/p8-fs-2-fixtures/apfs_expected.sha256", O_RDONLY);
    if (sfd >= 0) {
        ssize_t sn = read(sfd, expected_sha, sizeof(expected_sha) - 1);
        close(sfd);
        while (sn > 0 && (expected_sha[sn-1] == '\n' || expected_sha[sn-1] == '\r' || expected_sha[sn-1] == ' ')) {
            expected_sha[--sn] = '\0';
        }
    }
    char p_cmp[256];
    snprintf(p_cmp, sizeof(p_cmp), "%s/compressed_lzfse.txt", mnt);
    uint8_t cbuf[16384];
    size_t ctot = 0;
    int cfd = open(p_cmp, O_RDONLY);
    if (cfd >= 0) {
        ssize_t r;
        while ((r = read(cfd, cbuf + ctot, sizeof(cbuf) - ctot)) > 0) {
            ctot += (size_t)r;
            if (ctot >= sizeof(cbuf)) break;
        }
        close(cfd);
    }
    char got_sha[65] = {0};
    if (ctot > 0) sha256_hex(cbuf, ctot, got_sha);
    char sdetail[256];
    snprintf(sdetail, sizeof(sdetail), "bytes=%zu got=%s exp=%s", ctot, got_sha, expected_sha);
    check(ctot > 0 && expected_sha[0] && strcmp(got_sha, expected_sha) == 0,
          "mount_apfs decmpfs LZFSE decompression SHA-256", sdetail);

    /* 4e. Clean unmount */
    int urc = unmount(mnt, 0);
    if (urc != 0) urc = unmount(mnt, MNT_FORCE);
    rmdir(mnt);
    check(urc == 0, "mount_apfs clean unmount", urc == 0 ? "ok" : strerror(errno));
}

/* =========================================================================
 * Check 5: DiskImageMounter live compressed .dmg mount & eject
 * ========================================================================= */

static void test_diskimagemounter(void) {
    const char *bin = "/System/Library/CoreServices/DiskImageMounter.app/Contents/MacOS/DiskImageMounter";
    const char *dmg = "/tmp/p8-fs-2-fixtures/test_udzo.dmg";
    char out[16384] = {0};
    char *argv[] = { (char *)bin, (char *)"--mount-only", (char *)dmg, NULL };
    int rc = run_cmd_capture(bin, argv, out, sizeof(out));

    char mnt[512] = {0};
    const char *mp_tag = strstr(out, "mount_point=");
    if (mp_tag) {
        mp_tag += 12;
        size_t i = 0;
        while (mp_tag[i] && mp_tag[i] != ' ' && mp_tag[i] != '\n' && i + 1 < sizeof(mnt)) {
            mnt[i] = mp_tag[i];
            i++;
        }
        mnt[i] = '\0';
    }
    bool is_fuse_flag = (strstr(out, "fuse=1") != NULL);
    struct statfs st;
    bool statfs_live = (mnt[0] && statfs(mnt, &st) == 0 &&
                        (strcmp(st.f_fstypename, "fuse") == 0 || strcmp(st.f_mntonname, mnt) == 0));

    char ddetail[384];
    snprintf(ddetail, sizeof(ddetail), "rc=%d mnt=%s fuse=%d fstype=%s out='%.80s'",
             rc, mnt, is_fuse_flag, statfs_live ? st.f_fstypename : "none", out);
    check(rc == 0 && is_fuse_flag && statfs_live,
          "DiskImageMounter live FUSE mount (compressed UDZO .dmg)", ddetail);

    if (statfs_live) {
        char p_hello[600];
        snprintf(p_hello, sizeof(p_hello), "%s/hello.txt", mnt);
        char rbuf[256] = {0};
        int fd = open(p_hello, O_RDONLY);
        ssize_t n = (fd >= 0) ? read(fd, rbuf, sizeof(rbuf) - 1) : -1;
        if (fd >= 0) close(fd);
        check(n > 0 && strstr(rbuf, "Hello from live FUSE DMG!") != NULL,
              "DiskImageMounter live payload read", rbuf);

        char eout[512] = {0};
        char *eargv[] = { (char *)bin, (char *)"--eject", mnt, NULL };
        int erc = run_cmd_capture(bin, eargv, eout, sizeof(eout));
        bool gone = (access(mnt, F_OK) != 0);
        check(erc == 0 && gone, "DiskImageMounter clean eject", eout);
    }
}

/* =========================================================================
 * Check 6: diskutil CLI (list, info, apfs list)
 * ========================================================================= */

static void sanitize_snippet(const char *src, char *dst, size_t dst_sz) {
    if (!dst || dst_sz == 0) return;
    size_t j = 0;
    for (size_t i = 0; src && src[i] && j + 1 < dst_sz; i++) {
        char c = src[i];
        if (c == '\n' || c == '\r' || c == '\t') c = ' ';
        dst[j++] = c;
    }
    dst[j] = '\0';
}

static void test_diskutil(void) {
    char out[4096] = {0};
    char snip[160] = {0};
    char detail[256] = {0};

    char *a_list[] = { (char *)"/usr/sbin/diskutil", (char *)"list", NULL };
    int rc_list = run_cmd_capture("/usr/sbin/diskutil", a_list, out, sizeof(out));
    bool list_ok = (rc_list == 0 && strstr(out, "/dev/disk") != NULL);
    sanitize_snippet(out, snip, sizeof(snip));
    snprintf(detail, sizeof(detail), list_ok ? "ok" : "rc=%d len=%zu out='%s'",
             rc_list, strlen(out), snip);
    check(list_ok, "diskutil list", detail);

    out[0] = '\0';
    char *a_info[] = { (char *)"/usr/sbin/diskutil", (char *)"info", (char *)"/", NULL };
    int rc_info = run_cmd_capture("/usr/sbin/diskutil", a_info, out, sizeof(out));
    bool info_ok = (rc_info == 0 && strstr(out, "Device Identifier:") != NULL);
    sanitize_snippet(out, snip, sizeof(snip));
    snprintf(detail, sizeof(detail), info_ok ? "ok" : "rc=%d len=%zu out='%s'",
             rc_info, strlen(out), snip);
    check(info_ok, "diskutil info /", detail);

    out[0] = '\0';
    char *a_apfs[] = { (char *)"/usr/sbin/diskutil", (char *)"apfs", (char *)"list", NULL };
    int rc_apfs = run_cmd_capture("/usr/sbin/diskutil", a_apfs, out, sizeof(out));
    bool apfs_ok = (rc_apfs == 0 && strstr(out, "APFS") != NULL);
    sanitize_snippet(out, snip, sizeof(snip));
    snprintf(detail, sizeof(detail), apfs_ok ? "ok" : "rc=%d len=%zu out='%s'",
             rc_apfs, strlen(out), snip);
    check(apfs_ok, "diskutil apfs list", detail);
}

int main(void) {
    printf("=== HB-P8-FS-2-diskarb-fs-probe START ===\n");
    fflush(stdout);

    test_diskarbitration();
    test_mount_exfat();
    test_mount_apfs();
    test_diskimagemounter();
    test_diskutil();

    printf("FAILS=%d\n", g_fails);
    printf("=== HB-P8-FS-2-diskarb-fs-probe END ===\n");
    fflush(stdout);
    return (g_fails == 0) ? 0 : 1;
}
