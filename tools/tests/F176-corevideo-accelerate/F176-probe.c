/* SPDX-License-Identifier: MPL-2.0 */
/* F176 differential probe: CoreVideo CVPixelBuffer (IOSurface-backed,
   planar/BGRA, lock/baseAddress) and an Accelerate subset (vDSP, vImage,
   cblas).  Built once on the host for arm64 against the macOS SDK and run
   both on the host and in the EdenOS guest; the golden file is the host
   output.

   Line format: "F176 <class> <check> <values...>"
     X  exact string comparison
     F  exact float comparison (%a bit patterns)
     T  float comparison with relative tolerance (%.9g)
     S  8-bit pixel comparison with absolute tolerance (integers)
   The gate (F176-gate) compares guest lines against the golden file. */
#include <CoreVideo/CoreVideo.h>
#include <Accelerate/Accelerate.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurface.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static uint32_t rng = 0x12345678u;
static uint32_t xr(void) {
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return rng;
}

static uint64_t fnv(const void *p, size_t n) {
    const uint8_t *b = p; uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ull; }
    return h;
}

static CFMutableDictionaryRef dict(void) {
    return CFDictionaryCreateMutable(0, 0, &kCFTypeDictionaryKeyCallBacks,
                                     &kCFTypeDictionaryValueCallBacks);
}
static void setint(CFMutableDictionaryRef d, CFStringRef k, int v) {
    CFNumberRef n = CFNumberCreate(0, kCFNumberIntType, &v);
    CFDictionarySetValue(d, k, n);
    CFRelease(n);
}

static CVPixelBufferRef make_pb(int w, int h, OSType pf, int iosurf, CVReturn *outRet) {
    CFMutableDictionaryRef a = dict();
    setint(a, kCVPixelBufferWidthKey, w);
    setint(a, kCVPixelBufferHeightKey, h);
    setint(a, kCVPixelBufferPixelFormatTypeKey, (int)pf);
    if (iosurf) {
        CFMutableDictionaryRef ip = dict();
        CFDictionarySetValue(a, kCVPixelBufferIOSurfacePropertiesKey, ip);
        CFRelease(ip);
    }
    CVPixelBufferRef pb = NULL;
    CVReturn r = CVPixelBufferCreate(0, w, h, pf, a, &pb);
    CFRelease(a);
    if (outRet) *outRet = r;
    return pb;
}

/* ---- CoreVideo ---------------------------------------------------- */

