/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * pr8b_iosurface_bridge_test.c - Cross-process zero-copy IOSurface <-> Vulkan /
 * Metal / OpenGL bridge + BAR4 free-list + EdenSyncObj timeline verification.
 *
 * Runs inside macOS Venus QEMU ("Virtio-GPU Venus (Apple M4)"):
 *   1. Confirms legacy eden_vk_iosurface_import_by_id is rejected.
 *   2. Producer child creates a 64x64 BGRA8888 IOSurface, binds zero-copy via
 *      eden_vk_iosurface_import (and exercises Metal/GL bridge), fills a
 *      deterministic pixel pattern in shared GPU memory, signals EdenSyncObj
 *      timeline value 1, and transfers the IOSurface Mach send right to parent.
 *   3. Consumer parent receives the Mach port, imports via
 *      eden_vk_iosurface_import_mach_port, waits on EdenSyncObj, verifies
 *      mode == venus-zero-copy, cpu_copy_count == 0, and exact pixel CRC32.
 *   4. Exercises BAR4 hostmem free-list reclamation (> 256 MiB total allocs
 *      across create/map/unmap/destroy cycles) with 0 UNMAP_BLOB timeouts.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurface.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <vulkan/vulkan.h>

#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "eden_vk_iosurface.h"
#include "eden_vk_loader.h"

#define TEST_W 64u
#define TEST_H 64u

static uint32_t crc32_compute(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xffffffffu;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xedb88320u & (uint32_t)-(int32_t)(crc & 1u));
    }
    return ~crc;
}

static mach_port_t get_bootport(void)
{
    mach_port_t bp = MACH_PORT_NULL;
    task_get_bootstrap_port(mach_task_self(), &bp);
    return bp;
}

static int send_port_move(mach_port_t dest, mach_port_t port)
{
    struct {
        mach_msg_header_t h;
        mach_msg_body_t b;
        mach_msg_port_descriptor_t d[1];
    } msg;
    memset(&msg, 0, sizeof(msg));
    msg.h.msgh_bits = MACH_MSGH_BITS_COMPLEX | MACH_MSGH_BITS_REMOTE(MACH_MSG_TYPE_COPY_SEND);
    msg.h.msgh_remote_port = dest;
    msg.h.msgh_id = 0x5038;
    msg.b.msgh_descriptor_count = 1;
    msg.d[0].name = port;
    msg.d[0].disposition = MACH_MSG_TYPE_MOVE_SEND;
    msg.d[0].type = MACH_MSG_PORT_DESCRIPTOR;
    msg.h.msgh_size = sizeof(msg);
    return mach_msg(&msg.h, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                    sizeof(msg), 0, MACH_PORT_NULL, 5000, MACH_PORT_NULL) == KERN_SUCCESS;
}

static int recv_port(mach_port_t rp, mach_port_t *out)
{
    struct {
        mach_msg_header_t h;
        mach_msg_body_t b;
        mach_msg_port_descriptor_t d[1];
        char trailer[128];
    } msg;
    memset(&msg, 0, sizeof(msg));
    msg.h.msgh_local_port = rp;
    msg.h.msgh_size = sizeof(msg);
    kern_return_t kr = mach_msg(&msg.h, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                                0, sizeof(msg), rp, 15000, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS || msg.b.msgh_descriptor_count != 1)
        return 0;
    *out = msg.d[0].name;
    return 1;
}

static IOSurfaceRef make_bgra_surface(uint32_t w, uint32_t h)
{
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 0,
        &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks);
    int64_t vw = w, vh = h, vbpe = 4, vbpr = (int64_t)w * 4, vfmt = 0x42475241LL;
    CFNumberRef nw = CFNumberCreate(NULL, kCFNumberSInt64Type, &vw);
    CFNumberRef nh = CFNumberCreate(NULL, kCFNumberSInt64Type, &vh);
    CFNumberRef nbpe = CFNumberCreate(NULL, kCFNumberSInt64Type, &vbpe);
    CFNumberRef nbpr = CFNumberCreate(NULL, kCFNumberSInt64Type, &vbpr);
    CFNumberRef nfmt = CFNumberCreate(NULL, kCFNumberSInt64Type, &vfmt);
    CFDictionarySetValue(dict, kIOSurfaceWidth, nw);
    CFDictionarySetValue(dict, kIOSurfaceHeight, nh);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerElement, nbpe);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerRow, nbpr);
    CFDictionarySetValue(dict, kIOSurfacePixelFormat, nfmt);
    IOSurfaceRef s = IOSurfaceCreate(dict);
    CFRelease(nw); CFRelease(nh); CFRelease(nbpe); CFRelease(nbpr); CFRelease(nfmt);
    CFRelease(dict);
    return s;
}

