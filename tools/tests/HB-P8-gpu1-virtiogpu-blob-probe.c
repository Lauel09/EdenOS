/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * HB-P8-gpu1-virtiogpu-blob-probe.c
 * In-guest verification probe for P8-GPU-1:
 *   1. VirtIO-GPU feature & capset negotiation + refresh suppression selector
 *   2. Dynamic 2x Retina 2560x1600 scanout modeset and restore to 1280x800
 *   3. Blob resource (16 KiB aligned) + fence tracking + fCursorQ 100-cycle lifecycle
 *   4. Cross-process IOSurface <-> VirtIO blob metadata & pixel roundtrip (100 cycles, 0 leaks)
 */

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOSurface/IOSurfaceRef.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "VirtIOGPUProtocol.h"

static int g_fails = 0;

static void check_fail(const char *tag, const char *msg) {
    fprintf(stderr, "FAIL [%s]: %s\n", tag, msg);
    g_fails++;
}

static uint32_t expected_pixel(uint32_t cycle, uint32_t x, uint32_t y) {
    return 0xFF000000u | ((cycle & 0xFFu) << 16) | ((y & 0xFFu) << 8) | (x & 0xFFu);
}

static int run_child(int argc, char **argv) {
    if (argc < 8) {
        fprintf(stderr, "CHILD FAIL: insufficient args\n");
        return 2;
    }
    IOSurfaceID sid = (IOSurfaceID)strtoul(argv[2], NULL, 0);
    uint32_t cycle = (uint32_t)strtoul(argv[3], NULL, 0);
    uint32_t exp_res = (uint32_t)strtoul(argv[4], NULL, 0);
    uint64_t exp_blob = strtoull(argv[5], NULL, 0);
    uint64_t exp_shm = strtoull(argv[6], NULL, 0);
    uint64_t exp_fence = strtoull(argv[7], NULL, 0);
    uint64_t new_fence = exp_fence + 777ULL;

    IOSurfaceRef surf = IOSurfaceLookup(sid);
    if (!surf) {
        fprintf(stderr, "CHILD FAIL: IOSurfaceLookup(%u) returned NULL\n", sid);
        return 3;
    }

    size_t w = IOSurfaceGetWidth(surf);
    size_t h = IOSurfaceGetHeight(surf);
    size_t bpr = IOSurfaceGetBytesPerRow(surf);
    if (w != 256 || h != 256 || bpr < 256 * 4) {
        fprintf(stderr, "CHILD FAIL: dims %zux%zu bpr=%zu\n", w, h, bpr);
        CFRelease(surf);
        return 4;
    }

    kern_return_t kr = IOSurfaceLock(surf, kIOSurfaceLockReadOnly, NULL);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "CHILD FAIL: IOSurfaceLock kr=0x%x\n", kr);
        CFRelease(surf);
        return 5;
    }
    const uint8_t *base = (const uint8_t *)IOSurfaceGetBaseAddress(surf);
    if (!base) {
        fprintf(stderr, "CHILD FAIL: NULL base address\n");
        IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);
        CFRelease(surf);
        return 6;
    }

    /* Verify bit-exact pixel pattern at sample coordinates across the surface */
    const uint32_t coords[][2] = {
        {0, 0}, {1, 0}, {127, 63}, {128, 128}, {200, 199}, {255, 255}
    };
    for (size_t i = 0; i < sizeof(coords) / sizeof(coords[0]); i++) {
        uint32_t x = coords[i][0], y = coords[i][1];
        const uint32_t *row = (const uint32_t *)(base + (size_t)y * bpr);
        uint32_t got = row[x];
        uint32_t exp = expected_pixel(cycle, x, y);
        if (got != exp) {
            fprintf(stderr, "CHILD FAIL: pixel(%u,%u) got=0x%08x exp=0x%08x\n", x, y, got, exp);
            IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);
            CFRelease(surf);
            return 7;
        }
    }
    IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);

    IOSurfaceVirtIOBlobInfo info;
    memset(&info, 0, sizeof(info));
    kr = IOSurfaceGetVirtIOBlobInfo(surf, &info);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "CHILD FAIL: IOSurfaceGetVirtIOBlobInfo kr=0x%x\n", kr);
        CFRelease(surf);
        return 8;
    }
    if (info.virtio_res_id != exp_res ||
        info.blob_id != exp_blob ||
        info.host_shm_offset != exp_shm ||
        info.last_fence_seq != exp_fence) {
        fprintf(stderr,
                "CHILD FAIL: metadata mismatch res=%u/%u blob=%llu/%llu shm=0x%llx/0x%llx fence=%llu/%llu\n",
                info.virtio_res_id, exp_res,
                (unsigned long long)info.blob_id, (unsigned long long)exp_blob,
                (unsigned long long)info.host_shm_offset, (unsigned long long)exp_shm,
                (unsigned long long)info.last_fence_seq, (unsigned long long)exp_fence);
        CFRelease(surf);
        return 9;
    }

    kr = IOSurfaceSetVirtIOFenceSeq(surf, new_fence);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "CHILD FAIL: IOSurfaceSetVirtIOFenceSeq kr=0x%x\n", kr);
        CFRelease(surf);
        return 10;
    }

    CFRelease(surf);
    return 0;
}

