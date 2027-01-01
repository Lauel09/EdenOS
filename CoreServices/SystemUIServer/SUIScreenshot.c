/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * SUIScreenshot.c -- Lossless PNG screenshot capture and Desktop/USB mirror helpers (#509).
 */

#include "SUIScreenshot.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#ifndef SUI_SCREENSHOT_HOST_ONLY
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurface.h>
#include <mach/mach.h>
#include <notify.h>
#include <servers/bootstrap.h>
#include "../SkyLightServer/CARenderProto.h"
#endif

static void write_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xFFu);
    p[1] = (uint8_t)((v >> 16) & 0xFFu);
    p[2] = (uint8_t)((v >> 8) & 0xFFu);
    p[3] = (uint8_t)(v & 0xFFu);
}

static int contains_case_insensitive(const char *haystack, const char *needle) {
    if (!haystack || !needle || !*needle)
        return 0;
    size_t nlen = strlen(needle);
    for (const char *p = haystack; *p != '\0'; p++) {
        size_t i = 0;
        while (i < nlen && p[i] != '\0' &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen)
            return 1;
    }
    return 0;
}

int SUIScreenshotFormatFilename(const struct tm *tm_info, int suffix, char *out, size_t out_sz) {
    if (!tm_info || !out || out_sz < 40)
        return -1;
    int year = tm_info->tm_year + 1900;
    int mon = tm_info->tm_mon + 1;
    int day = tm_info->tm_mday;
    int hour = tm_info->tm_hour;
    int min = tm_info->tm_min;
    int sec = tm_info->tm_sec;
    int n;
    if (suffix <= 0) {
        n = snprintf(out, out_sz, "Screenshot %04d-%02d-%02d at %02d.%02d.%02d.png", year, mon,
                     day, hour, min, sec);
    } else {
        n = snprintf(out, out_sz, "Screenshot %04d-%02d-%02d at %02d.%02d.%02d-%d.png", year, mon,
                     day, hour, min, sec, suffix);
    }
    if (n <= 0 || (size_t)n >= out_sz)
        return -1;
    return 0;
}

int SUIScreenshotBuildDesktopPath(const char *home_dir, const struct tm *tm_info, int suffix,
                                  char *out, size_t out_sz) {
    if (!home_dir || !*home_dir || !tm_info || !out || out_sz == 0)
        return -1;
    char fname[128];
    if (SUIScreenshotFormatFilename(tm_info, suffix, fname, sizeof(fname)) != 0)
        return -1;
    size_t hlen = strlen(home_dir);
    while (hlen > 1 && home_dir[hlen - 1] == '/')
        hlen--;
    int n = snprintf(out, out_sz, "%.*s/Desktop/%s", (int)hlen, home_dir, fname);
    if (n <= 0 || (size_t)n >= out_sz)
        return -1;
    return 0;
}

int SUIScreenshotEnsureDir(const char *path) {
    if (!path || !*path)
        return -1;
    char tmp[PATH_MAX];
    size_t len = strlen(path);
    if (len >= sizeof(tmp))
        return -1;
    memcpy(tmp, path, len + 1);
    while (len > 1 && tmp[len - 1] == '/')
        tmp[--len] = '\0';

    for (char *p = tmp + 1; *p != '\0'; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST)
                return -1;
            *p = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST)
        return -1;
    struct stat st;
    if (stat(tmp, &st) != 0 || !S_ISDIR(st.st_mode))
        return -1;
    return 0;
}

static int is_writable_dir(const char *path) {
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode))
        return 0;
    return access(path, W_OK | X_OK) == 0;
}