static void pb_bgra(void) {
    CVReturn r = -1;
    CVPixelBufferRef pb = make_pb(64, 48, 'BGRA', 1, &r);
    if (!pb) { printf("F176 X pb.bgra.create ret=%d pb=0\n", r); return; }
    printf("F176 X pb.bgra.create ret=%d w=%zu h=%zu pf=%u planar=%d planes=%zu bpr=%zu ds=%zu ios=%d\n",
           r, CVPixelBufferGetWidth(pb), CVPixelBufferGetHeight(pb),
           CVPixelBufferGetPixelFormatType(pb), CVPixelBufferIsPlanar(pb),
           CVPixelBufferGetPlaneCount(pb), CVPixelBufferGetBytesPerRow(pb),
           CVPixelBufferGetDataSize(pb), CVPixelBufferGetIOSurface(pb) != NULL);
    printf("F176 X pb.bgra.typeid cvpb=%d nonstring=%d\n",
           CFGetTypeID(pb) == CVPixelBufferGetTypeID(),
           CFGetTypeID(pb) != CFStringGetTypeID());
    printf("F176 X pb.bgra.beforelock base=%d\n", CVPixelBufferGetBaseAddress(pb) != NULL);

    IOSurfaceRef s = CVPixelBufferGetIOSurface(pb);
    if (s) {
        printf("F176 X pb.bgra.ios w=%zu h=%zu pf=%u planes=%zu bpr=%zu\n",
               IOSurfaceGetWidth(s), IOSurfaceGetHeight(s),
               IOSurfaceGetPixelFormat(s), IOSurfaceGetPlaneCount(s),
               IOSurfaceGetBytesPerRow(s));
    }

    CVReturn lr = CVPixelBufferLockBaseAddress(pb, 0);
    uint8_t *base = CVPixelBufferGetBaseAddress(pb);
    size_t bpr = CVPixelBufferGetBytesPerRow(pb);
    printf("F176 X pb.bgra.lock ret=%d base=%d\n", lr, base != NULL);
    if (base) {
        for (size_t y = 0; y < 48; y++)
            for (size_t x = 0; x < bpr; x++)
                base[y * bpr + x] = (uint8_t)(x * 7 + y * 13 + (x >> 3));
        printf("F176 X pb.bgra.hash %016llx\n", (unsigned long long)fnv(base, bpr * 48));
    }
    CVReturn ur = CVPixelBufferUnlockBaseAddress(pb, 0);
    printf("F176 X pb.bgra.unlock ret=%d afterlock base=%d\n", ur, CVPixelBufferGetBaseAddress(pb) != NULL);
    if (s) {
        void *sb = IOSurfaceGetBaseAddress(s);
        printf("F176 X pb.bgra.iosbase same=%d hash=%016llx\n",
               sb == base, sb ? (unsigned long long)fnv(sb, bpr * 48) : 0ull);
    }
    lr = CVPixelBufferLockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);
    base = CVPixelBufferGetBaseAddress(pb);
    printf("F176 X pb.bgra.lockro ret=%d base=%d hash=%016llx\n", lr, base != NULL,
           base ? (unsigned long long)fnv(base, bpr * 48) : 0ull);
    CVPixelBufferUnlockBaseAddress(pb, kCVPixelBufferLock_ReadOnly);

    CFStringRef key = CFSTR("F176Key"), val = CFSTR("F176Value");
    CVAttachmentMode mode = 0;
    CVBufferSetAttachment(pb, key, val, kCVAttachmentMode_ShouldPropagate);
    CFTypeRef got = CVBufferGetAttachment(pb, key, &mode);
    printf("F176 X pb.bgra.att get=%d mode=%d has=%d\n",
           got == val, mode, CVBufferHasAttachment(pb, key));
    CFTypeRef copied = CVBufferCopyAttachment(pb, key, &mode);
    printf("F176 X pb.bgra.attcopy same=%d mode=%d\n", copied == val, mode);
    if (copied) CFRelease(copied);
    CVBufferRemoveAttachment(pb, key);
    printf("F176 X pb.bgra.attremove has=%d\n", CVBufferHasAttachment(pb, key));
    CVPixelBufferRelease(pb);
}

