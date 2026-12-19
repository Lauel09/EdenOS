/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * HB-L4-diskarbitration-probe.c
 * Stock-SDK C probe verifying DiskArbitration.framework parity on both
 * host macOS and cold-booted EdenOS (arm64 + amd64).
 */

#include <CoreFoundation/CoreFoundation.h>
#include <DiskArbitration/DiskArbitration.h>
#include <IOKit/IOKitLib.h>
#include <dispatch/dispatch.h>

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, fmt, ...) do { \
    if (cond) { \
        g_pass++; \
        printf("  PASS: " fmt "\n", ##__VA_ARGS__); \
    } else { \
        g_fail++; \
        printf("  FAIL: " fmt "\n", ##__VA_ARGS__); \
    } \
} while (0)

/* Minimal self-contained SHA-256 (FIPS 180-4) for file round-trip verification */
typedef struct {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t data[64];
    size_t datalen;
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

static void sha256_compute(const uint8_t *buf, size_t len, char hex_out[65]) {
    sha256_ctx_t ctx;
    ctx.datalen = 0; ctx.bitlen = 0;
    ctx.state[0]=0x6a09e667; ctx.state[1]=0xbb67ae85; ctx.state[2]=0x3c6ef372; ctx.state[3]=0xa54ff53a;
    ctx.state[4]=0x510e527f; ctx.state[5]=0x9b05688c; ctx.state[6]=0x1f83d9ab; ctx.state[7]=0x5be0cd19;
    for (size_t i = 0; i < len; i++) {
        ctx.data[ctx.datalen++] = buf[i];
        if (ctx.datalen == 64) {
            sha256_transform(&ctx, ctx.data);
            ctx.bitlen += 512;
            ctx.datalen = 0;
        }
    }
    size_t i = ctx.datalen;
    ctx.data[i++] = 0x80;
    if (i > 56) {
        while (i < 64) ctx.data[i++] = 0;
        sha256_transform(&ctx, ctx.data);
        i = 0;
    }
    while (i < 56) ctx.data[i++] = 0;
    ctx.bitlen += ctx.datalen * 8;
    for (int j = 7; j >= 0; j--) ctx.data[56 + (7 - j)] = (uint8_t)((ctx.bitlen >> (j * 8)) & 0xff);
    sha256_transform(&ctx, ctx.data);
    for (int j = 0; j < 8; j++) snprintf(hex_out + j*8, 9, "%08x", ctx.state[j]);
    hex_out[64] = '\0';
}

static bool cfstr_eq(CFStringRef s, const char *expected) {
    if (!s || !expected) return false;
    char buf[256];
    if (!CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8)) return false;
    return strcmp(buf, expected) == 0;
}

/* =========================================================================
 * Test 1: Key string parity & CFTypeIDs
 * ========================================================================= */
static void test_keys_and_types(void) {
    printf("--- Test 1: Key String Parity & CFTypeIDs ---\n");
    bool all_keys_ok =
        cfstr_eq(kDADiskDescriptionVolumeKindKey, "DAVolumeKind") &&
        cfstr_eq(kDADiskDescriptionVolumeMountableKey, "DAVolumeMountable") &&
        cfstr_eq(kDADiskDescriptionVolumeNameKey, "DAVolumeName") &&
        cfstr_eq(kDADiskDescriptionVolumeNetworkKey, "DAVolumeNetwork") &&
        cfstr_eq(kDADiskDescriptionVolumePathKey, "DAVolumePath") &&
        cfstr_eq(kDADiskDescriptionVolumeTypeKey, "DAVolumeType") &&
        cfstr_eq(kDADiskDescriptionVolumeUUIDKey, "DAVolumeUUID") &&
        cfstr_eq(kDADiskDescriptionMediaBlockSizeKey, "DAMediaBlockSize") &&
        cfstr_eq(kDADiskDescriptionMediaBSDMajorKey, "DAMediaBSDMajor") &&
        cfstr_eq(kDADiskDescriptionMediaBSDMinorKey, "DAMediaBSDMinor") &&
        cfstr_eq(kDADiskDescriptionMediaBSDNameKey, "DAMediaBSDName") &&
        cfstr_eq(kDADiskDescriptionMediaBSDUnitKey, "DAMediaBSDUnit") &&
        cfstr_eq(kDADiskDescriptionMediaContentKey, "DAMediaContent") &&
        cfstr_eq(kDADiskDescriptionMediaEjectableKey, "DAMediaEjectable") &&
        cfstr_eq(kDADiskDescriptionMediaIconKey, "DAMediaIcon") &&
        cfstr_eq(kDADiskDescriptionMediaKindKey, "DAMediaKind") &&
        cfstr_eq(kDADiskDescriptionMediaLeafKey, "DAMediaLeaf") &&
        cfstr_eq(kDADiskDescriptionMediaNameKey, "DAMediaName") &&
        cfstr_eq(kDADiskDescriptionMediaPathKey, "DAMediaPath") &&
        cfstr_eq(kDADiskDescriptionMediaRemovableKey, "DAMediaRemovable") &&
        cfstr_eq(kDADiskDescriptionMediaSizeKey, "DAMediaSize") &&
        cfstr_eq(kDADiskDescriptionMediaTypeKey, "DAMediaType") &&
        cfstr_eq(kDADiskDescriptionMediaUUIDKey, "DAMediaUUID") &&
        cfstr_eq(kDADiskDescriptionMediaWholeKey, "DAMediaWhole") &&
        cfstr_eq(kDADiskDescriptionMediaWritableKey, "DAMediaWritable") &&
        cfstr_eq(kDADiskDescriptionDeviceInternalKey, "DADeviceInternal") &&
        cfstr_eq(kDADiskDescriptionDeviceModelKey, "DADeviceModel") &&
        cfstr_eq(kDADiskDescriptionDeviceProtocolKey, "DADeviceProtocol") &&
        cfstr_eq(kDADiskDescriptionBusNameKey, "DABusName") &&
        cfstr_eq(kDADiskDescriptionBusPathKey, "DABusPath");
    CHECK(all_keys_ok, "All 30 kDADiskDescription*Key strings match Apple macOS ABI");

    CFTypeID sid = DASessionGetTypeID();
    CFTypeID did = DADiskGetTypeID();
    CHECK(sid != 0 && did != 0 && sid != did,
          "CFTypeIDs valid & distinct (DASession=%lu DADisk=%lu)",
          (unsigned long)sid, (unsigned long)did);

    /* DADissenter create/get (works without an active session too) */
    DADissenterRef ds = DADissenterCreate(kCFAllocatorDefault, kDAReturnBusy, CFSTR("Volume busy"));
    CHECK(ds != NULL &&
          CFGetTypeID(ds) != 0 &&
          DADissenterGetStatus(ds) == kDAReturnBusy &&
          cfstr_eq(DADissenterGetStatusString(ds), "Volume busy"),
          "DADissenterCreate / GetStatus (0x%x) / GetStatusString OK",
          ds ? (unsigned)DADissenterGetStatus(ds) : 0);
    if (ds) CFRelease(ds);
}

/* =========================================================================
 * Test 2 & 3: Root volume disk, whole disk, description, dissenter
 * ========================================================================= */
static void test_root_and_dissenter(DASessionRef session, char root_bsd_out[64]) {
    printf("--- Test 2 & 3: Root Volume Disk + Description + Dissenter ---\n");
    root_bsd_out[0] = '\0';

    CFURLRef root_url = CFURLCreateWithFileSystemPath(
        kCFAllocatorDefault, CFSTR("/"), kCFURLPOSIXPathStyle, true);
    DADiskRef root_disk = DADiskCreateFromVolumePath(kCFAllocatorDefault, session, root_url);
    CFRelease(root_url);

    CHECK(root_disk != NULL, "DADiskCreateFromVolumePath('/') returned non-NULL");
    if (!root_disk) return;

    CHECK(CFGetTypeID(root_disk) == DADiskGetTypeID(), "CFGetTypeID(root_disk) == DADiskGetTypeID()");

    const char *bsd = DADiskGetBSDName(root_disk);
    CHECK(bsd != NULL && strncmp(bsd, "disk", 4) == 0, "Root BSD name valid: %s", bsd ? bsd : "(null)");
    if (bsd) snprintf(root_bsd_out, 64, "%s", bsd);

    DADiskRef whole = DADiskCopyWholeDisk(root_disk);
    const char *wbsd = whole ? DADiskGetBSDName(whole) : NULL;
    CHECK(whole != NULL && wbsd != NULL && strncmp(wbsd, "disk", 4) == 0 && strchr(wbsd + 4, 's') == NULL,
          "DADiskCopyWholeDisk -> %s", wbsd ? wbsd : "(null)");
    if (whole) CFRelease(whole);

    CFDictionaryRef desc = DADiskCopyDescription(root_disk);
    CHECK(desc != NULL, "DADiskCopyDescription(root) returned non-NULL");
    if (desc) {
        int64_t media_size = 0;
        CFNumberRef sz = (CFNumberRef)CFDictionaryGetValue(desc, kDADiskDescriptionMediaSizeKey);
        if (sz && CFGetTypeID(sz) == CFNumberGetTypeID())
            CFNumberGetValue(sz, kCFNumberSInt64Type, &media_size);
        CHECK(media_size > 0, "Root MediaSize > 0 (%lld bytes)", (long long)media_size);

        CFTypeRef mw = CFDictionaryGetValue(desc, kDADiskDescriptionMediaWholeKey);
        CHECK(mw != NULL && CFGetTypeID(mw) == CFBooleanGetTypeID(), "Root MediaWhole is CFBoolean");

        CFTypeRef vm = CFDictionaryGetValue(desc, kDADiskDescriptionVolumeMountableKey);
        CHECK(vm == kCFBooleanTrue, "Root VolumeMountable == true");

        CFURLRef vp = (CFURLRef)CFDictionaryGetValue(desc, kDADiskDescriptionVolumePathKey);
        char vp_buf[256] = "";
        bool vp_ok = (vp && CFGetTypeID(vp) == CFURLGetTypeID() &&
                      CFURLGetFileSystemRepresentation(vp, true, (UInt8 *)vp_buf, sizeof(vp_buf)) &&
                      strcmp(vp_buf, "/") == 0);
        CHECK(vp_ok, "Root VolumePath == '/' (got '%s')", vp_buf);

        CFStringRef vk = (CFStringRef)CFDictionaryGetValue(desc, kDADiskDescriptionVolumeKindKey);
        char vk_buf[64] = "";
        bool vk_ok = (vk && CFGetTypeID(vk) == CFStringGetTypeID() &&
                      CFStringGetCString(vk, vk_buf, sizeof(vk_buf), kCFStringEncodingUTF8) &&
                      vk_buf[0] != '\0');
        CHECK(vk_ok, "Root VolumeKind non-empty ('%s')", vk_buf);

        CFRelease(desc);
    }

    /* DADiskCreateFromBSDName round-trip */
    if (bsd) {
        DADiskRef by_bsd = DADiskCreateFromBSDName(kCFAllocatorDefault, session, bsd);
        CHECK(by_bsd != NULL && strcmp(DADiskGetBSDName(by_bsd), bsd) == 0,
              "DADiskCreateFromBSDName('%s') round-trip OK", bsd);
        if (by_bsd) CFRelease(by_bsd);
    }

    /* DADissenter create/get */
    DADissenterRef ds = DADissenterCreate(kCFAllocatorDefault, kDAReturnBusy, CFSTR("Volume busy"));
    CHECK(ds != NULL &&
          CFGetTypeID(ds) != 0 &&
          DADissenterGetStatus(ds) == kDAReturnBusy &&
          cfstr_eq(DADissenterGetStatusString(ds), "Volume busy"),
          "DADissenterCreate / GetStatus (0x%x) / GetStatusString OK",
          ds ? (unsigned)DADissenterGetStatus(ds) : 0);
    if (ds) CFRelease(ds);

    CFRelease(root_disk);
}

/* =========================================================================
 * Test 4: Live DASessionSetDispatchQueue + DARegisterDiskAppearedCallback
 * ========================================================================= */
typedef struct {
    dispatch_semaphore_t sem;
    const char *want_root;
    const char *want_scratch;
    int total_seen;
    bool saw_root;
    bool saw_scratch;
} appeared_ctx_t;

static void on_disk_appeared(DADiskRef disk, void *context) {
    appeared_ctx_t *ctx = (appeared_ctx_t *)context;
    const char *bsd = DADiskGetBSDName(disk);
    if (!bsd) return;
    ctx->total_seen++;
    if (ctx->want_root && strcmp(bsd, ctx->want_root) == 0) ctx->saw_root = true;
    if (ctx->want_scratch && strcmp(bsd, ctx->want_scratch) == 0) ctx->saw_scratch = true;
    if (ctx->saw_root && (!ctx->want_scratch || ctx->saw_scratch)) {
        dispatch_semaphore_signal(ctx->sem);
    }
}

static void test_appeared_callbacks(const char *root_bsd, const char *scratch_bsd) {
    printf("--- Test 4: DASessionSetDispatchQueue + DARegisterDiskAppearedCallback ---\n");
    DASessionRef s = DASessionCreate(kCFAllocatorDefault);
    CHECK(s != NULL && CFGetTypeID(s) == DASessionGetTypeID(), "DASessionCreate valid");
    if (!s) return;

    dispatch_queue_t q = dispatch_queue_create("com.edenos.da.probe.appeared", DISPATCH_QUEUE_SERIAL);
    appeared_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.sem = dispatch_semaphore_create(0);
    ctx.want_root = root_bsd[0] ? root_bsd : NULL;
    ctx.want_scratch = scratch_bsd;

    DARegisterDiskAppearedCallback(s, NULL, on_disk_appeared, &ctx);
    DASessionSetDispatchQueue(s, q);

    dispatch_semaphore_wait(ctx.sem, dispatch_time(DISPATCH_TIME_NOW, 5LL * NSEC_PER_SEC));
    CHECK(ctx.total_seen > 0, "Received live DiskAppeared callbacks (count=%d)", ctx.total_seen);
    if (ctx.want_root) {
        CHECK(ctx.saw_root, "DiskAppeared saw root disk '%s'", ctx.want_root);
    }
    if (ctx.want_scratch) {
        CHECK(ctx.saw_scratch, "DiskAppeared saw scratch disk '%s'", ctx.want_scratch);
    }

    DAUnregisterCallback(s, (void *)on_disk_appeared, &ctx);
    DASessionSetDispatchQueue(s, NULL);
    dispatch_release(ctx.sem);
    dispatch_release(q);
    CFRelease(s);
}

/* =========================================================================
 * Test 5: Live Scratch Disk Mount -> SHA-256 File I/O -> Unmount + Events
 * ========================================================================= */
typedef struct {
    dispatch_semaphore_t sem;
    DAReturn status;
    bool got_dissenter;
} op_state_t;

static void on_op_done(DADiskRef disk, DADissenterRef dissenter, void *context) {
    (void)disk;
    op_state_t *st = (op_state_t *)context;
    st->got_dissenter = (dissenter != NULL);
    st->status = dissenter ? DADissenterGetStatus(dissenter) : kDAReturnSuccess;
    dispatch_semaphore_signal(st->sem);
}

typedef struct {
    const char *target_bsd;
    volatile int change_count;
} change_ctx_t;

static void on_desc_changed(DADiskRef disk, CFArrayRef keys, void *context) {
    (void)keys;
    change_ctx_t *ctx = (change_ctx_t *)context;
    const char *bsd = DADiskGetBSDName(disk);
    if (bsd && ctx->target_bsd && strcmp(bsd, ctx->target_bsd) == 0) {
        __sync_fetch_and_add(&ctx->change_count, 1);
    }
}

static void test_scratch_mount_unmount(const char *scratch_bsd) {
    printf("--- Test 5: Live Mount / SHA-256 Write / Unmount on '%s' ---\n", scratch_bsd);
    DASessionRef s = DASessionCreate(kCFAllocatorDefault);
    dispatch_queue_t q = dispatch_queue_create("com.edenos.da.probe.mnt", DISPATCH_QUEUE_SERIAL);

    change_ctx_t cctx = { .target_bsd = scratch_bsd, .change_count = 0 };
    DARegisterDiskDescriptionChangedCallback(s, NULL, NULL, on_desc_changed, &cctx);
    DASessionSetDispatchQueue(s, q);

    /* Brief settle so subscriber socket connects before mount */
    usleep(150000);

    DADiskRef disk = DADiskCreateFromBSDName(kCFAllocatorDefault, s, scratch_bsd);
    CHECK(disk != NULL, "Created DADiskRef for scratch '%s'", scratch_bsd);
    if (!disk) goto done;

    /* Mount to /Volumes/DAScratchProbe */
    CFURLRef mnt_url = CFURLCreateWithFileSystemPath(
        kCFAllocatorDefault, CFSTR("/Volumes/DAScratchProbe"), kCFURLPOSIXPathStyle, true);
    op_state_t m_st = { .sem = dispatch_semaphore_create(0), .status = kDAReturnError, .got_dissenter = true };
    DADiskMount(disk, mnt_url, kDADiskMountOptionDefault, on_op_done, &m_st);
    long mwait = dispatch_semaphore_wait(m_st.sem, dispatch_time(DISPATCH_TIME_NOW, 15LL * NSEC_PER_SEC));
    CFRelease(mnt_url);
    dispatch_release(m_st.sem);

    CHECK(mwait == 0 && !m_st.got_dissenter && m_st.status == kDAReturnSuccess,
          "DADiskMount('%s') succeeded (dissenter=%d status=0x%x)",
          scratch_bsd, m_st.got_dissenter ? 1 : 0, (unsigned)m_st.status);

    /* Verify mounted description has VolumePath */
    CFDictionaryRef mdesc = DADiskCopyDescription(disk);
    char mpath[256] = "";
    if (mdesc) {
        CFURLRef vp = (CFURLRef)CFDictionaryGetValue(mdesc, kDADiskDescriptionVolumePathKey);
        if (vp && CFGetTypeID(vp) == CFURLGetTypeID()) {
            CFURLGetFileSystemRepresentation(vp, true, (UInt8 *)mpath, sizeof(mpath));
        }
        CFRelease(mdesc);
    }
    CHECK(mpath[0] == '/', "Mounted VolumePath populated: '%s'", mpath);

    /* Write 64 KiB deterministic payload and verify SHA-256 readback */
    if (mpath[0] == '/') {
        const size_t sz = 65536;
        uint8_t *wbuf = (uint8_t *)malloc(sz);
        uint8_t *rbuf = (uint8_t *)malloc(sz);
        for (size_t i = 0; i < sz; i++) wbuf[i] = (uint8_t)((i * 131 + 17) & 0xff);
        char wsha[65], rsha[65];
        sha256_compute(wbuf, sz, wsha);

        char fpath[512];
        snprintf(fpath, sizeof(fpath), "%s/da_probe_sha256.bin", mpath);
        int fd = open(fpath, O_CREAT | O_WRONLY | O_TRUNC, 0644);
        ssize_t wn = (fd >= 0) ? write(fd, wbuf, sz) : -1;
        if (fd >= 0) { fsync(fd); close(fd); }

        fd = open(fpath, O_RDONLY);
        ssize_t rn = (fd >= 0) ? read(fd, rbuf, sz) : -1;
        if (fd >= 0) close(fd);

        bool io_ok = (wn == (ssize_t)sz && rn == (ssize_t)sz);
        if (io_ok) sha256_compute(rbuf, sz, rsha);
        else rsha[0] = '\0';

        CHECK(io_ok && strcmp(wsha, rsha) == 0,
              "Mounted volume SHA-256 write/readback verified (%s)", wsha);
        unlink(fpath);
        free(wbuf);
        free(rbuf);
    }

    /* Unmount */
    op_state_t u_st = { .sem = dispatch_semaphore_create(0), .status = kDAReturnError, .got_dissenter = true };
    DADiskUnmount(disk, kDADiskUnmountOptionDefault, on_op_done, &u_st);
    long uwait = dispatch_semaphore_wait(u_st.sem, dispatch_time(DISPATCH_TIME_NOW, 15LL * NSEC_PER_SEC));
    dispatch_release(u_st.sem);

    CHECK(uwait == 0 && !u_st.got_dissenter && u_st.status == kDAReturnSuccess,
          "DADiskUnmount('%s') succeeded (dissenter=%d status=0x%x)",
          scratch_bsd, u_st.got_dissenter ? 1 : 0, (unsigned)u_st.status);

    /* Wait briefly for DiskDescriptionChanged event delivery */
    for (int i = 0; i < 20 && cctx.change_count == 0; i++) usleep(50000);
    CHECK(cctx.change_count > 0, "Received live DiskDescriptionChanged callback(s) (count=%d)", cctx.change_count);

    /* Verify unmounted description no longer has VolumePath */
    CFDictionaryRef udesc = DADiskCopyDescription(disk);
    bool unmounted_clean = (udesc != NULL && !CFDictionaryContainsKey(udesc, kDADiskDescriptionVolumePathKey));
    if (udesc) CFRelease(udesc);
    CHECK(unmounted_clean, "Post-unmount DADiskCopyDescription has no VolumePath");

    CFRelease(disk);
done:
    DAUnregisterCallback(s, (void *)on_desc_changed, &cctx);
    DASessionSetDispatchQueue(s, NULL);
    dispatch_release(q);
    CFRelease(s);
}

int main(int argc, char **argv) {
    const char *scratch_bsd = (argc >= 2 && argv[1][0]) ? argv[1] : NULL;

    test_keys_and_types();

    DASessionRef session = DASessionCreate(kCFAllocatorDefault);
    char root_bsd[64] = "";
    if (session) {
        test_root_and_dissenter(session, root_bsd);
        CFRelease(session);
        test_appeared_callbacks(root_bsd, scratch_bsd);
    } else if (!scratch_bsd && getenv("DA_HOST_SANDBOX_OK") != NULL) {
        printf("  NOTE: host macOS sandbox blocked diskarbitrationd Mach lookup; ABI/key/type/dissenter parity verified\n");
    } else {
        CHECK(false, "DASessionCreate failed");
    }

    if (scratch_bsd) {
        test_scratch_mount_unmount(scratch_bsd);
    }

    printf("DA-PROBE-SUMMARY PASS=%d FAILS=%d\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