int SUIScreenshotFindUSBDir(const char *volumes_root, char *out, size_t out_sz) {
    if (!out || out_sz == 0)
        return -1;
    out[0] = '\0';
    const char *root = (volumes_root && *volumes_root) ? volumes_root : "/Volumes";

    static const char *const kPreferred[] = {"EDENUSB", "EDENDATA", NULL};
    char mount_path[PATH_MAX];
    for (int i = 0; kPreferred[i] != NULL; i++) {
        int n = snprintf(mount_path, sizeof(mount_path), "%s/%s", root, kPreferred[i]);
        if (n <= 0 || (size_t)n >= sizeof(mount_path))
            continue;
        if (is_writable_dir(mount_path)) {
            int m = snprintf(out, out_sz, "%s/Screenshots", mount_path);
            if (m > 0 && (size_t)m < out_sz)
                return 0;
        }
    }

    DIR *dir = opendir(root);
    if (!dir)
        return -1;
    struct dirent *ent;
    int found = -1;
    while ((ent = readdir(dir)) != NULL) {
        if (ent->d_name[0] == '.')
            continue;
        if (!contains_case_insensitive(ent->d_name, "EDENUSB"))
            continue;
        int n = snprintf(mount_path, sizeof(mount_path), "%s/%s", root, ent->d_name);
        if (n <= 0 || (size_t)n >= sizeof(mount_path))
            continue;
        if (is_writable_dir(mount_path)) {
            int m = snprintf(out, out_sz, "%s/Screenshots", mount_path);
            if (m > 0 && (size_t)m < out_sz) {
                found = 0;
                break;
            }
        }
    }
    closedir(dir);
    return found;
}

int SUIScreenshotBGRAtoRGB(const uint8_t *bgra, size_t bpr, uint32_t w, uint32_t h,
                           uint8_t *out_rgb, size_t out_bpr) {
    if (!bgra || !out_rgb || w == 0 || h == 0)
        return -1;
    if (bpr < (size_t)w * 4u || out_bpr < (size_t)w * 3u)
        return -1;
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *src = bgra + (size_t)y * bpr;
        uint8_t *dst = out_rgb + (size_t)y * out_bpr;
        for (uint32_t x = 0; x < w; x++) {
            dst[0] = src[2]; /* R */
            dst[1] = src[1]; /* G */
            dst[2] = src[0]; /* B */
            src += 4;
            dst += 3;
        }
    }
    return 0;
}

int SUIScreenshotBGRAtoRGBA(const uint8_t *bgra, size_t bpr, uint32_t w, uint32_t h,
                            int force_opaque_alpha, uint8_t *out_rgba, size_t out_bpr) {
    if (!bgra || !out_rgba || w == 0 || h == 0)
        return -1;
    if (bpr < (size_t)w * 4u || out_bpr < (size_t)w * 4u)
        return -1;
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t *src = bgra + (size_t)y * bpr;
        uint8_t *dst = out_rgba + (size_t)y * out_bpr;
        for (uint32_t x = 0; x < w; x++) {
            dst[0] = src[2]; /* R */
            dst[1] = src[1]; /* G */
            dst[2] = src[0]; /* B */
            dst[3] = force_opaque_alpha ? 0xFFu : src[3];
            src += 4;
            dst += 4;
        }
    }
    return 0;
}

static uint8_t *png_append_chunk(uint8_t *dst, const char tag[4], const uint8_t *data,
                                 uint32_t len) {
    write_be32(dst, len);
    dst += 4;
    memcpy(dst, tag, 4);
    uLong crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, (const Bytef *)dst, 4);
    dst += 4;
    if (len > 0 && data != NULL) {
        memcpy(dst, data, len);
        crc = crc32(crc, (const Bytef *)data, len);
        dst += len;
    }
    write_be32(dst, (uint32_t)crc);
    return dst + 4;
}