static void pb_planar(void) {
    CVReturn r = -1;
    CVPixelBufferRef pb = make_pb(64, 48, '420v', 1, &r);
    if (!pb) { printf("F176 X pb.420v.create ret=%d pb=0\n", r); return; }
    printf("F176 X pb.420v.create ret=%d w=%zu h=%zu pf=%u planar=%d planes=%zu ios=%d\n",
           r, CVPixelBufferGetWidth(pb), CVPixelBufferGetHeight(pb),
           CVPixelBufferGetPixelFormatType(pb), CVPixelBufferIsPlanar(pb),
           CVPixelBufferGetPlaneCount(pb), CVPixelBufferGetIOSurface(pb) != NULL);
    for (size_t i = 0; i < CVPixelBufferGetPlaneCount(pb); i++)
        printf("F176 X pb.420v.plane%zu w=%zu h=%zu bpr=%zu\n", i,
               CVPixelBufferGetWidthOfPlane(pb, i), CVPixelBufferGetHeightOfPlane(pb, i),
               CVPixelBufferGetBytesPerRowOfPlane(pb, i));
    IOSurfaceRef s = CVPixelBufferGetIOSurface(pb);
    if (s) printf("F176 X pb.420v.ios planes=%zu\n", IOSurfaceGetPlaneCount(s));
    CVReturn lr = CVPixelBufferLockBaseAddress(pb, 0);
    printf("F176 X pb.420v.lock ret=%d base=%d\n", lr, CVPixelBufferGetBaseAddress(pb) != NULL);
    uint8_t *p0 = CVPixelBufferGetBaseAddressOfPlane(pb, 0);
    uint8_t *p1 = CVPixelBufferGetBaseAddressOfPlane(pb, 1);
    size_t b0 = CVPixelBufferGetBytesPerRowOfPlane(pb, 0);
    size_t b1 = CVPixelBufferGetBytesPerRowOfPlane(pb, 1);
    for (size_t y = 0; y < 48; y++)
        for (size_t x = 0; x < b0; x++) p0[y * b0 + x] = (uint8_t)(x + y * 3);
    for (size_t y = 0; y < 24; y++)
        for (size_t x = 0; x < b1; x++) p1[y * b1 + x] = (uint8_t)(x * 5 + y);
    printf("F176 X pb.420v.hash %016llx %016llx\n",
           (unsigned long long)fnv(p0, b0 * 48), (unsigned long long)fnv(p1, b1 * 24));
    printf("F176 X pb.420v.nooverlap %d\n", p1 >= p0 + b0 * 48);
    CVPixelBufferUnlockBaseAddress(pb, 0);
    CVPixelBufferRelease(pb);

    pb = make_pb(64, 48, '420f', 0, &r);
    printf("F176 X pb.420f.malloc ret=%d planar=%d planes=%zu ios=%d bpr0=%zu bpr1=%zu\n",
           r, pb ? CVPixelBufferIsPlanar(pb) : -1, pb ? CVPixelBufferGetPlaneCount(pb) : 0,
           pb ? CVPixelBufferGetIOSurface(pb) != NULL : -1,
           pb ? CVPixelBufferGetBytesPerRowOfPlane(pb, 0) : 0,
           pb ? CVPixelBufferGetBytesPerRowOfPlane(pb, 1) : 0);
    if (pb) CVPixelBufferRelease(pb);
}

static void pb_malloc(void) {
    CVReturn r = -1;
    CVPixelBufferRef pb = make_pb(64, 48, 'BGRA', 0, &r);
    printf("F176 X pb.malloc.create ret=%d ios=%d bpr=%zu ds=%zu\n", r,
           pb ? CVPixelBufferGetIOSurface(pb) != NULL : -1,
           pb ? CVPixelBufferGetBytesPerRow(pb) : 0,
           pb ? CVPixelBufferGetDataSize(pb) : 0);
    if (pb) {
        CVPixelBufferLockBaseAddress(pb, 0);
        uint8_t *b = CVPixelBufferGetBaseAddress(pb);
        memset(b, 0x5a, CVPixelBufferGetBytesPerRow(pb) * 48);
        printf("F176 X pb.malloc.hash %016llx\n",
               (unsigned long long)fnv(b, CVPixelBufferGetBytesPerRow(pb) * 48));
        CVPixelBufferUnlockBaseAddress(pb, 0);
        CVPixelBufferRelease(pb);
    }
}

static void pb_withbytes(void) {
    enum { W = 10, H = 6, BPR = 64 };
    uint8_t *buf = calloc(BPR, H);
    CVPixelBufferRef pb = NULL;
    CVReturn r = CVPixelBufferCreateWithBytes(0, W, H, 'BGRA', buf, BPR, 0, 0, 0, &pb);
    printf("F176 X pb.bytes.create ret=%d bpr=%zu ds=%zu planar=%d ios=%d\n", r,
           CVPixelBufferGetBytesPerRow(pb), CVPixelBufferGetDataSize(pb),
           CVPixelBufferIsPlanar(pb), CVPixelBufferGetIOSurface(pb) != NULL);
    CVPixelBufferLockBaseAddress(pb, 0);
    printf("F176 X pb.bytes.base same=%d\n", CVPixelBufferGetBaseAddress(pb) == buf);
    CVPixelBufferUnlockBaseAddress(pb, 0);
    CVPixelBufferRelease(pb);
    buf[0] = 0x77;
    printf("F176 X pb.bytes.owned value=%d\n", buf[0]);
    free(buf);
}

