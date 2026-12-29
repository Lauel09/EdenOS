/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * eden-wallpaper -- unprivileged desktop wallpaper decoder.
 *
 * SkyLightServer spawns this helper as the logged-in user and never reads the
 * preferences plist or decodes an image itself.  The helper validates the
 * selected file (regular file, bounded size/dimensions), aspect-fills it into
 * the requested BGRA size, and writes a small framed reply to stdout:
 *
 *   struct wp_reply { magic, version, status, width, height }
 *   [width * height * 4 bytes BGRA when status == 0]
 */

#include <sys/stat.h>
#include <sys/types.h>

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pwd.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CGGeometry.h>
#include <CoreGraphics/CGAffineTransform.h>
#include <CoreGraphics/CGColorSpace.h>

#include "../../../CoreServices/cfprefsd/bplist.h"

typedef void *CGContextRef;
typedef struct O2Image *CGImageRef;
typedef struct _O2ImageSource *CGImageSourceRef;
typedef unsigned CGBitmapInfo;
enum { WP_CG_ALPHA_PREMULTIPLIED_FIRST = 2 };
enum { WP_CG_BITMAP_BYTE_ORDER_32_LITTLE = 0x2000 };

extern CGColorSpaceRef CGColorSpaceCreateDeviceRGB(void);
extern void CGColorSpaceRelease(CGColorSpaceRef space);
extern CGContextRef CGBitmapContextCreate(void *data, size_t width, size_t height,
                                          size_t bitsPerComponent, size_t bytesPerRow,
                                          CGColorSpaceRef space, CGBitmapInfo bitmapInfo);
extern void CGContextRelease(CGContextRef c);
extern void CGContextDrawImage(CGContextRef c, CGRect rect, CGImageRef image);
extern void CGContextSetInterpolationQuality(CGContextRef c, int quality);
extern CGImageSourceRef CGImageSourceCreateWithURL(CFURLRef url, CFDictionaryRef options);
extern CGImageRef CGImageSourceCreateImageAtIndex(CGImageSourceRef src, size_t index,
                                                  CFDictionaryRef options);
extern CFDictionaryRef CGImageSourceCopyPropertiesAtIndex(CGImageSourceRef src, size_t index,
                                                           CFDictionaryRef options);
extern void CGImageRelease(CGImageRef image);
extern size_t CGImageGetWidth(CGImageRef image);
extern size_t CGImageGetHeight(CGImageRef image);
extern CFURLRef CFURLCreateFromFileSystemRepresentation(CFAllocatorRef allocator,
                                                        const UInt8 *buffer, CFIndex length,
                                                        Boolean isDirectory);

#define WP_REPLY_MAGIC 0x4C445057u /* "WPDL" */
#define WP_REPLY_VERSION 1u
#define WP_STATUS_OK 0u
#define WP_STATUS_FALLBACK 1u

#define WP_MAX_PREF_BYTES (4u * 1024u * 1024u)
#define WP_MAX_IMAGE_BYTES (64u * 1024u * 1024u)
#define WP_MAX_SOURCE_DIM 16384u
#define WP_MAX_SOURCE_PIXELS (32u * 1024u * 1024u)
#define WP_MAX_OUTPUT_PIXELS (64u * 1024u * 1024u)

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t status;
    uint32_t width;
    uint32_t height;
} wp_reply_t;

_Static_assert(sizeof(wp_reply_t) == 20, "wire reply header must stay packed");

static int
write_all(int fd, const void *buf, size_t len)
{
    const uint8_t *p = (const uint8_t *)buf;
    size_t off = 0;
    while (off < len) {
        ssize_t n = write(fd, p + off, len - off);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return 0;
        }
        if (n == 0)
            return 0;
        off += (size_t)n;
    }
    return 1;
}

static void
send_reply(uint32_t status, uint32_t width, uint32_t height, const uint32_t *pixels)
{
    wp_reply_t r;
    memset(&r, 0, sizeof(r));
    r.magic = WP_REPLY_MAGIC;
    r.version = WP_REPLY_VERSION;
    r.status = status;
    r.width = width;
    r.height = height;
    if (!write_all(STDOUT_FILENO, &r, sizeof(r)))
        return;
    if (status == WP_STATUS_OK && pixels != NULL && width > 0 && height > 0)
        (void)write_all(STDOUT_FILENO, pixels, (size_t)width * (size_t)height * sizeof(uint32_t));
}