int SUIScreenshotEncodePNGToMemory(const uint8_t *pixels, size_t bpr, uint32_t w, uint32_t h,
                                   uint32_t bytes_per_pixel, uint8_t **out_buf, size_t *out_len) {
    if (!pixels || !out_buf || !out_len || w == 0 || h == 0)
        return -1;
    if (bytes_per_pixel != 3u && bytes_per_pixel != 4u)
        return -1;
    if ((size_t)w > SIZE_MAX / bytes_per_pixel)
        return -1;
    size_t row_bytes = (size_t)w * bytes_per_pixel;
    if (bpr < row_bytes)
        return -1;
    if ((size_t)h > SIZE_MAX / (row_bytes + 1u))
        return -1;

    size_t raw_len = (size_t)h * (row_bytes + 1u);
    uint8_t *raw = (uint8_t *)malloc(raw_len);
    if (!raw)
        return -1;

    for (uint32_t y = 0; y < h; y++) {
        uint8_t *row_dst = raw + (size_t)y * (row_bytes + 1u);
        row_dst[0] = 0u; /* Filter type 0 (None): 100% lossless, fast */
        memcpy(row_dst + 1, pixels + (size_t)y * bpr, row_bytes);
    }

    uLongf comp_cap = compressBound((uLong)raw_len);
    uint8_t *comp = (uint8_t *)malloc((size_t)comp_cap);
    if (!comp) {
        free(raw);
        return -1;
    }

    uLongf comp_len = comp_cap;
    int zrc = compress2((Bytef *)comp, &comp_len, (const Bytef *)raw, (uLong)raw_len, Z_BEST_SPEED);
    free(raw);
    if (zrc != Z_OK || comp_len > (uLongf)UINT32_MAX) {
        free(comp);
        return -1;
    }

    /* 8-byte sig + IHDR (25) + IDAT (12 + comp_len) + IEND (12) */
    size_t total = 8u + 25u + (12u + (size_t)comp_len) + 12u;
    uint8_t *png = (uint8_t *)malloc(total);
    if (!png) {
        free(comp);
        return -1;
    }

    static const uint8_t kSig[8] = {0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au};
    uint8_t *p = png;
    memcpy(p, kSig, 8);
    p += 8;

    uint8_t ihdr[13];
    write_be32(ihdr, w);
    write_be32(ihdr + 4, h);
    ihdr[8] = 8u; /* 8 bits per channel */
    ihdr[9] = (bytes_per_pixel == 4u) ? 6u : 2u;
    ihdr[10] = 0u; /* deflate */
    ihdr[11] = 0u; /* adaptive filtering */
    ihdr[12] = 0u; /* no interlace */
    p = png_append_chunk(p, "IHDR", ihdr, 13u);
    p = png_append_chunk(p, "IDAT", comp, (uint32_t)comp_len);
    p = png_append_chunk(p, "IEND", NULL, 0u);
    free(comp);

    *out_buf = png;
    *out_len = (size_t)(p - png);
    return 0;
}