static void pb_withios(void) {
    CFMutableDictionaryRef d = dict();
    setint(d, kIOSurfaceWidth, 32);
    setint(d, kIOSurfaceHeight, 16);
    setint(d, kIOSurfacePixelFormat, 'BGRA');
    IOSurfaceRef s = IOSurfaceCreate(d);
    CFRelease(d);
    CVPixelBufferRef pb = NULL;
    CVReturn r = CVPixelBufferCreateWithIOSurface(0, s, 0, &pb);
    printf("F176 X pb.withios.create ret=%d w=%zu h=%zu pf=%u bpr=%zu same=%d\n", r,
           pb ? CVPixelBufferGetWidth(pb) : 0, pb ? CVPixelBufferGetHeight(pb) : 0,
           pb ? CVPixelBufferGetPixelFormatType(pb) : 0,
           pb ? CVPixelBufferGetBytesPerRow(pb) : 0,
           pb ? CVPixelBufferGetIOSurface(pb) == s : 0);
    if (pb) CVPixelBufferRelease(pb);
    CFRelease(s);
}

static void pb_errors(void) {
    CVPixelBufferRef pb = NULL;
    CVReturn r = CVPixelBufferCreate(0, 16, 8, 0x12345678, 0, &pb);
    printf("F176 X pb.err.badpf ret=%d pb=%d\n", r, pb != NULL);
    pb = NULL;
    r = CVPixelBufferCreate(0, 0, 8, 'BGRA', 0, &pb);
    printf("F176 X pb.err.zerow ret=%d pb=%d\n", r, pb != NULL);
    pb = NULL;
    r = CVPixelBufferCreate(0, 16, 0, 'BGRA', 0, &pb);
    printf("F176 X pb.err.zeroh ret=%d pb=%d\n", r, pb != NULL);
}

/* ---- vDSP ---------------------------------------------------------- */

static float fa[16] = {1.5f, -2.25f, 3.125f, -4.0625f, 5.5f, -6.75f, 7.25f, -8.125f,
                       0.5f, -1.25f, 2.0f, -3.0f, 4.0f, -5.0f, 6.0f, -7.0f};
static float fb[16] = {0.25f, 1.5f, -2.0f, 3.5f, -0.5f, 2.25f, 1.0f, -1.0f,
                       4.0f, 0.125f, -3.0f, 2.5f, -1.5f, 0.75f, 2.0f, -4.0f};

static void prf(const char *cls, const char *tag, const float *v, int n) {
    printf("F176 %s %s", cls, tag);
    for (int i = 0; i < n; i++) printf(" %a", v[i]);
    printf("\n");
}

static void vdsp(void) {
    float c[16], s = 1.5f, r = 0;
    vDSP_vadd(fa, 1, fb, 1, c, 1, 16); prf("F", "vdsp.vadd", c, 16);
    vDSP_vmul(fa, 1, fb, 1, c, 1, 16); prf("F", "vdsp.vmul", c, 16);
    vDSP_vsmul(fa, 1, &s, c, 1, 16); prf("F", "vdsp.vsmul", c, 16);
    s = -0.5f;
    vDSP_vsadd(fa, 1, &s, c, 1, 16); prf("F", "vdsp.vsadd", c, 16);
    vDSP_dotpr(fa, 1, fb, 1, &r, 16); printf("F176 T vdsp.dotpr %.9g\n", r);
    vDSP_meanv(fa, 1, &r, 16); printf("F176 T vdsp.meanv %.9g\n", r);
    vDSP_maxv(fa, 1, &r, 16); printf("F176 F vdsp.maxv %a\n", r);
    vDSP_minv(fa, 1, &r, 16); printf("F176 F vdsp.minv %a\n", r);
    vDSP_vclr(c, 1, 16); prf("F", "vdsp.vclr", c, 16);
    s = 2.5f;
    vDSP_vfill(&s, c, 1, 16); prf("F", "vdsp.vfill", c, 16);
}