static bool
read_regular_file_bounded(const char *path, size_t max_bytes, uint8_t **out_buf, size_t *out_len)
{
    struct stat st;
    *out_buf = NULL;
    *out_len = 0;
    if (path == NULL || path[0] == '\0')
        return false;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 ||
        (uint64_t)st.st_size > (uint64_t)max_bytes)
        return false;
    int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return false;
    struct stat fst;
    if (fstat(fd, &fst) != 0 || !S_ISREG(fst.st_mode) || fst.st_size <= 0 ||
        (uint64_t)fst.st_size > (uint64_t)max_bytes) {
        close(fd);
        return false;
    }
    size_t len = (size_t)fst.st_size;
    uint8_t *buf = (uint8_t *)malloc(len + 1);
    if (buf == NULL) {
        close(fd);
        return false;
    }
    size_t got = 0;
    while (got < len) {
        ssize_t r = read(fd, buf + got, len - got);
        if (r < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        if (r == 0)
            break;
        got += (size_t)r;
    }
    close(fd);
    if (got == 0) {
        free(buf);
        return false;
    }
    buf[got] = '\0';
    *out_buf = buf;
    *out_len = got;
    return true;
}

static int
xml_extract(const char *buf, char *out, size_t cap)
{
    static const char *const keys[2] = {"EdenDesktopPicture", "ImageFilePath"};
    out[0] = '\0';
    for (int k = 0; k < 2 && !out[0]; k++) {
        char kpat[96];
        snprintf(kpat, sizeof(kpat), "<key>%s</key>", keys[k]);
        const char *p = strstr(buf, kpat);
        if (!p)
            continue;
        p = strstr(p + strlen(kpat), "<string>");
        if (!p)
            continue;
        p += 8;
        const char *e = strstr(p, "</string>");
        if (!e)
            continue;
        size_t n = (size_t)(e - p);
        if (n >= cap)
            n = cap - 1;
        size_t j = 0;
        for (size_t i = 0; i < n && j + 1 < cap; i++) {
            if (strncmp(p + i, "&amp;", 5) == 0) {
                out[j++] = '&';
                i += 4;
            } else if (strncmp(p + i, "&lt;", 4) == 0) {
                out[j++] = '<';
                i += 3;
            } else if (strncmp(p + i, "&gt;", 4) == 0) {
                out[j++] = '>';
                i += 3;
            } else {
                out[j++] = p[i];
            }
        }
        out[j] = '\0';
    }
    return out[0] ? 1 : 0;
}

static int
read_selected_from_pref(const char *pref_path, char *out, size_t cap)
{
    uint8_t *buf = NULL;
    size_t len = 0;
    out[0] = '\0';
    if (!read_regular_file_bounded(pref_path, WP_MAX_PREF_BYTES, &buf, &len))
        return 0;
    bp_node_t *root = NULL;
    if (bp_decode(buf, len, &root) == 0 && root != NULL) {
        const char *found = NULL;
        if (root->type == BP_DICT) {
            const bp_node_t *n = bp_dict_get(root, "EdenDesktopPicture");
            if (n && n->type == BP_STRING)
                found = n->u.str.utf8;
            if (!found || !found[0]) {
                const bp_node_t *bg = bp_dict_get(root, "Background");
                if (bg && bg->type == BP_DICT) {
                    const bp_node_t *def = bp_dict_get(bg, "default");
                    if (def && def->type == BP_DICT) {
                        const bp_node_t *img = bp_dict_get(def, "ImageFilePath");
                        if (!img)
                            img = bp_dict_get(def, "NewImageFilePath");
                        if (img && img->type == BP_STRING)
                            found = img->u.str.utf8;
                    }
                }
            }
            if (found && found[0])
                snprintf(out, cap, "%s", found);
        }
        bp_free(root);
    } else if (root != NULL) {
        bp_free(root);
    }
    if (!out[0] && memchr(buf, '<', len) != NULL)
        (void)xml_extract((const char *)buf, out, cap);
    free(buf);
    return out[0] ? 1 : 0;
}