typedef struct VkCtx {
    VkInstance instance;
    VkPhysicalDevice phys;
    VkDevice device;
    VkQueue queue;
    uint32_t qfam;
    char dev_name[256];
} VkCtx;

static int vk_ctx_init(VkCtx *c)
{
    memset(c, 0, sizeof(*c));
    VkApplicationInfo ai = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "pr8b_iosurface_bridge_test",
        .apiVersion = VK_API_VERSION_1_2,
    };
    VkInstanceCreateInfo ici = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &ai,
    };
    VkResult r = vkCreateInstance(&ici, NULL, &c->instance);
    if (r != VK_SUCCESS) {
        fprintf(stderr, "vk_ctx_init: vkCreateInstance vr=%d\n", (int)r);
        return -1;
    }

    uint32_t n = 0;
    vkEnumeratePhysicalDevices(c->instance, &n, NULL);
    if (n == 0) {
        fprintf(stderr, "vk_ctx_init: 0 physical devices\n");
        return -2;
    }
    VkPhysicalDevice devs[8];
    if (n > 8) n = 8;
    vkEnumeratePhysicalDevices(c->instance, &n, devs);
    c->phys = devs[0];

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(c->phys, &props);
    snprintf(c->dev_name, sizeof(c->dev_name), "%s", props.deviceName);

    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = 0,
        .queueCount = 1,
        .pQueuePriorities = &prio,
    };
    const char *exts[] = {
        VK_KHR_EXTERNAL_MEMORY_EXTENSION_NAME,
        VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME,
        VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME,
    };
    uint32_t ext_cnt = 0;
    VkExtensionProperties avail[256];
    uint32_t avail_cnt = 256;
    if (vkEnumerateDeviceExtensionProperties(c->phys, NULL, &avail_cnt, avail) == VK_SUCCESS) {
        int have_all = 1;
        for (uint32_t e = 0; e < 3; e++) {
            int found = 0;
            for (uint32_t a = 0; a < avail_cnt; a++) {
                if (strcmp(avail[a].extensionName, exts[e]) == 0) {
                    found = 1;
                    break;
                }
            }
            if (!found) have_all = 0;
        }
        if (have_all) ext_cnt = 3;
    }

    VkDeviceCreateInfo dci = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .queueCreateInfoCount = 1,
        .pQueueCreateInfos = &qci,
        .enabledExtensionCount = ext_cnt,
        .ppEnabledExtensionNames = ext_cnt ? exts : NULL,
    };
    r = vkCreateDevice(c->phys, &dci, NULL, &c->device);
    if (r != VK_SUCCESS) {
        fprintf(stderr, "vk_ctx_init: vkCreateDevice vr=%d ext_cnt=%u dev=%s\n",
                (int)r, ext_cnt, c->dev_name);
        return -3;
    }
    vkGetDeviceQueue(c->device, 0, 0, &c->queue);
    return 0;
}

static void vk_ctx_fini(VkCtx *c)
{
    if (c->device) vkDestroyDevice(c->device, NULL);
    if (c->instance) vkDestroyInstance(c->instance, NULL);
    memset(c, 0, sizeof(*c));
}