/* ---- vImage -------------------------------------------------------- */

static void vimage(void) {
    enum { W = 4, H = 3, RB = W * 4 };
    uint8_t src[H][RB] = {
        {10, 20, 30, 255, 40, 50, 60, 128, 70, 80, 90, 1, 100, 110, 120, 0},
        {5, 6, 7, 200, 8, 9, 10, 64, 11, 12, 13, 255, 14, 15, 16, 3},
        {250, 240, 230, 128, 220, 210, 200, 255, 190, 180, 170, 0, 160, 150, 140, 17},
    };
    uint8_t dst[H][RB];
    vImage_Buffer sb = { src, H, W, RB }, db = { dst, H, W, RB };
    vImage_Error e = vImagePremultiplyData_RGBA8888(&sb, &db, kvImageNoFlags);
    printf("F176 X vimg.premul ret=%ld", (long)e);
    for (int y = 0; y < H; y++) for (int x = 0; x < RB; x++) printf(" %d", dst[y][x]);
    printf("\n");
    memset(dst, 0, sizeof(dst));
    e = vImageUnpremultiplyData_RGBA8888(&sb, &db, kvImageNoFlags);
    printf("F176 X vimg.unpremul ret=%ld", (long)e);
    for (int y = 0; y < H; y++) for (int x = 0; x < RB; x++) printf(" %d", dst[y][x]);
    printf("\n");

    enum { SW = 8, SH = 8, DW = 5, DH = 5 };
    static uint8_t s8[SH][SW * 4], d8[DH][DW * 4];
    for (int y = 0; y < SH; y++)
        for (int x = 0; x < SW; x++)
            for (int c = 0; c < 4; c++)
                s8[y][x * 4 + c] = (uint8_t)(x * 24 + y * 8 + c * 40);
    vImage_Buffer sb8 = { s8, SH, SW, SW * 4 }, db8 = { d8, DH, DW, DW * 4 };
    e = vImageScale_ARGB8888(&sb8, &db8, NULL, kvImageHighQualityResampling);
    printf("F176 S vimg.scaledown ret=%ld", (long)e);
    for (int y = 0; y < DH; y++) for (int x = 0; x < DW * 4; x++) printf(" %d", d8[y][x]);
    printf("\n");

    enum { UW = 5, UH = 5, VW = 8, VH = 8 };
    static uint8_t u5[UH][UW * 4], v8[VH][VW * 4];
    for (int y = 0; y < UH; y++)
        for (int x = 0; x < UW; x++)
            for (int c = 0; c < 4; c++)
                u5[y][x * 4 + c] = (uint8_t)(200 - x * 30 + y * 7 - c * 20);
    vImage_Buffer ub = { u5, UH, UW, UW * 4 }, vb = { v8, VH, VW, VW * 4 };
    e = vImageScale_ARGB8888(&ub, &vb, NULL, kvImageHighQualityResampling);
    printf("F176 S vimg.scaleup ret=%ld", (long)e);
    for (int y = 0; y < VH; y++) for (int x = 0; x < VW * 4; x++) printf(" %d", v8[y][x]);
    printf("\n");
}

/* ---- cblas --------------------------------------------------------- */