static void
resolve_pref_path(char *out, size_t cap)
{
    char user[64] = "eden";
    FILE *fp = fopen("/etc/eden-login-user", "r");
    if (fp != NULL) {
        char line[64];
        if (fgets(line, sizeof(line), fp) != NULL) {
            char *p = line;
            while (*p == ' ' || *p == '\t')
                p++;
            char *e = p;
            while (*e && *e != '\r' && *e != '\n' && *e != ' ' && *e != '\t')
                e++;
            *e = '\0';
            if (*p)
                snprintf(user, sizeof(user), "%s", p);
        }
        fclose(fp);
    }
    char home[384] = "";
    struct passwd pwd, *res = NULL;
    char pwbuf[4096];
    if (getpwnam_r(user, &pwd, pwbuf, sizeof(pwbuf), &res) == 0 && res != NULL &&
        res->pw_dir != NULL && res->pw_dir[0]) {
        snprintf(home, sizeof(home), "%s", res->pw_dir);
        if (res->pw_uid != 0 && strcmp(home, "/var/root") == 0)
            snprintf(home, sizeof(home), "/Users/%s", user);
    }
    if (!home[0]) {
        const char *envhome = getenv("HOME");
        if (envhome && envhome[0])
            snprintf(home, sizeof(home), "%s", envhome);
    }
    if (!home[0])
        snprintf(home, sizeof(home), "/Users/eden");
    snprintf(out, cap, "%s/Library/Preferences/com.apple.desktop.plist", home);
}

/* Cheap header sniff so corrupt/oversized images are rejected before any
 * decoder allocates memory.  Returns 1 when dimensions were determined and
 * within limits, 0 when the file must be rejected. */