int SUIScreenshotWriteBufferAtomic(const char *path, const uint8_t *buf, size_t len) {
    if (!path || !*path || !buf || len == 0)
        return -1;
    char tmp_path[PATH_MAX];
    int n = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp.%d", path, (int)getpid());
    if (n <= 0 || (size_t)n >= sizeof(tmp_path))
        return -1;

    int fd = open(tmp_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return -1;

    size_t written = 0;
    while (written < len) {
        ssize_t w = write(fd, buf + written, len - written);
        if (w < 0) {
            if (errno == EINTR)
                continue;
            close(fd);
            unlink(tmp_path);
            return -1;
        }
        written += (size_t)w;
    }

    (void)fsync(fd);
    if (close(fd) != 0) {
        unlink(tmp_path);
        return -1;
    }
    if (rename(tmp_path, path) != 0) {
        unlink(tmp_path);
        return -1;
    }
    return 0;
}

static int encode_bgra_to_png_buf(const uint8_t *bgra, size_t bpr, uint32_t w, uint32_t h,
                                  uint8_t **out_buf, size_t *out_len) {
    if ((size_t)w > SIZE_MAX / 3u || (size_t)h > SIZE_MAX / ((size_t)w * 3u))
        return -1;
    size_t rgb_bpr = (size_t)w * 3u;
    uint8_t *rgb = (uint8_t *)malloc(rgb_bpr * (size_t)h);
    if (!rgb)
        return -1;
    if (SUIScreenshotBGRAtoRGB(bgra, bpr, w, h, rgb, rgb_bpr) != 0) {
        free(rgb);
        return -1;
    }
    int rc = SUIScreenshotEncodePNGToMemory(rgb, rgb_bpr, w, h, 3u, out_buf, out_len);
    free(rgb);
    return rc;
}

int SUIScreenshotWriteBGRAAsPNG(const char *path, const uint8_t *bgra, size_t bpr, uint32_t w,
                                uint32_t h, size_t *out_bytes) {
    if (!path || !*path)
        return -1;
    uint8_t *png = NULL;
    size_t png_len = 0;
    if (encode_bgra_to_png_buf(bgra, bpr, w, h, &png, &png_len) != 0)
        return -1;
    int rc = SUIScreenshotWriteBufferAtomic(path, png, png_len);
    free(png);
    if (rc == 0 && out_bytes != NULL)
        *out_bytes = png_len;
    return rc;
}

int SUIScreenshotSaveToDesktopAndUSB(const uint8_t *bgra, size_t bpr, uint32_t w, uint32_t h,
                                     const char *home_dir, const char *volumes_root,
                                     const struct tm *tm_info, char *out_desktop_path,
                                     size_t desktop_sz, char *out_usb_path, size_t usb_sz,
                                     size_t *out_bytes) {
    if (out_desktop_path && desktop_sz > 0)
        out_desktop_path[0] = '\0';
    if (out_usb_path && usb_sz > 0)
        out_usb_path[0] = '\0';
    if (out_bytes)
        *out_bytes = 0;

    if (!bgra || w == 0 || h == 0)
        return -1;

    struct tm now_tm;
    if (tm_info != NULL) {
        now_tm = *tm_info;
    } else {
        time_t now = time(NULL);
        if (localtime_r(&now, &now_tm) == NULL)
            memset(&now_tm, 0, sizeof(now_tm));
    }

    const char *home = (home_dir && *home_dir) ? home_dir : getenv("HOME");
    if (!home || !*home)
        home = "/var/root";

    char desktop_dir[PATH_MAX];
    size_t hlen = strlen(home);
    while (hlen > 1 && home[hlen - 1] == '/')
        hlen--;
    int dn = snprintf(desktop_dir, sizeof(desktop_dir), "%.*s/Desktop", (int)hlen, home);
    if (dn <= 0 || (size_t)dn >= sizeof(desktop_dir))
        return -1;
    if (SUIScreenshotEnsureDir(desktop_dir) != 0)
        return -1;

    char desktop_path[PATH_MAX];
    char fname[128];
    int suffix = 0;
    for (; suffix < 1000; suffix++) {
        if (SUIScreenshotBuildDesktopPath(home, &now_tm, suffix, desktop_path,
                                          sizeof(desktop_path)) != 0) {
            return -1;
        }
        struct stat st;
        if (stat(desktop_path, &st) != 0) {
            if (SUIScreenshotFormatFilename(&now_tm, suffix, fname, sizeof(fname)) != 0)
                return -1;
            break;
        }
    }
    if (suffix >= 1000)
        return -1;

    uint8_t *png = NULL;
    size_t png_len = 0;
    if (encode_bgra_to_png_buf(bgra, bpr, w, h, &png, &png_len) != 0)
        return -1;

    if (SUIScreenshotWriteBufferAtomic(desktop_path, png, png_len) != 0) {
        free(png);
        return -1;
    }
    if (out_desktop_path && desktop_sz > 0)
        snprintf(out_desktop_path, desktop_sz, "%s", desktop_path);
    if (out_bytes)
        *out_bytes = png_len;

    char usb_dir[PATH_MAX];
    if (SUIScreenshotFindUSBDir(volumes_root, usb_dir, sizeof(usb_dir)) == 0) {
        if (SUIScreenshotEnsureDir(usb_dir) == 0) {
            char usb_path[PATH_MAX];
            int un = snprintf(usb_path, sizeof(usb_path), "%s/%s", usb_dir, fname);
            if (un > 0 && (size_t)un < sizeof(usb_path)) {
                if (SUIScreenshotWriteBufferAtomic(usb_path, png, png_len) == 0) {
                    if (out_usb_path && usb_sz > 0)
                        snprintf(out_usb_path, usb_sz, "%s", usb_path);
                }
            }
        }
    }

    free(png);
#ifndef SUI_SCREENSHOT_HOST_ONLY
    (void)notify_post(SUI_SCREENSHOT_SAVED_NOTIFY_NAME);
#endif
    return 0;
}

#ifndef SUI_SCREENSHOT_HOST_ONLY
static int ca_capture_rpc(mach_port_t server, uint32_t action, ca_msg_capture_client_rep_t *out) {
    ca_msg_capture_client_req_t req;
    memset(&req, 0, sizeof(req));
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS ||
        reply == MACH_PORT_NULL)
        return -1;

    req.header.msgh_bits =
        MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    req.header.msgh_size = sizeof(req);
    req.header.msgh_remote_port = server;
    req.header.msgh_local_port = reply;
    req.header.msgh_id = CA_MSG_CAPTURE_CLIENT;
    req.action = action;

    kern_return_t kr = mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0,
                                MACH_PORT_NULL, 2000, MACH_PORT_NULL);
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "SUIScreenshot: mach_msg send failed kr=0x%x\n", (unsigned)kr);
        mach_port_mod_refs(mach_task_self(), reply, MACH_PORT_RIGHT_RECEIVE, -1);
        return -1;
    }

    struct {
        ca_msg_capture_client_rep_t rep;
        mach_msg_trailer_t trailer;
    } rcv;
    memset(&rcv, 0, sizeof(rcv));
    rcv.rep.header.msgh_local_port = reply;
    rcv.rep.header.msgh_size = sizeof(rcv);
    kr = mach_msg(&rcv.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rcv), reply, 2000,
                  MACH_PORT_NULL);
    mach_port_mod_refs(mach_task_self(), reply, MACH_PORT_RIGHT_RECEIVE, -1);
    if (kr != KERN_SUCCESS || rcv.rep.status != 0) {
        fprintf(stderr, "SUIScreenshot: mach_msg rcv failed kr=0x%x status=%d\n", (unsigned)kr,
                (int)rcv.rep.status);
        return -1;
    }
    *out = rcv.rep;
    return 0;
}