static void cblas_tests(void) {
    float A[3 * 4] = {1, 2, 3, 4, -1, 0.5f, 2.5f, -2, 3, -4, 1, 0};
    float B[4 * 2] = {0.5f, -1, 2, 1.5f, -0.25f, 3, 4, -2};
    float C[3 * 2] = {1, 1, 1, 1, 1, 1};
    cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans, 3, 2, 4, 1.5f, A, 4, B, 2, 0.25f, C, 2);
    printf("F176 T cblas.sgemm.rnnt");
    for (int i = 0; i < 6; i++) printf(" %.9g", C[i]);
    printf("\n");

    double D[4 * 3] = {1, -2, 3, 0.5, 2, -1, 4, 1.5, -2.5, 3, 0, 1};
    double E[4 * 2] = {1, 2, -1, 0.5, 2.5, 3, 0.25, -2};
    double G[3 * 2] = {0.5, -0.5, 1, 1, -1, 2};
    cblas_dgemm(CblasColMajor, CblasTrans, CblasNoTrans, 3, 2, 4, -1.25, D, 4, E, 4, 0.5, G, 3);
    printf("F176 T cblas.dgemm.ctnt");
    for (int i = 0; i < 6; i++) printf(" %.9g", G[i]);
    printf("\n");
}

/* ---- CVDisplayLink ------------------------------------------------- */

static int dl_count;
static uint64_t dl_last_host;
static int dl_monotonic = 1;
static int dl_stamps_ok = 1;
static CVReturn dl_cb(CVDisplayLinkRef dl, const CVTimeStamp *now, const CVTimeStamp *out,
                      CVOptionFlags flags, CVOptionFlags *flagsOut, void *ud) {
    (void)dl; (void)flags; (void)flagsOut; (void)ud;
    dl_count++;
    if (!now || !out) { dl_stamps_ok = 0; return kCVReturnSuccess; }
    if (now->hostTime && dl_last_host && now->hostTime < dl_last_host) dl_monotonic = 0;
    if (now->hostTime) dl_last_host = now->hostTime;
    return kCVReturnSuccess;
}

static void displaylink(int guest_only) {
    CVDisplayLinkRef dl = NULL;
    CVReturn r = CVDisplayLinkCreateWithActiveCGDisplays(&dl);
    if (!guest_only) printf("F176 X dl.create ret=%d\n", r);
    if (r != kCVReturnSuccess || !dl) {
        if (guest_only) printf("F176 X dl.guest create_ok=0\n");
        return;
    }
    CVDisplayLinkSetOutputCallback(dl, dl_cb, NULL);
    CVReturn sr = CVDisplayLinkStart(dl);
    Boolean running = CVDisplayLinkIsRunning(dl);
    usleep(300000);
    CVDisplayLinkStop(dl);
    Boolean stopped = CVDisplayLinkIsRunning(dl);
    double period = CVDisplayLinkGetActualOutputVideoRefreshPeriod(dl);
    CVTime nominal = CVDisplayLinkGetNominalOutputVideoRefreshPeriod(dl);
    CVDisplayLinkRelease(dl);
    if (!guest_only) {
        printf("F176 X dl.start ret=%d running=%d stopped=%d\n", sr, running, stopped);
        printf("F176 T dl.period actual=%.9g nominal=%g/%d\n", period,
               nominal.timeValue ? (double)nominal.timeValue : 0.0, nominal.timeScale);
        printf("F176 X dl.guest only=0\n");
    } else {
        printf("F176 X dl.guest create_ok=1 start=%d running=%d stopped=%d\n",
               sr, running, stopped);
        printf("F176 X dl.guest callbacks_in_300ms range=%d count=%d\n",
               dl_count >= 10 && dl_count <= 30, dl_count);
        printf("F176 X dl.guest stamps_ok=%d monotonic=%d\n", dl_stamps_ok, dl_monotonic);
        printf("F176 X dl.result %s\n", (dl_count >= 10 && dl_count <= 30 && dl_stamps_ok && dl_monotonic) ? "PASS" : "FAIL");
    }
}

int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc > 1 && strcmp(argv[1], "dl") == 0) {
        displaylink(1);
        return 0;
    }
    printf("F176 X probe.start\n");
    pb_bgra();
    pb_planar();
    pb_malloc();
    pb_withbytes();
    pb_withios();
    pb_errors();
    vdsp();
    vimage();
    cblas_tests();
    printf("F176 X probe.end\n");
    return 0;
}