static int
sniff_image_dimensions(const char *path, uint32_t *out_w, uint32_t *out_h)
{
    *out_w = 0;
    *out_h = 0;
    int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return 0;
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 ||
        (uint64_t)st.st_size > WP_MAX_IMAGE_BYTES) {
        close(fd);
        return 0;
    }
    uint8_t hdr[32];
    ssize_t n = pread(fd, hdr, sizeof(hdr), 0);
    if (n < 10) {
        close(fd);
        return 0;
    }
    uint32_t w = 0, h = 0;
    if (n >= 24 && hdr[0] == 0x89 && hdr[1] == 'P' && hdr[2] == 'N' && hdr[3] == 'G' &&
        hdr[4] == 0x0D && hdr[5] == 0x0A && hdr[6] == 0x1A && hdr[7] == 0x0A) {
        if (memcmp(hdr + 12, "IHDR", 4) != 0) {
            close(fd);
            return 0;
        }
        w = ((uint32_t)hdr[16] << 24) | ((uint32_t)hdr[17] << 16) | ((uint32_t)hdr[18] << 8) |
            hdr[19];
        h = ((uint32_t)hdr[20] << 24) | ((uint32_t)hdr[21] << 16) | ((uint32_t)hdr[22] << 8) |
            hdr[23];
    } else if (n >= 10 && hdr[0] == 'G' && hdr[1] == 'I' && hdr[2] == 'F' &&
               (memcmp(hdr + 3, "87a", 3) == 0 || memcmp(hdr + 3, "89a", 3) == 0)) {
        w = (uint32_t)hdr[6] | ((uint32_t)hdr[7] << 8);
        h = (uint32_t)hdr[8] | ((uint32_t)hdr[9] << 8);
    } else if (n >= 26 && hdr[0] == 'B' && hdr[1] == 'M') {
        int32_t bw = (int32_t)((uint32_t)hdr[18] | ((uint32_t)hdr[19] << 8) |
                               ((uint32_t)hdr[20] << 16) | ((uint32_t)hdr[21] << 24));
        int32_t bh = (int32_t)((uint32_t)hdr[22] | ((uint32_t)hdr[23] << 8) |
                               ((uint32_t)hdr[24] << 16) | ((uint32_t)hdr[25] << 24));
        if (bw <= 0 || bh == 0) {
            close(fd);
            return 0;
        }
        w = (uint32_t)bw;
        h = (uint32_t)(bh < 0 ? -bh : bh);
    } else if (n >= 2 && hdr[0] == 0xFF && hdr[1] == 0xD8) {
        /* Walk JPEG markers to SOFn without reading scan data. */
        if (lseek(fd, 2, SEEK_SET) < 0) {
            close(fd);
            return 0;
        }
        for (;;) {
            uint8_t b = 0;
            ssize_t r = read(fd, &b, 1);
            if (r != 1)
                break;
            if (b != 0xFF)
                continue;
            do {
                r = read(fd, &b, 1);
            } while (r == 1 && b == 0xFF);
            if (r != 1)
                break;
            if (b == 0xD8 || b == 0x01 || (b >= 0xD0 && b <= 0xD7))
                continue;
            if (b == 0xD9 || b == 0xDA)
                break;
            uint8_t lb[2];
            if (read(fd, lb, 2) != 2)
                break;
            uint32_t seg = ((uint32_t)lb[0] << 8) | lb[1];
            if (seg < 2)
                break;
            if ((b >= 0xC0 && b <= 0xC3) || (b >= 0xC5 && b <= 0xC7) ||
                (b >= 0xC9 && b <= 0xCB) || (b >= 0xCD && b <= 0xCF)) {
                uint8_t sof[5];
                if (read(fd, sof, sizeof(sof)) != (ssize_t)sizeof(sof))
                    break;
                h = ((uint32_t)sof[1] << 8) | sof[2];
                w = ((uint32_t)sof[3] << 8) | sof[4];
                break;
            }
            if (lseek(fd, (off_t)(seg - 2), SEEK_CUR) < 0)
                break;
        }
    } else if (n >= 8 &&
               ((hdr[0] == 'I' && hdr[1] == 'I' && hdr[2] == 42 && hdr[3] == 0) ||
                (hdr[0] == 'M' && hdr[1] == 'M' && hdr[2] == 0 && hdr[3] == 42))) {
        int little = (hdr[0] == 'I');
        uint32_t off = little
                           ? ((uint32_t)hdr[4] | ((uint32_t)hdr[5] << 8) |
                              ((uint32_t)hdr[6] << 16) | ((uint32_t)hdr[7] << 24))
                           : (((uint32_t)hdr[4] << 24) | ((uint32_t)hdr[5] << 16) |
                              ((uint32_t)hdr[6] << 8) | hdr[7]);
        if (off < (uint32_t)st.st_size && pread(fd, hdr, 2, off) == 2) {
            uint16_t count = little
                                 ? (uint16_t)(hdr[0] | (hdr[1] << 8))
                                 : (uint16_t)((hdr[0] << 8) | hdr[1]);
            uint8_t ent[12];
            for (uint16_t i = 0; i < count && i < 64; i++) {
                if (pread(fd, ent, sizeof(ent), (off_t)off + 2 + (off_t)i * 12) !=
                    (ssize_t)sizeof(ent))
                    break;
                uint16_t tag = little ? (uint16_t)(ent[0] | (ent[1] << 8))
                                      : (uint16_t)((ent[0] << 8) | ent[1]);
                uint32_t val = little
                                   ? ((uint32_t)ent[8] | ((uint32_t)ent[9] << 8) |
                                      ((uint32_t)ent[10] << 16) | ((uint32_t)ent[11] << 24))
                                   : (((uint32_t)ent[8] << 24) | ((uint32_t)ent[9] << 16) |
                                      ((uint32_t)ent[10] << 8) | ent[11]);
                if (tag == 256)
                    w = val;
                else if (tag == 257)
                    h = val;
                if (w && h)
                    break;
            }
        }
    }
    close(fd);
    if (w == 0 || h == 0 || w > WP_MAX_SOURCE_DIM || h > WP_MAX_SOURCE_DIM)
        return 0;
    if ((uint64_t)w * (uint64_t)h > (uint64_t)WP_MAX_SOURCE_PIXELS)
        return 0;
    *out_w = w;
    *out_h = h;
    return 1;
}

static CFNumberRef
dict_number(CFDictionaryRef props, CFStringRef key)
{
    if (props == NULL || key == NULL)
        return NULL;
    CFTypeRef v = CFDictionaryGetValue(props, key);
    if (v != NULL && CFGetTypeID(v) == CFNumberGetTypeID())
        return (CFNumberRef)v;
    return NULL;
}