int SUIScreenshotCaptureDisplay(uint32_t *out_w, uint32_t *out_h, uint32_t *out_bpr,
                                uint8_t **out_bgra, uint64_t *out_nonblack_pixels) {
    if (!out_w || !out_h || !out_bpr || !out_bgra)
        return -1;
    *out_w = 0;
    *out_h = 0;
    *out_bpr = 0;
    *out_bgra = NULL;
    if (out_nonblack_pixels)
        *out_nonblack_pixels = 0;

    mach_port_t server = MACH_PORT_NULL;
    kern_return_t kr =
        bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &server);
    if (kr != KERN_SUCCESS || server == MACH_PORT_NULL) {
        fprintf(stderr, "SUIScreenshot: bootstrap_look_up(%s) failed kr=0x%x\n",
                CA_RENDER_SERVICE_NAME, (unsigned)kr);
        return -1;
    }

    ca_msg_capture_client_rep_t att;
    if (ca_capture_rpc(server, CA_CAPTURE_ACT_ATTACH, &att) != 0) {
        fprintf(stderr, "SUIScreenshot: attach failed\n");
        mach_port_deallocate(mach_task_self(), server);
        return -1;
    }

    /* Request an OOL BGRA snapshot of comp_surface directly from CARenderServer. */
    ca_msg_capture_snapshot_req_t sreq;
    memset(&sreq, 0, sizeof(sreq));
    mach_port_t sreply = MACH_PORT_NULL;
    int rc = -1;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &sreply) == KERN_SUCCESS &&
        sreply != MACH_PORT_NULL) {
        sreq.header.msgh_bits =
            MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
        sreq.header.msgh_size = sizeof(sreq);
        sreq.header.msgh_remote_port = server;
        sreq.header.msgh_local_port = sreply;
        sreq.header.msgh_id = CA_MSG_CAPTURE_SNAPSHOT;
        kern_return_t skr = mach_msg(&sreq.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(sreq),
                                     0, MACH_PORT_NULL, 2000, MACH_PORT_NULL);
        if (skr == KERN_SUCCESS) {
            struct {
                ca_msg_capture_snapshot_rep_t rep;
                mach_msg_trailer_t trailer;
            } srcv;
            memset(&srcv, 0, sizeof(srcv));
            srcv.rep.header.msgh_local_port = sreply;
            srcv.rep.header.msgh_size = sizeof(srcv);
            kern_return_t rkr =
                mach_msg(&srcv.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(srcv),
                         sreply, 3000, MACH_PORT_NULL);
            if (rkr == KERN_SUCCESS && srcv.rep.status == 0 &&
                (srcv.rep.header.msgh_bits & MACH_MSGH_BITS_COMPLEX) &&
                srcv.rep.body.msgh_descriptor_count >= 1 &&
                srcv.rep.pixels.address != NULL && srcv.rep.pixels.size > 0) {
                uint32_t w = srcv.rep.disp_width;
                uint32_t h = srcv.rep.disp_height;
                uint32_t bpr = srcv.rep.disp_bpr;
                size_t total = (size_t)bpr * (size_t)h;
                if (w > 0 && h > 0 && bpr >= w * 4u && total <= srcv.rep.pixels.size) {
                    uint8_t *copy = (uint8_t *)malloc(total);
                    if (copy != NULL) {
                        memcpy(copy, srcv.rep.pixels.address, total);
                        uint64_t nonblack = 0;
                        for (uint32_t y = 0; y < h; y++) {
                            const uint8_t *row = copy + (size_t)y * bpr;
                            for (uint32_t x = 0; x < w; x++) {
                                if ((row[x * 4] | row[x * 4 + 1] | row[x * 4 + 2]) != 0)
                                    nonblack++;
                            }
                        }
                        *out_w = w;
                        *out_h = h;
                        *out_bpr = bpr;
                        *out_bgra = copy;
                        if (out_nonblack_pixels)
                            *out_nonblack_pixels = nonblack;
                        rc = 0;
                    }
                }
                vm_deallocate(mach_task_self(), (vm_address_t)srcv.rep.pixels.address,
                              srcv.rep.pixels.size);
            } else {
                fprintf(stderr,
                        "SUIScreenshot: snapshot rcv failed rkr=0x%x id=%d size=%u status=%d "
                        "bits=0x%x desc=%u\n",
                        (unsigned)rkr, (int)srcv.rep.header.msgh_id,
                        (unsigned)srcv.rep.header.msgh_size, (int)srcv.rep.status,
                        (unsigned)srcv.rep.header.msgh_bits,
                        (unsigned)srcv.rep.body.msgh_descriptor_count);
            }
        } else {
            fprintf(stderr, "SUIScreenshot: snapshot send failed skr=0x%x\n", (unsigned)skr);
        }
        mach_port_mod_refs(mach_task_self(), sreply, MACH_PORT_RIGHT_RECEIVE, -1);
    }

    ca_msg_capture_client_rep_t det;
    (void)ca_capture_rpc(server, CA_CAPTURE_ACT_DETACH, &det);
    mach_port_deallocate(mach_task_self(), server);
    return rc;
}
#endif