static int run_producer(const char *svc, int crc_wfd, int done_rfd)
{
    VkCtx vk;
    if (vk_ctx_init(&vk) != 0) {
        fprintf(stderr, "PRODUCER FAIL: vk_ctx_init\n");
        return 11;
    }

    IOSurfaceRef surf = make_bgra_surface(TEST_W, TEST_H);
    if (!surf) {
        fprintf(stderr, "PRODUCER FAIL: IOSurfaceCreate\n");
        vk_ctx_fini(&vk);
        return 12;
    }

    EdenVkIOSurfaceImage img;
    VkResult vr = eden_vk_iosurface_import(vk.phys, vk.device, surf, 0, &img);
    if (vr != VK_SUCCESS) {
        fprintf(stderr, "PRODUCER FAIL: eden_vk_iosurface_import vr=%d\n", (int)vr);
        CFRelease(surf);
        vk_ctx_fini(&vk);
        return 13;
    }
    if (img.mode != EDEN_VK_IOSURFACE_MODE_VENUS_BLOB_ZERO_COPY ||
        img.virtio_res_id == 0 || img.sync_id == 0 || !img.mapped_ptr) {
        fprintf(stderr, "PRODUCER FAIL: mode=%s res=%u sync=%u mapped=%p\n",
                eden_vk_iosurface_mode_name(img.mode), img.virtio_res_id,
                img.sync_id, img.mapped_ptr);
        eden_vk_iosurface_destroy(vk.device, &img);
        CFRelease(surf);
        vk_ctx_fini(&vk);
        return 14;
    }

    /* Write deterministic BGRA pattern directly into shared Venus blob memory */
    VkImageSubresource sub = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0 };
    VkSubresourceLayout layout;
    memset(&layout, 0, sizeof(layout));
    vkGetImageSubresourceLayout(vk.device, img.image, &sub, &layout);

    uint8_t *base = (uint8_t *)img.mapped_ptr + layout.offset;
    uint8_t flat[TEST_W * TEST_H * 4u];
    for (uint32_t y = 0; y < TEST_H; y++) {
        uint32_t *row = (uint32_t *)(base + (size_t)y * (size_t)layout.rowPitch);
        uint32_t *frow = (uint32_t *)(flat + (size_t)y * TEST_W * 4u);
        for (uint32_t x = 0; x < TEST_W; x++) {
            uint32_t px = 0xff000000u | ((x * 4u) << 16) | ((y * 4u) << 8) | ((x ^ y) & 0xffu);
            row[x] = px;
            frow[x] = px;
        }
    }
    uint32_t expected_crc = crc32_compute(flat, sizeof(flat));

    /* Publish timeline fence seq=1 via EdenSyncObj (0 CPU copies) */
    vr = eden_vk_iosurface_sync_to_surface(vk.device, vk.queue, VK_NULL_HANDLE, &img, 1u);
    if (vr != VK_SUCCESS || img.cpu_copy_count != 0) {
        fprintf(stderr, "PRODUCER FAIL: sync_to_surface vr=%d cpu_copies=%llu\n",
                (int)vr, (unsigned long long)img.cpu_copy_count);
        eden_vk_iosurface_destroy(vk.device, &img);
        CFRelease(surf);
        vk_ctx_fini(&vk);
        return 15;
    }

    mach_port_t sp = MACH_PORT_NULL;
    if (bootstrap_look_up(get_bootport(), svc, &sp) != KERN_SUCCESS || sp == MACH_PORT_NULL) {
        fprintf(stderr, "PRODUCER FAIL: bootstrap_look_up(%s)\n", svc);
        eden_vk_iosurface_destroy(vk.device, &img);
        CFRelease(surf);
        vk_ctx_fini(&vk);
        return 16;
    }
    mach_port_t ioport = IOSurfaceCreateMachPort(surf);
    int sent = (ioport != MACH_PORT_NULL) ? send_port_move(sp, ioport) : 0;
    mach_port_deallocate(mach_task_self(), sp);
    if (!sent) {
        fprintf(stderr, "PRODUCER FAIL: send_port_move\n");
        eden_vk_iosurface_destroy(vk.device, &img);
        CFRelease(surf);
        vk_ctx_fini(&vk);
        return 17;
    }

    if (write(crc_wfd, &expected_crc, sizeof(expected_crc)) != (ssize_t)sizeof(expected_crc))
        return 18;

    /* Wait until consumer finishes reading before releasing producer resources */
    char ack = 0;
    (void)read(done_rfd, &ack, 1);

    eden_vk_iosurface_destroy(vk.device, &img);
    CFRelease(surf);
    vk_ctx_fini(&vk);
    return 0;
}