static int
bake_image(const char *path, uint32_t w, uint32_t h, uint32_t *dst_bgra)
{
    uint32_t sw = 0, sh = 0;
    if (!sniff_image_dimensions(path, &sw, &sh))
        return 0;

    CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)path, (CFIndex)strlen(path), false);
    if (!url)
        return 0;
    CGImageSourceRef src = CGImageSourceCreateWithURL(url, NULL);
    CFRelease(url);
    if (!src)
        return 0;

    CFDictionaryRef props = CGImageSourceCopyPropertiesAtIndex(src, 0, NULL);
    if (props != NULL) {
        int32_t pw = 0, ph = 0;
        CFNumberRef nw = dict_number(props, CFSTR("PixelWidth"));
        CFNumberRef nh = dict_number(props, CFSTR("PixelHeight"));
        if (nw != NULL)
            CFNumberGetValue(nw, kCFNumberIntType, &pw);
        if (nh != NULL)
            CFNumberGetValue(nh, kCFNumberIntType, &ph);
        CFRelease(props);
        if (pw > 0 && ph > 0) {
            if (pw > (int32_t)WP_MAX_SOURCE_DIM || ph > (int32_t)WP_MAX_SOURCE_DIM ||
                (uint64_t)(uint32_t)pw * (uint64_t)(uint32_t)ph >
                    (uint64_t)WP_MAX_SOURCE_PIXELS) {
                CFRelease(src);
                return 0;
            }
        }
    }

    CGImageRef img = CGImageSourceCreateImageAtIndex(src, 0, NULL);
    CFRelease(src);
    if (!img)
        return 0;
    size_t iw = CGImageGetWidth(img);
    size_t ih = CGImageGetHeight(img);
    if (iw == 0 || ih == 0 || iw > WP_MAX_SOURCE_DIM || ih > WP_MAX_SOURCE_DIM ||
        (uint64_t)iw * (uint64_t)ih > (uint64_t)WP_MAX_SOURCE_PIXELS) {
        CGImageRelease(img);
        return 0;
    }

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx =
        cs ? CGBitmapContextCreate(dst_bgra, (size_t)w, (size_t)h, 8, (size_t)w * 4u, cs,
                                   (CGBitmapInfo)(WP_CG_ALPHA_PREMULTIPLIED_FIRST |
                                                  WP_CG_BITMAP_BYTE_ORDER_32_LITTLE))
           : NULL;
    if (cs)
        CGColorSpaceRelease(cs);
    if (!ctx) {
        CGImageRelease(img);
        return 0;
    }
    double scale = fmax((double)w / (double)iw, (double)h / (double)ih);
    double dw = (double)iw * scale;
    double dh = (double)ih * scale;
    double dx = ((double)w - dw) * 0.5;
    double dy = ((double)h - dh) * 0.5;
    CGContextSetInterpolationQuality(ctx, 3 /* high */);
    CGContextDrawImage(ctx, CGRectMake((CGFloat)dx, (CGFloat)dy, (CGFloat)dw, (CGFloat)dh), img);
    CGContextRelease(ctx);
    CGImageRelease(img);
    for (uint32_t i = 0; i < (uint64_t)w * (uint64_t)h; i++)
        dst_bgra[i] |= 0xFF000000u;
    return 1;
}

int
main(int argc, char *argv[])
{
    uint32_t width = 0, height = 0;
    const char *pref = NULL;
    char prefbuf[512];
    char selected[1024];

    signal(SIGPIPE, SIG_IGN);
    alarm(12);

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--width") == 0 && i + 1 < argc)
            width = (uint32_t)strtoul(argv[++i], NULL, 10);
        else if (strcmp(argv[i], "--height") == 0 && i + 1 < argc)
            height = (uint32_t)strtoul(argv[++i], NULL, 10);
        else if (strcmp(argv[i], "--pref") == 0 && i + 1 < argc)
            pref = argv[++i];
    }
    if (width == 0 || height == 0 || width > WP_MAX_SOURCE_DIM || height > WP_MAX_SOURCE_DIM ||
        (uint64_t)width * (uint64_t)height > (uint64_t)WP_MAX_OUTPUT_PIXELS) {
        send_reply(WP_STATUS_FALLBACK, 0, 0, NULL);
        return 0;
    }
    if (pref == NULL || pref[0] == '\0') {
        resolve_pref_path(prefbuf, sizeof(prefbuf));
        pref = prefbuf;
    }
    if (!read_selected_from_pref(pref, selected, sizeof(selected))) {
        snprintf(selected, sizeof(selected),
                 "/System/Library/Desktop Pictures/Eden Meadow.jpg");
    }

    size_t npix = (size_t)width * (size_t)height;
    uint32_t *pixels = (uint32_t *)calloc(npix, sizeof(uint32_t));
    if (pixels == NULL) {
        send_reply(WP_STATUS_FALLBACK, width, height, NULL);
        return 0;
    }
    if (!bake_image(selected, width, height, pixels)) {
        free(pixels);
        send_reply(WP_STATUS_FALLBACK, width, height, NULL);
        return 0;
    }
    send_reply(WP_STATUS_OK, width, height, pixels);
    free(pixels);
    return 0;
}