static IOSurfaceRef create_test_surface(uint32_t w, uint32_t h) {
    int32_t iw = (int32_t)w;
    int32_t ih = (int32_t)h;
    int32_t bpe = 4;
    int32_t bpr = (int32_t)(w * 4);
    int32_t pixfmt = 0x42475241; /* 'BGRA' */

    CFNumberRef nW = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &iw);
    CFNumberRef nH = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &ih);
    CFNumberRef nBPE = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpe);
    CFNumberRef nBPR = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpr);
    CFNumberRef nFmt = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pixfmt);

    const void *keys[] = {
        kIOSurfaceWidth,
        kIOSurfaceHeight,
        kIOSurfaceBytesPerElement,
        kIOSurfaceBytesPerRow,
        kIOSurfacePixelFormat,
        kIOSurfaceIsGlobal,
    };
    const void *vals[] = {
        nW, nH, nBPE, nBPR, nFmt, kCFBooleanTrue
    };

    CFDictionaryRef props = CFDictionaryCreate(
        kCFAllocatorDefault, keys, vals, 6,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    IOSurfaceRef surf = IOSurfaceCreate(props);

    CFRelease(props);
    CFRelease(nW);
    CFRelease(nH);
    CFRelease(nBPE);
    CFRelease(nBPR);
    CFRelease(nFmt);
    return surf;
}

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "--child") == 0) {
        return run_child(argc, argv);
    }

    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stderr, NULL, _IOLBF, 0);

    io_service_t svc = IOServiceGetMatchingService(
        kIOMasterPortDefault, IOServiceMatching("IOVirtIOGPU"));
    if (!svc) {
        check_fail("INIT", "IOVirtIOGPU service not found");
        printf("HB-P8-GPU1-PROBE: FAIL FAILS=%d\n", g_fails);
        return 1;
    }

    io_connect_t conn = 0;
    /* type=2 opens IOVirtIOGPUUserClient on the IOFramebuffer subclass */
    kern_return_t kr = IOServiceOpen(svc, mach_task_self(), 2, &conn);
    IOObjectRelease(svc);
    if (kr != KERN_SUCCESS || !conn) {
        check_fail("INIT", "IOServiceOpen(IOVirtIOGPU, type=2) failed");
        printf("HB-P8-GPU1-PROBE: FAIL FAILS=%d\n", g_fails);
        return 1;
    }

    /* Also verify IOVirtIOGPUAccelerator (IOVirtIOGPUAccelUserClient) opens cleanly */
    io_service_t accel_svc = IOServiceGetMatchingService(
        kIOMasterPortDefault, IOServiceMatching("IOVirtIOGPUAccelerator"));
    if (accel_svc) {
        io_connect_t aconn = 0;
        if (IOServiceOpen(accel_svc, mach_task_self(), 0, &aconn) == KERN_SUCCESS && aconn) {
            uint64_t af_out[6] = {0};
            uint32_t af_cnt = 6;
            if (IOConnectCallScalarMethod(aconn, kVirtIOGPUSelectorGetFeatures,
                                          NULL, 0, af_out, &af_cnt) != KERN_SUCCESS || af_out[5] < 2) {
                check_fail("CHECK1", "IOVirtIOGPUAccelUserClient GetFeatures failed");
            }
            IOServiceClose(aconn);
        } else {
            check_fail("CHECK1", "IOServiceOpen(IOVirtIOGPUAccelerator) failed");
        }
        IOObjectRelease(accel_svc);
    }

    /* ================================================================
     * Check 1: Feature & Capset Negotiation + Refresh Suppression
     * ================================================================ */
    uint64_t feat_out[6] = {0};
    uint32_t feat_cnt = 6;
    kr = IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorGetFeatures,
                                   NULL, 0, feat_out, &feat_cnt);
    if (kr != KERN_SUCCESS || feat_cnt < 6) {
        check_fail("CHECK1", "GetFeatures failed");
    }
    uint64_t negotiated = feat_out[0];
    uint64_t offered = feat_out[1];
    uint64_t shm_size = feat_out[2];
    uint64_t completed_fence0 = feat_out[3];
    uint64_t base_active_res = feat_out[4];
    uint64_t abi_ver = feat_out[5];

    if (abi_ver < kVirtIOGPUProtocolVersion) {
        check_fail("CHECK1", "abi_ver < 2");
    }

    uint64_t accel_out[4] = {0};
    uint32_t accel_cnt = 4;
    kr = IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorAccelInfo,
                                   NULL, 0, accel_out, &accel_cnt);
    if (kr != KERN_SUCCESS || accel_cnt < 4) {
        check_fail("CHECK1", "AccelInfo failed");
    }
    uint64_t virgl3d = accel_out[0];
    uint64_t num_capsets = accel_out[1];
    uint64_t vram_bytes = accel_out[2];
    uint64_t scanouts = accel_out[3];

    if (num_capsets > 0) {
        uint64_t c_in[1] = {0};
        uint64_t c_out[3] = {0};
        uint32_t c_cnt = 3;
        kr = IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorGetCapsetInfo,
                                       c_in, 1, c_out, &c_cnt);
        if (kr != KERN_SUCCESS) {
            check_fail("CHECK1", "GetCapsetInfo(0) failed with num_capsets > 0");
        } else {
            uint64_t gc_in[2] = { c_out[0], c_out[1] };
            uint8_t cap_buf[512];
            size_t cap_sz = sizeof(cap_buf);
            kr = IOConnectCallMethod(conn, kVirtIOGPUSelectorGetCapset,
                                     gc_in, 2, NULL, 0, NULL, NULL,
                                     cap_buf, &cap_sz);
            if (kr != KERN_SUCCESS) {
                check_fail("CHECK1", "GetCapset(0) failed");
            }
        }
    } else {
        /* 2D-only host: GetCapset must cleanly return kIOReturnUnsupported */
        uint64_t gc_in[2] = { VIRTIO_GPU_CAPSET_VENUS, 0 };
        uint8_t cap_buf[64];
        size_t cap_sz = sizeof(cap_buf);
        kr = IOConnectCallMethod(conn, kVirtIOGPUSelectorGetCapset,
                                 gc_in, 2, NULL, 0, NULL, NULL,
                                 cap_buf, &cap_sz);
        if (kr != kIOReturnUnsupported) {
            check_fail("CHECK1", "2D-only GetCapset did not return kIOReturnUnsupported");
        }
    }

    /* Exercise compositor refresh-timer suppression selector */
    uint64_t sup_in[1] = {1}, sup_out[1] = {99};
    uint32_t sup_cnt = 1;
    kr = IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorSetRefreshSuppression,
                                   sup_in, 1, sup_out, &sup_cnt);
    if (kr != KERN_SUCCESS) {
        check_fail("CHECK1", "SetRefreshSuppression(1) failed");
    }
    sup_in[0] = 0; sup_cnt = 1;
    kr = IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorSetRefreshSuppression,
                                   sup_in, 1, sup_out, &sup_cnt);
    if (kr != KERN_SUCCESS || sup_out[0] != 1) {
        check_fail("CHECK1", "SetRefreshSuppression(0) restore failed");
    }

    printf("CHECK1_FEATURES=%s negotiated=0x%llx offered=0x%llx shm_size=%llu "
           "virgl=%llu capsets=%llu vram=%llu scanouts=%llu fence0=%llu abi=%llu\n",
           g_fails == 0 ? "PASS" : "FAIL",
           (unsigned long long)negotiated, (unsigned long long)offered,
           (unsigned long long)shm_size, (unsigned long long)virgl3d,
           (unsigned long long)num_capsets, (unsigned long long)vram_bytes,
           (unsigned long long)scanouts, (unsigned long long)completed_fence0,
           (unsigned long long)abi_ver);

    /* ================================================================
     * Check 2: Dynamic 2x Retina 2560x1600 Scanout Modeset & Restore
     * ================================================================ */
    int fails_before_c2 = g_fails;
    uint64_t disp_out[7] = {0};
    uint32_t disp_cnt = 7;
    kr = IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorGetDisplayInfo,
                                   NULL, 0, disp_out, &disp_cnt);
    if (kr != KERN_SUCCESS || disp_cnt < 4) {
        check_fail("CHECK2", "initial GetDisplayInfo failed");
    }

    /* Modeset to 2560x1600 (16.38 MB backing buffer) */
    uint64_t mode_in[2] = { 2560, 1600 };
    uint64_t mode_out[3] = { 0, 0, 0 };
    uint32_t mode_cnt = 3;
    kr = IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorSetMode,
                                   mode_in, 2, mode_out, &mode_cnt);
    if (kr != KERN_SUCCESS || mode_out[0] != 2560 || mode_out[1] != 1600 || mode_out[2] != 2560 * 4) {
        fprintf(stderr, "FAIL [CHECK2]: SetMode(2560x1600) kr=0x%x out=%llux%llu stride=%llu\n",
                kr, (unsigned long long)mode_out[0], (unsigned long long)mode_out[1],
                (unsigned long long)mode_out[2]);
        g_fails++;
    } else {
        uint64_t fl_in[4] = { 0, 0, 2560, 1600 };
        kr = IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorFlush, fl_in, 4, NULL, NULL);
        if (kr != KERN_SUCCESS) {
            check_fail("CHECK2", "Flush(2560x1600) failed");
        }
        disp_cnt = 7;
        kr = IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorGetDisplayInfo,
                                       NULL, 0, disp_out, &disp_cnt);
        if (kr != KERN_SUCCESS || disp_out[0] != 2560 || disp_out[1] != 1600 || disp_out[2] != 2560 * 4) {
            check_fail("CHECK2", "GetDisplayInfo after 2560x1600 mismatch");
        }
    }

    /* Restore to 1280x800 */
    mode_in[0] = 1280; mode_in[1] = 800; mode_cnt = 3;
    kr = IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorSetMode,
                                   mode_in, 2, mode_out, &mode_cnt);
    if (kr != KERN_SUCCESS || mode_out[0] != 1280 || mode_out[1] != 800 || mode_out[2] != 1280 * 4) {
        fprintf(stderr, "FAIL [CHECK2]: SetMode(1280x800) restore kr=0x%x out=%llux%llu stride=%llu\n",
                kr, (unsigned long long)mode_out[0], (unsigned long long)mode_out[1],
                (unsigned long long)mode_out[2]);
        g_fails++;
    } else {
        uint64_t fl_in[4] = { 0, 0, 1280, 800 };
        (void)IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorFlush, fl_in, 4, NULL, NULL);
    }

    printf("CHECK2_MODESET_2X=%s retina=2560x1600 stride=10240 restored=1280x800\n",
           g_fails == fails_before_c2 ? "PASS" : "FAIL");

    /* ================================================================
     * Check 3: Blob Resource + Fence + Hardware Cursor (100 cycles)
     * ================================================================ */
    int fails_before_c3 = g_fails;
    int blob_supported = (negotiated & VIRTIO_GPU_F_RESOURCE_BLOB) != 0;
    uint32_t blob_cycles_ok = 0;
    uint64_t last_completed_fence = 0;

    if (blob_supported) {
        for (uint32_t i = 0; i < 100; i++) {
            uint64_t cb_in[4] = {
                VIRTIO_GPU_BLOB_MEM_GUEST,
                VIRTIO_GPU_BLOB_FLAG_USE_MAPPABLE,
                0x1000ULL + i,
                16384ULL
            };
            uint64_t cb_out[2] = {0, 0};
            uint32_t cb_cnt = 2;
            kr = IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorCreateBlob,
                                           cb_in, 4, cb_out, &cb_cnt);
            if (kr != KERN_SUCCESS || cb_out[0] == 0 || cb_out[1] < 16384 || (cb_out[1] % 16384) != 0) {
                fprintf(stderr, "FAIL [CHECK3]: CreateBlob cycle=%u kr=0x%x res=%llu sz=%llu\n",
                        i, kr, (unsigned long long)cb_out[0], (unsigned long long)cb_out[1]);
                g_fails++;
                break;
            }
            uint64_t res_id = cb_out[0];

            /* WaitFence(0) checks completed fence monotonic progress */
            uint64_t wf_in[2] = { 0, 500 };
            uint64_t wf_out[1] = { 0 };
            uint32_t wf_cnt = 1;
            kr = IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorWaitFence,
                                           wf_in, 2, wf_out, &wf_cnt);
            if (kr != KERN_SUCCESS || wf_out[0] == 0) {
                fprintf(stderr, "FAIL [CHECK3]: WaitFence cycle=%u kr=0x%x completed=%llu\n",
                        i, kr, (unsigned long long)wf_out[0]);
                g_fails++;
                break;
            }
            last_completed_fence = wf_out[0];

            if (i == 0 && !virgl3d) {
                /* On 2D+blob host without 3D contexts, AttachResource must cleanly return ENOTSUP */
                uint64_t ar_in[2] = { 1, res_id };
                kr = IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorAttachResource,
                                               ar_in, 2, NULL, NULL);
                if (kr != kIOReturnUnsupported) {
                    fprintf(stderr, "FAIL [CHECK3]: AttachResource without virgl kr=0x%x\n", kr);
                    g_fails++;
                }
            }

            uint64_t dr_in[1] = { res_id };
            kr = IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorDestroyResource,
                                           dr_in, 1, NULL, NULL);
            if (kr != KERN_SUCCESS) {
                fprintf(stderr, "FAIL [CHECK3]: DestroyResource cycle=%u kr=0x%x\n", i, kr);
                g_fails++;
                break;
            }
            blob_cycles_ok++;
        }

        /* Verify 0 leaked VirtIO resources */
        feat_cnt = 6;
        kr = IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorGetFeatures,
                                       NULL, 0, feat_out, &feat_cnt);
        if (kr != KERN_SUCCESS || feat_out[4] != base_active_res) {
            fprintf(stderr, "FAIL [CHECK3]: VirtIO resource leak active=%llu base=%llu\n",
                    (unsigned long long)feat_out[4], (unsigned long long)base_active_res);
            g_fails++;
        }
    } else {
        /* 2D-only host fallback: CreateBlob must cleanly return kIOReturnUnsupported */
        uint64_t cb_in[4] = { VIRTIO_GPU_BLOB_MEM_GUEST, 0, 1, 16384 };
        uint64_t cb_out[2] = {0, 0};
        uint32_t cb_cnt = 2;
        kr = IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorCreateBlob,
                                       cb_in, 4, cb_out, &cb_cnt);
        if (kr != kIOReturnUnsupported) {
            fprintf(stderr, "FAIL [CHECK3]: 2D-only CreateBlob expected ENOTSUP, got 0x%x\n", kr);
            g_fails++;
        }
        uint64_t wf_in[2] = { 0, 500 };
        uint64_t wf_out[1] = { 0 };
        uint32_t wf_cnt = 1;
        kr = IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorWaitFence,
                                       wf_in, 2, wf_out, &wf_cnt);
        if (kr != KERN_SUCCESS || wf_out[0] == 0) {
            fprintf(stderr, "FAIL [CHECK3]: 2D-only WaitFence failed kr=0x%x fence=%llu\n",
                    kr, (unsigned long long)wf_out[0]);
            g_fails++;
        }
        last_completed_fence = wf_out[0];
    }

    /* Hardware cursor 100-cycle soak on fCursorQ */
    uint32_t cursor_cycles_ok = 0;
    for (uint32_t i = 0; i < 100; i++) {
        uint64_t uc_in[5] = { 100 + i, 100 + i, 4, 4, 1 };
        kr = IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorUpdateCursor,
                                       uc_in, 5, NULL, NULL);
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "FAIL [CHECK3]: UpdateCursor cycle=%u kr=0x%x\n", i, kr);
            g_fails++;
            break;
        }
        uint64_t mc_in[2] = { 120 + i, 120 + i };
        kr = IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorMoveCursor,
                                       mc_in, 2, NULL, NULL);
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "FAIL [CHECK3]: MoveCursor cycle=%u kr=0x%x\n", i, kr);
            g_fails++;
            break;
        }
        cursor_cycles_ok++;
    }
    /* Hide cursor cleanly */
    uint64_t uc_hide[5] = { 0, 0, 0, 0, 0 };
    (void)IOConnectCallScalarMethod(conn, kVirtIOGPUSelectorUpdateCursor,
                                    uc_hide, 5, NULL, NULL);

    printf("CHECK3_BLOB_FENCE_CURSOR=%s blob_supported=%d blob_cycles=%u/100 "
           "cursor_cycles=%u/100 completed_fence=%llu leaked_res=%llu\n",
           g_fails == fails_before_c3 ? "PASS" : "FAIL",
           blob_supported, blob_cycles_ok, cursor_cycles_ok,
           (unsigned long long)last_completed_fence,
           (unsigned long long)(feat_out[4] - base_active_res));

    IOServiceClose(conn);

    /* ================================================================
     * Check 4: Cross-Process IOSurface <-> VirtIO Blob Metadata Roundtrip
     * ================================================================ */
    int fails_before_c4 = g_fails;
    uint64_t live0 = 0, created0 = 0, destroyed0 = 0;
    kr = IOSurfaceGetKernelStats(&live0, &created0, &destroyed0);
    if (kr != KERN_SUCCESS) {
        check_fail("CHECK4", "baseline IOSurfaceGetKernelStats failed");
    }

    uint32_t xproc_ok = 0;
    uint32_t surf_cycles_ok = 0;
    for (uint32_t cycle = 0; cycle < 100; cycle++) {
        IOSurfaceRef surf = create_test_surface(256, 256);
        if (!surf) {
            fprintf(stderr, "FAIL [CHECK4]: IOSurfaceCreate failed at cycle %u\n", cycle);
            g_fails++;
            break;
        }
        IOSurfaceID sid = IOSurfaceGetID(surf);

        /* Write deterministic pixels */
        if (IOSurfaceLock(surf, 0, NULL) != KERN_SUCCESS) {
            fprintf(stderr, "FAIL [CHECK4]: IOSurfaceLock failed at cycle %u\n", cycle);
            CFRelease(surf);
            g_fails++;
            break;
        }
        uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
        size_t bpr = IOSurfaceGetBytesPerRow(surf);
        const uint32_t coords[][2] = {
            {0, 0}, {1, 0}, {127, 63}, {128, 128}, {200, 199}, {255, 255}
        };
        for (size_t i = 0; i < sizeof(coords) / sizeof(coords[0]); i++) {
            uint32_t x = coords[i][0], y = coords[i][1];
            uint32_t *row = (uint32_t *)(base + (size_t)y * bpr);
            row[x] = expected_pixel(cycle, x, y);
        }
        IOSurfaceUnlock(surf, 0, NULL);

        /* Attach VirtIO blob metadata */
        IOSurfaceVirtIOBlobInfo info;
        info.virtio_res_id = 500u + cycle;
        info.flags = 1u;
        info.blob_id = 0xCAFE0000ULL + cycle;
        info.host_shm_offset = 0x10000ULL * (uint64_t)(cycle + 1);
        info.last_fence_seq = 1000ULL + cycle;
        kr = IOSurfaceSetVirtIOBlobInfo(surf, &info);
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "FAIL [CHECK4]: IOSurfaceSetVirtIOBlobInfo cycle=%u kr=0x%x\n", cycle, kr);
            CFRelease(surf);
            g_fails++;
            break;
        }

        /* Verify local query matches */
        if (IOSurfaceGetVirtIOResourceID(surf) != info.virtio_res_id ||
            IOSurfaceGetVirtIOBlobID(surf) != info.blob_id ||
            IOSurfaceGetVirtIOHostShmOffset(surf) != info.host_shm_offset ||
            IOSurfaceGetVirtIOFenceSeq(surf) != info.last_fence_seq) {
            fprintf(stderr, "FAIL [CHECK4]: local metadata getter mismatch cycle=%u\n", cycle);
            CFRelease(surf);
            g_fails++;
            break;
        }

        /* Cross-process fork+exec roundtrip on representative cycles */
        if (cycle == 0 || cycle == 1 || cycle == 2 || cycle == 49 || cycle == 99) {
            pid_t pid = fork();
            if (pid < 0) {
                check_fail("CHECK4", "fork() failed");
                CFRelease(surf);
                break;
            }
            if (pid == 0) {
                char a_sid[32], a_cyc[32], a_res[32], a_blob[32], a_shm[32], a_fen[32];
                snprintf(a_sid, sizeof(a_sid), "%u", (unsigned)sid);
                snprintf(a_cyc, sizeof(a_cyc), "%u", (unsigned)cycle);
                snprintf(a_res, sizeof(a_res), "%u", (unsigned)info.virtio_res_id);
                snprintf(a_blob, sizeof(a_blob), "%llu", (unsigned long long)info.blob_id);
                snprintf(a_shm, sizeof(a_shm), "%llu", (unsigned long long)info.host_shm_offset);
                snprintf(a_fen, sizeof(a_fen), "%llu", (unsigned long long)info.last_fence_seq);
                execl(argv[0], argv[0], "--child",
                      a_sid, a_cyc, a_res, a_blob, a_shm, a_fen, (char *)NULL);
                _exit(127);
            }
            int st = 0;
            if (waitpid(pid, &st, 0) < 0 || !WIFEXITED(st) || WEXITSTATUS(st) != 0) {
                fprintf(stderr, "FAIL [CHECK4]: child failed cycle=%u status=0x%x\n", cycle, st);
                CFRelease(surf);
                g_fails++;
                break;
            }
            uint64_t updated_fence = IOSurfaceGetVirtIOFenceSeq(surf);
            if (updated_fence != info.last_fence_seq + 777ULL) {
                fprintf(stderr, "FAIL [CHECK4]: cross-process fence update mismatch got=%llu exp=%llu\n",
                        (unsigned long long)updated_fence,
                        (unsigned long long)(info.last_fence_seq + 777ULL));
                CFRelease(surf);
                g_fails++;
                break;
            }
            xproc_ok++;
        }

        CFRelease(surf);
        /* Verify kernel actually destroyed our surface immediately (0 leaks) */
        IOSurfaceRef stale = IOSurfaceLookup(sid);
        if (stale != NULL) {
            fprintf(stderr, "FAIL [CHECK4]: surface sid=%u still alive after CFRelease (cycle=%u)\n",
                    (unsigned)sid, cycle);
            CFRelease(stale);
            g_fails++;
            break;
        }
        surf_cycles_ok++;
    }

    uint64_t live1 = 0, created1 = 0, destroyed1 = 0;
    kr = IOSurfaceGetKernelStats(&live1, &created1, &destroyed1);
    if (kr != KERN_SUCCESS) {
        check_fail("CHECK4", "post-soak IOSurfaceGetKernelStats failed");
    }
    uint64_t created_delta = created1 - created0;
    uint64_t destroyed_delta = destroyed1 - destroyed0;
    if (created_delta < 100 || destroyed_delta < 100) {
        fprintf(stderr, "FAIL [CHECK4]: IOSurface kernel destroy count too low created=%llu destroyed=%llu\n",
                (unsigned long long)created_delta, (unsigned long long)destroyed_delta);
        g_fails++;
    }

    printf("CHECK4_IOSURFACE_BRIDGE=%s cycles=%u/100 xproc=%u/5 "
           "live0=%llu live1=%llu created_delta=%llu destroyed_delta=%llu\n",
           g_fails == fails_before_c4 ? "PASS" : "FAIL",
           surf_cycles_ok, xproc_ok,
           (unsigned long long)live0, (unsigned long long)live1,
           (unsigned long long)created_delta,
           (unsigned long long)destroyed_delta);

    printf("HB-P8-GPU1-PROBE: %s FAILS=%d\n", g_fails == 0 ? "PASS" : "FAIL", g_fails);
    return g_fails == 0 ? 0 : 1;
}