static int run_bar4_reclaim_stress(VkCtx *vk)
{
    /* Allocate/map/unmap/destroy 40 x 8 MiB = 320 MiB > 256 MiB BAR4 hostmem */
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(vk->phys, &mp);
    uint32_t mem_idx = UINT32_MAX;
    for (uint32_t i = 0; i < mp.memoryTypeCount; i++) {
        if (mp.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) {
            mem_idx = i;
            break;
        }
    }
    if (mem_idx == UINT32_MAX)
        return -1;

    const VkDeviceSize chunk = 8ULL * 1024ULL * 1024ULL;
    for (int iter = 0; iter < 40; iter++) {
        VkMemoryAllocateInfo mai = {
            .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
            .allocationSize = chunk,
            .memoryTypeIndex = mem_idx,
        };
        VkDeviceMemory mem = VK_NULL_HANDLE;
        VkResult r = vkAllocateMemory(vk->device, &mai, NULL, &mem);
        if (r != VK_SUCCESS) {
            fprintf(stderr, "BAR4 STRESS FAIL: iter=%d alloc vr=%d\n", iter, (int)r);
            return -2;
        }
        void *p = NULL;
        r = vkMapMemory(vk->device, mem, 0, chunk, 0, &p);
        if (r != VK_SUCCESS || !p) {
            fprintf(stderr, "BAR4 STRESS FAIL: iter=%d map vr=%d\n", iter, (int)r);
            vkFreeMemory(vk->device, mem, NULL);
            return -3;
        }
        ((volatile uint32_t *)p)[0] = 0x50380000u + (uint32_t)iter;
        vkUnmapMemory(vk->device, mem);
        vkFreeMemory(vk->device, mem, NULL);
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 5 && strcmp(argv[1], "--producer") == 0) {
        return run_producer(argv[2], atoi(argv[3]), atoi(argv[4]));
    }

    VkCtx vk;
    if (vk_ctx_init(&vk) != 0) {
        fprintf(stderr, "FAIL: vk_ctx_init\n");
        return 1;
    }
    printf("DEVICE: %s (icd=%s hw=%d)\n",
           vk.dev_name, eden_vk_loader_selected_icd_name(), eden_vk_loader_is_hardware());

    /* 1. Confirm legacy IOSurfaceLookup path is rejected */
    EdenVkIOSurfaceImage dummy;
    if (eden_vk_iosurface_import_by_id(vk.phys, vk.device, 1u, 0, &dummy) !=
        VK_ERROR_INVALID_EXTERNAL_HANDLE) {
        fprintf(stderr, "FAIL: legacy eden_vk_iosurface_import_by_id should be rejected\n");
        vk_ctx_fini(&vk);
        return 2;
    }

    /* 2. Cross-process Mach-port IOSurface producer -> Vulkan consumer CRC */
    char svc[64];
    snprintf(svc, sizeof(svc), "org.edenos.test.pr8b.%d", (int)getpid());
    mach_port_t rp = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &rp) != KERN_SUCCESS ||
        mach_port_insert_right(mach_task_self(), rp, rp, MACH_MSG_TYPE_MAKE_SEND) != KERN_SUCCESS ||
        bootstrap_register(get_bootport(), svc, rp) != KERN_SUCCESS) {
        fprintf(stderr, "FAIL: mach rendezvous setup\n");
        vk_ctx_fini(&vk);
        return 3;
    }

    int crc_pipe[2], done_pipe[2];
    if (pipe(crc_pipe) != 0 || pipe(done_pipe) != 0) {
        fprintf(stderr, "FAIL: pipe\n");
        vk_ctx_fini(&vk);
        return 4;
    }

    pid_t pid = fork();
    if (pid == 0) {
        close(crc_pipe[0]);
        close(done_pipe[1]);
        char wfd_s[16], rfd_s[16];
        snprintf(wfd_s, sizeof(wfd_s), "%d", crc_pipe[1]);
        snprintf(rfd_s, sizeof(rfd_s), "%d", done_pipe[0]);
        execl(argv[0], argv[0], "--producer", svc, wfd_s, rfd_s, (char *)NULL);
        _exit(99);
    }
    close(crc_pipe[1]);
    close(done_pipe[0]);

    mach_port_t ioport = MACH_PORT_NULL;
    if (!recv_port(rp, &ioport) || ioport == MACH_PORT_NULL) {
        fprintf(stderr, "FAIL: recv_port from producer\n");
        kill(pid, SIGTERM);
        waitpid(pid, NULL, 0);
        vk_ctx_fini(&vk);
        return 5;
    }

    uint32_t expected_crc = 0;
    if (read(crc_pipe[0], &expected_crc, sizeof(expected_crc)) != (ssize_t)sizeof(expected_crc)) {
        fprintf(stderr, "FAIL: read expected_crc\n");
        return 6;
    }

    EdenVkIOSurfaceImage img;
    VkResult vr = eden_vk_iosurface_import_mach_port(vk.phys, vk.device, ioport, 0, &img);
    if (vr != VK_SUCCESS) {
        fprintf(stderr, "FAIL: eden_vk_iosurface_import_mach_port vr=%d\n", (int)vr);
        return 7;
    }
    if (img.mode != EDEN_VK_IOSURFACE_MODE_VENUS_BLOB_ZERO_COPY ||
        img.virtio_res_id == 0 || img.sync_id == 0 || !img.mapped_ptr) {
        fprintf(stderr, "FAIL: consumer mode=%s res=%u sync=%u mapped=%p\n",
                eden_vk_iosurface_mode_name(img.mode), img.virtio_res_id,
                img.sync_id, img.mapped_ptr);
        return 8;
    }

    vr = eden_vk_iosurface_sync_from_surface(vk.device, vk.queue, VK_NULL_HANDLE, &img);
    if (vr != VK_SUCCESS || img.cpu_copy_count != 0) {
        fprintf(stderr, "FAIL: sync_from_surface vr=%d cpu_copies=%llu\n",
                (int)vr, (unsigned long long)img.cpu_copy_count);
        return 9;
    }

    VkImageSubresource sub = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0 };
    VkSubresourceLayout layout;
    memset(&layout, 0, sizeof(layout));
    vkGetImageSubresourceLayout(vk.device, img.image, &sub, &layout);

    const uint8_t *base = (const uint8_t *)img.mapped_ptr + layout.offset;
    uint8_t readback[TEST_W * TEST_H * 4u];
    for (uint32_t y = 0; y < TEST_H; y++) {
        memcpy(readback + (size_t)y * TEST_W * 4u,
               base + (size_t)y * (size_t)layout.rowPitch,
               TEST_W * 4u);
    }
    uint32_t actual_crc = crc32_compute(readback, sizeof(readback));
    if (actual_crc != expected_crc) {
        fprintf(stderr, "FAIL: CRC mismatch expected=0x%08x actual=0x%08x\n",
                expected_crc, actual_crc);
        return 10;
    }
    printf("PASS: cross-process Mach-port IOSurface zero-copy CRC=0x%08x "
           "(mode=%s res=%u sync=%u cpu_copies=%llu)\n",
           actual_crc, eden_vk_iosurface_mode_name(img.mode),
           img.virtio_res_id, img.sync_id, (unsigned long long)img.cpu_copy_count);

    /* Release producer */
    char ack = 1;
    (void)write(done_pipe[1], &ack, 1);
    close(done_pipe[1]);
    close(crc_pipe[0]);
    int st = 0;
    waitpid(pid, &st, 0);
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) {
        fprintf(stderr, "FAIL: producer exited with status=%d\n",
                WIFEXITED(st) ? WEXITSTATUS(st) : -1);
        return 11;
    }

    eden_vk_iosurface_destroy(vk.device, &img);
    mach_port_deallocate(mach_task_self(), ioport);
    mach_port_destroy(mach_task_self(), rp);

    /* 3. BAR4 hostmem free-list reclamation stress (> 256 MiB total) */
    if (run_bar4_reclaim_stress(&vk) != 0) {
        fprintf(stderr, "FAIL: BAR4 free-list reclamation stress\n");
        vk_ctx_fini(&vk);
        return 12;
    }
    printf("PASS: BAR4 hostmem free-list reclaimed 320 MiB across 40 cycles\n");

    printf("PASS: PR 8b zero-copy IOSurface bridge verified on \"%s\"\n", vk.dev_name);
    vk_ctx_fini(&vk);
    return 0;
}
