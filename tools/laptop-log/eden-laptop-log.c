/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/*
 * eden-laptop-log.c - Save detailed current/previous boot logs, kernel log,
 * IORegistry attached-device tree, and Desktop screenshots to the EdenOS USB
 * stick's EFI partition (FAT32 volume EDENUSB, serial 0x4544454E).
 *
 * Safety invariant: NEVER writes to the internal NVMe disk or any volume that
 * does not match BOTH the FAT32 BPB label "EDENUSB    " + serial 0x4544454E
 * AND the on-disk markers EFI/BOOT/BOOTX64.EFI + (eden/root.img or kernel).
 *
 * All data collection happens in RAM (/tmp/eden-log-stage) BEFORE mounting
 * EDENUSB. EDENUSB is mounted only long enough to rotate (once per boot),
 * copy the staged files and Desktop screenshots, sync(), and immediately unmount.
 */

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <libproc.h>
#include <limits.h>
#include <notify.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/kext/KextManager.h>

#define EDEN_USB_LABEL                  "EDENUSB    "
#define EDEN_USB_SERIAL                 0x4544454EU
#define EDEN_USB_MOUNT_POINT            "/tmp/eden-usb-esp"
#define EDEN_STAGE_DIR                  "/tmp/eden-log-stage"
#define EDEN_ROTATED_MARKER             "/var/run/eden-laptop-log.rotated"
#define EDEN_MSDOS_MAGIC                0xe4eff301U
#define EDEN_DAEMON_INTERVAL_S          300
#define EDEN_SCREENSHOT_SAVED_NOTIFY    "org.edenos.screenshot.saved"

#ifndef EDEN_USERS_DIR
#define EDEN_USERS_DIR          "/Users"
#endif
#ifndef EDEN_DOCK_LOG_PATH
#define EDEN_DOCK_LOG_PATH      "/tmp/dock.log"
#endif
#ifndef EDEN_SYSTEM_CRASH_DIR
#define EDEN_SYSTEM_CRASH_DIR   "/Library/Logs/DiagnosticReports"
#endif
#ifndef EDEN_ROOT_CRASH_DIR
#define EDEN_ROOT_CRASH_DIR     "/var/root/Library/Logs/DiagnosticReports"
#endif

/* Mirrors Kernel/Extensions/msdosfs/msdosfs.kextproj/msdosfs.kmodproj/msdosfsmount.h */
struct eden_msdosfs_args {
    char *fspec;
    uid_t uid;
    gid_t gid;
    mode_t mask;
    uint32_t flags;
    uint32_t magic;
    int32_t secondsWest;
    uint8_t label[64];
};

static bool
check_fat32_edenusb(const char *raw_dev)
{
    int fd = open(raw_dev, O_RDONLY);
    if (fd < 0)
        return false;

    uint8_t sec[512];
    ssize_t n = pread(fd, sec, sizeof(sec), 0);
    close(fd);
    if (n != (ssize_t)sizeof(sec))
        return false;

    /* Boot sector signature 0x55 0xAA */
    if (sec[510] != 0x55 || sec[511] != 0xAA)
        return false;

    /* FAT32 filesystem type string at offset 0x52 (8 bytes) */
    if (memcmp(sec + 0x52, "FAT32   ", 8) != 0)
        return false;

    /* FAT32 volume serial at offset 0x43 (little-endian uint32) */
    uint32_t serial = (uint32_t)sec[0x43] |
                      ((uint32_t)sec[0x44] << 8) |
                      ((uint32_t)sec[0x45] << 16) |
                      ((uint32_t)sec[0x46] << 24);
    if (serial != EDEN_USB_SERIAL)
        return false;

    /* FAT32 volume label at offset 0x47 (11 bytes, space-padded) */
    if (memcmp(sec + 0x47, EDEN_USB_LABEL, 11) != 0)
        return false;

    return true;
}

static char s_cached_raw_dev[64];
static char s_cached_blk_dev[64];

static bool
is_rdisk_slice_name(const char *name)
{
    /* Match "rdisk<digits>s<digits>" only. */
    if (strncmp(name, "rdisk", 5) != 0)
        return false;
    const char *p = name + 5;
    if (*p < '0' || *p > '9')
        return false;
    while (*p >= '0' && *p <= '9')
        p++;
    if (*p != 's')
        return false;
    p++;
    if (*p < '0' || *p > '9')
        return false;
    while (*p >= '0' && *p <= '9')
        p++;
    return *p == '\0';
}

static bool
find_edenusb_device(char *blk_dev, size_t blk_sz)
{
    /* Fast path: re-validate the previously discovered EDENUSB slice. */
    if (s_cached_raw_dev[0] != '\0' && check_fat32_edenusb(s_cached_raw_dev)) {
        snprintf(blk_dev, blk_sz, "%s", s_cached_blk_dev);
        return true;
    }
    s_cached_raw_dev[0] = '\0';
    s_cached_blk_dev[0] = '\0';

    /* Enumerate only existing /dev/rdisk*s* nodes instead of probing 128 fixed paths. */
    DIR *dir = opendir("/dev");
    if (!dir)
        return false;

    struct dirent *de;
    bool found = false;
    while ((de = readdir(dir)) != NULL) {
        if (!is_rdisk_slice_name(de->d_name))
            continue;
        char raw_path[64];
        snprintf(raw_path, sizeof(raw_path), "/dev/%s", de->d_name);
        if (check_fat32_edenusb(raw_path)) {
            /* Strip leading 'r' ("rdiskXsY" -> "/dev/diskXsY"). */
            snprintf(blk_dev, blk_sz, "/dev/%s", de->d_name + 1);
            snprintf(s_cached_raw_dev, sizeof(s_cached_raw_dev), "%s", raw_path);
            snprintf(s_cached_blk_dev, sizeof(s_cached_blk_dev), "%s", blk_dev);
            found = true;
            break;
        }
    }
    closedir(dir);
    return found;
}

static int
run_cmd(const char *path, char *const argv[], const char *stdout_path)
{
    pid_t pid = fork();
    if (pid < 0)
        return -1;
    if (pid == 0) {
        if (stdout_path) {
            int fd = open(stdout_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd < 0)
                _exit(127);
            dup2(fd, STDOUT_FILENO);
            close(fd);
        }
        execv(path, argv);
        _exit(127);
    }
    int status = 0;
    if (waitpid(pid, &status, 0) < 0)
        return -1;
    return (WIFEXITED(status) && WEXITSTATUS(status) == 0) ? 0 : -1;
}

/*
 * Run a helper command with a bounded timeout (ms) and append its stdout+stderr
 * to `fp` (capped at `max_bytes`). Prevents any slow/stuck command from blocking
 * snapshot generation.
 */
static void
run_cmd_to_fp(FILE *fp, const char *path, char *const argv[],
              int timeout_ms, size_t max_bytes)
{
    int pfd[2];
    if (pipe(pfd) != 0) {
        fprintf(fp, "(pipe failed: %s)\n", strerror(errno));
        return;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        fprintf(fp, "(fork failed: %s)\n", strerror(errno));
        return;
    }

    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        dup2(pfd[1], STDERR_FILENO);
        close(pfd[1]);
        execv(path, argv);
        _exit(127);
    }

    close(pfd[1]);
    int fl = fcntl(pfd[0], F_GETFL, 0);
    if (fl >= 0)
        fcntl(pfd[0], F_SETFL, fl | O_NONBLOCK);

    size_t written = 0;
    bool truncated = false;
    bool child_done = false;
    int status = 0;
    char buf[4096];
    struct timespec start_ts;
    clock_gettime(CLOCK_MONOTONIC, &start_ts);

    for (;;) {
        struct timespec now_ts;
        clock_gettime(CLOCK_MONOTONIC, &now_ts);
        int64_t elapsed_ms = (int64_t)(now_ts.tv_sec - start_ts.tv_sec) * 1000LL +
                             (int64_t)(now_ts.tv_nsec - start_ts.tv_nsec) / 1000000LL;
        if (elapsed_ms >= timeout_ms)
            break;
        int rem_ms = (int)(timeout_ms - elapsed_ms);
        if (rem_ms > 200)
            rem_ms = 200;

        struct pollfd pf;
        pf.fd = pfd[0];
        pf.events = POLLIN | POLLHUP;
        pf.revents = 0;
        int pr = poll(&pf, 1, rem_ms);
        if (pr > 0 && (pf.revents & (POLLIN | POLLHUP | POLLERR))) {
            ssize_t n;
            while ((n = read(pfd[0], buf, sizeof(buf))) > 0) {
                if (written < max_bytes) {
                    size_t to_write = (size_t)n;
                    if (written + to_write > max_bytes) {
                        to_write = max_bytes - written;
                        truncated = true;
                    }
                    fwrite(buf, 1, to_write, fp);
                    written += to_write;
                } else {
                    truncated = true;
                }
            }
            if (n == 0) {
                if (waitpid(pid, &status, 0) == pid)
                    child_done = true;
                break;
            }
        }

        if (!child_done) {
            pid_t r = waitpid(pid, &status, WNOHANG);
            if (r == pid) {
                child_done = true;
                /* Drain any remaining buffered bytes after exit. */
                ssize_t n;
                while ((n = read(pfd[0], buf, sizeof(buf))) > 0) {
                    if (written < max_bytes) {
                        size_t to_write = (size_t)n;
                        if (written + to_write > max_bytes) {
                            to_write = max_bytes - written;
                            truncated = true;
                        }
                        fwrite(buf, 1, to_write, fp);
                        written += to_write;
                    } else {
                        truncated = true;
                    }
                }
                break;
            }
        }

    }

    close(pfd[0]);

    if (!child_done) {
        kill(pid, SIGKILL);
        waitpid(pid, &status, 0);
        fprintf(fp, "\n(command %s timed out after %d ms)\n", path, timeout_ms);
    } else if (truncated) {
        fprintf(fp, "\n(output truncated at %zu bytes)\n", max_bytes);
    } else if (written == 0 && WIFEXITED(status) && WEXITSTATUS(status) != 0) {
        fprintf(fp, "(%s exited with status %d)\n", path, WEXITSTATUS(status));
    }
}

static bool
copy_file_sync(const char *src_path, const char *dst_path)
{
    int in_fd = open(src_path, O_RDONLY);
    if (in_fd < 0)
        return false;

    int out_fd = open(dst_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out_fd < 0) {
        close(in_fd);
        return false;
    }

    char buf[16384];
    ssize_t n;
    bool ok = true;
    while ((n = read(in_fd, buf, sizeof(buf))) > 0) {
        ssize_t off = 0;
        while (off < n) {
            ssize_t w = write(out_fd, buf + off, (size_t)(n - off));
            if (w <= 0) {
                ok = false;
                break;
            }
            off += w;
        }
        if (!ok)
            break;
    }
    if (n < 0)
        ok = false;

    fsync(out_fd);
    close(out_fd);
    close(in_fd);
    return ok;
}

static char *s_kmsg_buf = NULL;

static void
save_kernel_log(const char *dst_path)
{
    const size_t cap = (1U << 20);
    if (!s_kmsg_buf)
        s_kmsg_buf = (char *)malloc(cap);
    if (s_kmsg_buf) {
        int len = proc_kmsgbuf(s_kmsg_buf, (uint32_t)cap);
        if (len > 0) {
            int fd = open(dst_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd >= 0) {
                size_t off = 0;
                size_t total = (size_t)len;
                while (off < total) {
                    if (s_kmsg_buf[off] == '\0') {
                        off++;
                        continue;
                    }
                    size_t chunk = off;
                    while (chunk < total && s_kmsg_buf[chunk] != '\0')
                        chunk++;
                    ssize_t w = write(fd, s_kmsg_buf + off, chunk - off);
                    if (w <= 0)
                        break;
                    off = chunk;
                }
                close(fd);
                return;
            }
        }
    }

    /* Fallback: /sbin/dmesg */
    char *argv[] = { (char *)"dmesg", NULL };
    run_cmd("/sbin/dmesg", argv, dst_path);
}

static void
print_cf_value(FILE *fp, CFTypeRef val, int depth)
{
    if (!val) {
        fputs("<null>", fp);
        return;
    }

    CFTypeID tid = CFGetTypeID(val);
    if (tid == CFStringGetTypeID()) {
        char buf[256];
        if (CFStringGetCString((CFStringRef)val, buf, sizeof(buf),
                               kCFStringEncodingUTF8)) {
            fprintf(fp, "\"%s\"", buf);
        } else {
            fputs("\"<cfstring>\"", fp);
        }
    } else if (tid == CFNumberGetTypeID()) {
        long long n = 0;
        if (CFNumberGetValue((CFNumberRef)val, kCFNumberLongLongType, &n)) {
            fprintf(fp, "%lld (0x%llx)", n, (unsigned long long)n);
        } else {
            fputs("<cfnumber>", fp);
        }
    } else if (tid == CFBooleanGetTypeID()) {
        fputs(CFBooleanGetValue((CFBooleanRef)val) ? "true" : "false", fp);
    } else if (tid == CFDataGetTypeID()) {
        CFIndex dlen = CFDataGetLength((CFDataRef)val);
        const uint8_t *bytes = CFDataGetBytePtr((CFDataRef)val);
        if (dlen == 4 && bytes) {
            uint32_t v = (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
                         ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
            fprintf(fp, "<4B 0x%08x>", v);
        } else if (dlen == 8 && bytes) {
            uint64_t v = 0;
            for (int i = 0; i < 8; i++)
                v |= ((uint64_t)bytes[i] << (i * 8));
            fprintf(fp, "<8B 0x%016llx>", (unsigned long long)v);
        } else if (dlen > 0 && dlen <= 64 && bytes) {
            bool printable = true;
            for (CFIndex i = 0; i < dlen; i++) {
                if (bytes[i] == 0)
                    break;
                if (bytes[i] < 0x20 || bytes[i] > 0x7e) {
                    printable = false;
                    break;
                }
            }
            if (printable) {
                fprintf(fp, "\"%.*s\"", (int)dlen, (const char *)bytes);
            } else {
                fprintf(fp, "<%ldB ", (long)dlen);
                CFIndex lim = dlen < 16 ? dlen : 16;
                for (CFIndex i = 0; i < lim; i++)
                    fprintf(fp, "%02x", bytes[i]);
                if (dlen > lim)
                    fputs("...", fp);
                fputc('>', fp);
            }
        } else {
            fprintf(fp, "<%ldB data>", (long)dlen);
        }
    } else if (tid == CFArrayGetTypeID()) {
        CFIndex cnt = CFArrayGetCount((CFArrayRef)val);
        if (depth >= 2) {
            fprintf(fp, "[array:%ld]", (long)cnt);
            return;
        }
        fputc('[', fp);
        CFIndex lim = cnt < 8 ? cnt : 8;
        for (CFIndex i = 0; i < lim; i++) {
            if (i > 0)
                fputs(", ", fp);
            print_cf_value(fp, CFArrayGetValueAtIndex((CFArrayRef)val, i), depth + 1);
        }
        if (cnt > lim)
            fprintf(fp, ", ...(+%ld)", (long)(cnt - lim));
        fputc(']', fp);
    } else if (tid == CFDictionaryGetTypeID()) {
        CFIndex cnt = CFDictionaryGetCount((CFDictionaryRef)val);
        fprintf(fp, "{dict:%ld}", (long)cnt);
    } else {
        fputs("<cftype>", fp);
    }
}

static void
print_cf_prop(FILE *fp, CFDictionaryRef props, const char *key_cstr)
{
    CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault, key_cstr,
                                                kCFStringEncodingUTF8);
    if (!key)
        return;
    CFTypeRef val = CFDictionaryGetValue(props, key);
    CFRelease(key);
    if (!val)
        return;

    CFTypeID tid = CFGetTypeID(val);
    if (tid == CFStringGetTypeID()) {
        char buf[128];
        if (CFStringGetCString((CFStringRef)val, buf, sizeof(buf),
                               kCFStringEncodingUTF8)) {
            fprintf(fp, " %s=\"%s\"", key_cstr, buf);
        }
    } else if (tid == CFNumberGetTypeID()) {
        long long n = 0;
        if (CFNumberGetValue((CFNumberRef)val, kCFNumberLongLongType, &n)) {
            fprintf(fp, " %s=0x%llx", key_cstr, (unsigned long long)n);
        }
    } else if (tid == CFDataGetTypeID()) {
        CFIndex dlen = CFDataGetLength((CFDataRef)val);
        const uint8_t *bytes = CFDataGetBytePtr((CFDataRef)val);
        if (dlen == 4 && bytes) {
            uint32_t v = (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
                         ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
            fprintf(fp, " %s=0x%08x", key_cstr, v);
        } else if (dlen > 0 && dlen <= 32 && bytes) {
            bool printable = true;
            for (CFIndex i = 0; i < dlen; i++) {
                if (bytes[i] == 0)
                    break;
                if (bytes[i] < 0x20 || bytes[i] > 0x7e) {
                    printable = false;
                    break;
                }
            }
            if (printable)
                fprintf(fp, " %s=\"%.*s\"", key_cstr, (int)dlen, (const char *)bytes);
        }
    }
}

struct cf_dump_ctx {
    FILE *fp;
    const char *indent;
};

static void
dump_dict_entry_cb(const void *key, const void *value, void *context)
{
    struct cf_dump_ctx *ctx = (struct cf_dump_ctx *)context;
    char kbuf[128] = "<non-string>";
    if (key && CFGetTypeID((CFTypeRef)key) == CFStringGetTypeID()) {
        CFStringGetCString((CFStringRef)key, kbuf, sizeof(kbuf),
                           kCFStringEncodingUTF8);
    }
    fprintf(ctx->fp, "%s%s = ", ctx->indent, kbuf);
    print_cf_value(ctx->fp, (CFTypeRef)value, 0);
    fputc('\n', ctx->fp);
}

static void
dump_cf_dict_all(FILE *fp, CFDictionaryRef dict, const char *indent)
{
    if (!dict)
        return;
    struct cf_dump_ctx ctx = { fp, indent };
    CFDictionaryApplyFunction(dict, dump_dict_entry_cb, &ctx);
}

static void
dump_ioreg_node(FILE *fp, io_registry_entry_t entry, int depth)
{
    if (depth > 24)
        return;

    io_name_t name = {0};
    io_name_t cls = {0};
    IORegistryEntryGetName(entry, name);
    IOObjectGetClass(entry, cls);

    for (int i = 0; i < depth; i++)
        fputs("  ", fp);
    fprintf(fp, "+- %s <%s>", name, cls);

    CFMutableDictionaryRef props = NULL;
    if (IORegistryEntryCreateCFProperties(entry, &props, kCFAllocatorDefault, 0) ==
            KERN_SUCCESS &&
        props != NULL) {
        static const char *const kKeys[] = {
            "IOName", "compatible", "vendor-id", "device-id",
            "idVendor", "idProduct", "Product", "Transport",
            "PrimaryUsagePage", "PrimaryUsage", "BSD Name",
            "acpi-path", "IOProviderClass",
            "backlight-method", "backlight-level-range", "backlight-level",
            "backlight-pwm-controller", "backlight-pwm-ctl", "backlight-pwm-freq",
            "backlight-pwm-duty", "backlight-pwm-min-duty",
            "backlight-pwm0-ctl", "backlight-pwm0-freq", "backlight-pwm0-duty",
            "backlight-pwm1-ctl", "backlight-pwm1-freq", "backlight-pwm1-duty",
            "backlight-south-chicken1", "backlight-acpi-bcl-count",
            "backlight-acpi-min-value", "backlight-acpi-max-value",
            "backlight-acpi-bqc", "backlight-acpi-notify", NULL
        };
        for (int k = 0; kKeys[k] != NULL; k++)
            print_cf_prop(fp, props, kKeys[k]);
        CFRelease(props);
    }
    fputc('\n', fp);

    io_iterator_t iter = IO_OBJECT_NULL;
    if (IORegistryEntryGetChildIterator(entry, kIOServicePlane, &iter) == KERN_SUCCESS) {
        io_registry_entry_t child;
        while ((child = IOIteratorNext(iter)) != IO_OBJECT_NULL) {
            dump_ioreg_node(fp, child, depth + 1);
            IOObjectRelease(child);
        }
        IOObjectRelease(iter);
    }
}

static void
save_devices_log(const char *dst_path)
{
    FILE *fp = fopen(dst_path, "w");
    if (!fp)
        return;

    io_registry_entry_t root = IORegistryGetRootEntry(kIOMasterPortDefault);
    if (root != IO_OBJECT_NULL) {
        dump_ioreg_node(fp, root, 0);
        IOObjectRelease(root);
    } else {
        fprintf(fp, "(IORegistryGetRootEntry failed)\n");
    }

    fflush(fp);
    fsync(fileno(fp));
    fclose(fp);
}

static bool
is_interesting_service(const char *name, const char *cls)
{
    static const char *const kPatterns[] = {
        "IOResources", "DesignWare", "I2C", "HID", "PS2", "XHCI",
        "USB", "Framebuffer", "Display", "Graphics", "NVMe", "ACPI",
        "Touch", "Keyboard", "Mouse", "Pointer", "LPSS", "Backlight", NULL
    };
    for (int i = 0; kPatterns[i] != NULL; i++) {
        if (strstr(name, kPatterns[i]) != NULL || strstr(cls, kPatterns[i]) != NULL)
            return true;
    }
    return false;
}

static void
dump_interesting_ioreg(FILE *fp, io_registry_entry_t entry, int depth, int *count)
{
    if (depth > 24 || *count >= 120)
        return;

    io_name_t name = {0};
    io_name_t cls = {0};
    IORegistryEntryGetName(entry, name);
    IOObjectGetClass(entry, cls);

    if (is_interesting_service(name, cls)) {
        (*count)++;
        fprintf(fp, "[%s <%s>]\n", name, cls);
        CFMutableDictionaryRef props = NULL;
        if (IORegistryEntryCreateCFProperties(entry, &props, kCFAllocatorDefault, 0) ==
                KERN_SUCCESS &&
            props != NULL) {
            dump_cf_dict_all(fp, props, "  ");
            CFRelease(props);
        }
    }

    io_iterator_t iter = IO_OBJECT_NULL;
    if (IORegistryEntryGetChildIterator(entry, kIOServicePlane, &iter) == KERN_SUCCESS) {
        io_registry_entry_t child;
        while ((child = IOIteratorNext(iter)) != IO_OBJECT_NULL) {
            dump_interesting_ioreg(fp, child, depth + 1, count);
            IOObjectRelease(child);
        }
        IOObjectRelease(iter);
    }
}

static void
write_sysctl_str(FILE *fp, const char *name)
{
    char buf[1024];
    size_t sz = sizeof(buf) - 1;
    if (sysctlbyname(name, buf, &sz, NULL, 0) == 0) {
        buf[sz] = '\0';
        /* Trim trailing newlines for cleaner single-line formatting. */
        while (sz > 0 && (buf[sz - 1] == '\n' || buf[sz - 1] == '\r'))
            buf[--sz] = '\0';
        fprintf(fp, "  %s = %s\n", name, buf);
    }
}

static void
write_sysctl_u64(FILE *fp, const char *name)
{
    uint64_t val = 0;
    size_t sz = sizeof(val);
    if (sysctlbyname(name, &val, &sz, NULL, 0) == 0) {
        if (sz == 4) {
            uint32_t v32 = 0;
            size_t sz32 = sizeof(v32);
            if (sysctlbyname(name, &v32, &sz32, NULL, 0) == 0)
                val = v32;
        }
        fprintf(fp, "  %s = %llu (0x%llx)\n",
                name, (unsigned long long)val, (unsigned long long)val);
    }
}

#define EDEN_CRASH_REPORT_LIMIT 12
#define EDEN_CRASH_REPORT_HEAD_BYTES 16384
#define EDEN_DOCK_LOG_TAIL_BYTES 16384

struct eden_crash_report_dir {
    int fd;
    char path[PATH_MAX];
};

struct eden_crash_report {
    size_t dir_index;
    char name[256];
    char path[PATH_MAX];
    off_t size;
    time_t mtime;
};

struct eden_crash_report_list {
    struct eden_crash_report *items;
    size_t count;
    size_t capacity;
    struct eden_crash_report_dir *dirs;
    size_t dir_count;
    size_t dir_capacity;
};

static void
dump_fd_head(FILE *fp, int fd, size_t max_bytes)
{
    char buf[4096];
    size_t total = 0;
    ssize_t n;
    while (total < max_bytes && (n = read(fd, buf, sizeof(buf))) > 0) {
        size_t take = (size_t)n;
        if (total + take > max_bytes)
            take = max_bytes - total;
        fwrite(buf, 1, take, fp);
        total += take;
    }
    if (total >= max_bytes && read(fd, buf, 1) > 0)
        fprintf(fp, "\n  ... (truncated at %zu bytes)\n", max_bytes);
    else if (total > 0)
        fputc('\n', fp);
}

static void
dump_fd_tail(FILE *fp, int fd, size_t max_bytes)
{
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size == 0)
        return;

    off_t start = 0;
    if ((size_t)st.st_size > max_bytes) {
        start = st.st_size - (off_t)max_bytes;
        fprintf(fp, "  ... (showing last %zu of %lld bytes)\n",
                max_bytes, (long long)st.st_size);
    }
    if (start > 0 && lseek(fd, start, SEEK_SET) < 0)
        return;

    char buf[4096];
    ssize_t n;
    while ((n = read(fd, buf, sizeof(buf))) > 0)
        fwrite(buf, 1, (size_t)n, fp);
    fputc('\n', fp);
}

static void
dump_file_tail(FILE *fp, const char *path, size_t max_bytes)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return;
    dump_fd_tail(fp, fd, max_bytes);
    close(fd);
}

static void
crash_report_list_free(struct eden_crash_report_list *list)
{
    for (size_t i = 0; i < list->dir_count; i++) {
        if (list->dirs[i].fd >= 0)
            close(list->dirs[i].fd);
    }
    free(list->dirs);
    free(list->items);
    list->dirs = NULL;
    list->items = NULL;
    list->dir_count = 0;
    list->dir_capacity = 0;
    list->count = 0;
    list->capacity = 0;
}

static int
crash_report_list_add_dir(struct eden_crash_report_list *list, int fd, const char *path)
{
    if (list->dir_count == list->dir_capacity) {
        size_t cap = list->dir_capacity ? list->dir_capacity * 2 : 8;
        struct eden_crash_report_dir *dirs = realloc(list->dirs, cap * sizeof(*dirs));
        if (!dirs)
            return -1;
        list->dirs = dirs;
        list->dir_capacity = cap;
    }

    int n = snprintf(list->dirs[list->dir_count].path,
                     sizeof(list->dirs[list->dir_count].path), "%s", path);
    if (n <= 0 || (size_t)n >= sizeof(list->dirs[list->dir_count].path))
        return -1;
    list->dirs[list->dir_count].fd = fd;
    return (int)list->dir_count++;
}

static bool
crash_report_list_add(struct eden_crash_report_list *list, int dir_index,
                      const char *dir_label, const char *name, const struct stat *st)
{
    if (list->count == list->capacity) {
        size_t cap = list->capacity ? list->capacity * 2 : 16;
        struct eden_crash_report *items = realloc(list->items, cap * sizeof(*items));
        if (!items)
            return false;
        list->items = items;
        list->capacity = cap;
    }

    struct eden_crash_report *report = &list->items[list->count];
    int n = snprintf(report->name, sizeof(report->name), "%s", name);
    if (n <= 0 || (size_t)n >= sizeof(report->name))
        return false;
    n = snprintf(report->path, sizeof(report->path), "%s/%s", dir_label, name);
    if (n <= 0 || (size_t)n >= sizeof(report->path))
        return false;
    report->dir_index = (size_t)dir_index;
    report->size = st->st_size;
    report->mtime = st->st_mtime;
    list->count++;
    return true;
}

static void
collect_crash_reports_fd(FILE *fp, int dir_fd, const char *dir_label,
                         struct eden_crash_report_list *list)
{
    int scan_fd = dup(dir_fd);
    if (scan_fd < 0) {
        close(dir_fd);
        return;
    }
    DIR *dir = fdopendir(scan_fd);
    if (!dir) {
        close(scan_fd);
        close(dir_fd);
        return;
    }

    int dir_index = -1;
    int found = 0;
    struct dirent *de;
    while ((de = readdir(dir)) != NULL) {
        if (de->d_name[0] == '.')
            continue;
        int fd = openat(dirfd(dir), de->d_name, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
        if (fd < 0)
            continue;
        struct stat st;
        if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
            close(fd);
            continue;
        }
        close(fd);

        if (dir_index < 0) {
            dir_index = crash_report_list_add_dir(list, dir_fd, dir_label);
            if (dir_index < 0) {
                close(dir_fd);
                closedir(dir);
                return;
            }
        }
        if (!crash_report_list_add(list, dir_index, dir_label, de->d_name, &st))
            continue;
        found++;
    }
    closedir(dir);

    if (found == 0) {
        if (dir_index < 0)
            close(dir_fd);
        fprintf(fp, "  %s: (none)\n", dir_label);
    }
}

static void
collect_crash_reports_path(FILE *fp, const char *dir_path,
                           struct eden_crash_report_list *list)
{
    int fd = open(dir_path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    if (fd < 0)
        return;
    collect_crash_reports_fd(fp, fd, dir_path, list);
}

static int
open_nofollow_subdir(int dir_fd, const char *name)
{
    return openat(dir_fd, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
}

static void
collect_crash_reports_all_users(FILE *fp, struct eden_crash_report_list *list)
{
    collect_crash_reports_path(fp, EDEN_SYSTEM_CRASH_DIR, list);
    collect_crash_reports_path(fp, EDEN_ROOT_CRASH_DIR, list);

    int users_fd = open(EDEN_USERS_DIR, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
    if (users_fd < 0) {
        fprintf(fp, "  %s: (unavailable: %s)\n", EDEN_USERS_DIR, strerror(errno));
        return;
    }
    DIR *users = fdopendir(users_fd);
    if (!users) {
        fprintf(fp, "  %s: (unavailable: %s)\n", EDEN_USERS_DIR, strerror(errno));
        close(users_fd);
        return;
    }

    int scanned = 0;
    struct dirent *de;
    while ((de = readdir(users)) != NULL) {
        if (de->d_name[0] == '.')
            continue;
        struct stat st;
        if (fstatat(dirfd(users), de->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0 ||
            !S_ISDIR(st.st_mode))
            continue;

        int user_fd = openat(dirfd(users), de->d_name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
        if (user_fd < 0)
            continue;
        int library_fd = open_nofollow_subdir(user_fd, "Library");
        int logs_fd = library_fd >= 0 ? open_nofollow_subdir(library_fd, "Logs") : -1;
        int reports_fd = logs_fd >= 0 ? open_nofollow_subdir(logs_fd, "DiagnosticReports") : -1;
        if (reports_fd >= 0) {
            char crash_dir[PATH_MAX];
            int n = snprintf(crash_dir, sizeof(crash_dir),
                             "%s/%s/Library/Logs/DiagnosticReports",
                             EDEN_USERS_DIR, de->d_name);
            if (n > 0 && (size_t)n < sizeof(crash_dir))
                collect_crash_reports_fd(fp, reports_fd, crash_dir, list);
            else
                close(reports_fd);
        }
        if (logs_fd >= 0)
            close(logs_fd);
        if (library_fd >= 0)
            close(library_fd);
        close(user_fd);
        scanned++;
    }
    closedir(users);

    if (scanned == 0)
        fprintf(fp, "  %s: (no user folders)\n", EDEN_USERS_DIR);
}

static int
compare_crash_reports(const void *a, const void *b)
{
    const struct eden_crash_report *ra = a;
    const struct eden_crash_report *rb = b;
    if (ra->mtime > rb->mtime)
        return -1;
    if (ra->mtime < rb->mtime)
        return 1;
    return strcmp(ra->path, rb->path);
}

static void
dump_crash_reports_all_users(FILE *fp, int *dumped_count)
{
    struct eden_crash_report_list list = {0};
    collect_crash_reports_all_users(fp, &list);
    if (list.count > 1)
        qsort(list.items, list.count, sizeof(*list.items), compare_crash_reports);

    for (size_t i = 0; i < list.count; i++) {
        struct eden_crash_report *report = &list.items[i];
        fprintf(fp, "--- CRASH REPORT: %s (size=%lld bytes, mtime=%ld) ---\n",
                report->path, (long long)report->size, (long)report->mtime);
        if (i < EDEN_CRASH_REPORT_LIMIT) {
            if (report->dir_index >= list.dir_count) {
                fprintf(fp, "  (unreadable crash report)\n");
                continue;
            }
            int fd = openat(list.dirs[report->dir_index].fd, report->name,
                            O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
            if (fd >= 0) {
                struct stat st;
                if (fstat(fd, &st) == 0 && S_ISREG(st.st_mode)) {
                    dump_fd_head(fp, fd, EDEN_CRASH_REPORT_HEAD_BYTES);
                    (*dumped_count)++;
                } else {
                    fprintf(fp, "  (unreadable crash report)\n");
                }
                close(fd);
            } else {
                fprintf(fp, "  (unreadable crash report)\n");
            }
        } else {
            fprintf(fp, "  (content omitted; crash report cap reached)\n");
        }
    }
    crash_report_list_free(&list);
}

static void
dump_dock_log(FILE *fp)
{
    fprintf(fp, "--- %s (tail) ---\n", EDEN_DOCK_LOG_PATH);
    int fd = open(EDEN_DOCK_LOG_PATH, O_RDONLY | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) {
        fprintf(fp, "  %s: (none)\n", EDEN_DOCK_LOG_PATH);
        return;
    }
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size == 0) {
        close(fd);
        fprintf(fp, "  %s: (none)\n", EDEN_DOCK_LOG_PATH);
        return;
    }
    dump_fd_tail(fp, fd, EDEN_DOCK_LOG_TAIL_BYTES);
    close(fd);
}

static void
dump_var_logs(FILE *fp)
{
    DIR *dir = opendir("/var/log");
    if (!dir) {
        fprintf(fp, "  /var/log: (unavailable: %s)\n", strerror(errno));
        return;
    }

    struct dirent *de;
    int dumped = 0;
    while ((de = readdir(dir)) != NULL) {
        if (de->d_name[0] == '.')
            continue;
        char full[512];
        snprintf(full, sizeof(full), "/var/log/%s", de->d_name);
        struct stat st;
        if (stat(full, &st) != 0 || !S_ISREG(st.st_mode))
            continue;
        fprintf(fp, "--- /var/log/%s (size=%lld bytes) ---\n",
                de->d_name, (long long)st.st_size);
        if (st.st_size > 0 && dumped < 8) {
            dump_file_tail(fp, full, 8192);
            dumped++;
        }
    }
    closedir(dir);
}

static void
dump_mounts(FILE *fp)
{
    int count = getfsstat(NULL, 0, MNT_NOWAIT);
    if (count <= 0) {
        fprintf(fp, "  (getfsstat returned %d)\n", count);
        return;
    }
    struct statfs *fs = (struct statfs *)calloc((size_t)count, sizeof(*fs));
    if (!fs)
        return;
    int got = getfsstat(fs, count * (int)sizeof(*fs), MNT_NOWAIT);
    for (int i = 0; i < got; i++) {
        unsigned long long total_mb =
            ((unsigned long long)fs[i].f_blocks * fs[i].f_bsize) / (1024ULL * 1024ULL);
        unsigned long long avail_mb =
            ((unsigned long long)fs[i].f_bavail * fs[i].f_bsize) / (1024ULL * 1024ULL);
        fprintf(fp, "  %-24s on %-24s (%s, flags=0x%x, %llu MiB avail / %llu MiB total)\n",
                fs[i].f_mntfromname, fs[i].f_mntonname, fs[i].f_fstypename,
                fs[i].f_flags, avail_mb, total_mb);
    }
    free(fs);
}

static void
save_current_boot_log(const char *dst_path, const char *blk_dev,
                      unsigned int snapshot_num, const char *klog_stage_path)
{
    FILE *fp = fopen(dst_path, "w");
    if (!fp)
        return;

    struct timeval now = {0};
    gettimeofday(&now, NULL);
    struct tm tm_utc;
    gmtime_r(&now.tv_sec, &tm_utc);
    char time_buf[64];
    strftime(time_buf, sizeof(time_buf), "%Y-%m-%dT%H:%M:%SZ", &tm_utc);

    struct timeval boottime = {0};
    size_t bt_sz = sizeof(boottime);
    long long uptime_s = -1;
    if (sysctlbyname("kern.boottime", &boottime, &bt_sz, NULL, 0) == 0 &&
        now.tv_sec >= boottime.tv_sec) {
        uptime_s = (long long)(now.tv_sec - boottime.tv_sec);
    }

    fprintf(fp, "====================================================================\n");
    fprintf(fp, "EdenOS Boot Diagnostic Log (snapshot #%u)\n", snapshot_num);
    fprintf(fp, "====================================================================\n");
    fprintf(fp, "Timestamp (UTC) : %s (epoch=%ld)\n", time_buf, (long)now.tv_sec);
    fprintf(fp, "Boot time (s)   : %ld\n", (long)boottime.tv_sec);
    fprintf(fp, "Uptime (s)      : %lld\n", uptime_s);
    fprintf(fp, "USB log target  : %s (EDENUSB)\n", blk_dev);
    fputc('\n', fp);

    /* Section 1: System & Kernel Info */
    fprintf(fp, "=== 1. SYSTEM & KERNEL INFO ===\n");
    struct utsname uts;
    if (uname(&uts) == 0) {
        fprintf(fp, "  uname = %s %s %s %s %s\n",
                uts.sysname, uts.nodename, uts.release, uts.version, uts.machine);
    }
    write_sysctl_str(fp, "kern.bootargs");
    write_sysctl_str(fp, "kern.osversion");
    write_sysctl_str(fp, "kern.osrelease");
    write_sysctl_str(fp, "kern.version");
    write_sysctl_str(fp, "hw.model");
    write_sysctl_str(fp, "hw.machine");
    write_sysctl_str(fp, "machdep.cpu.brand_string");
    write_sysctl_u64(fp, "hw.ncpu");
    write_sysctl_u64(fp, "hw.activecpu");
    write_sysctl_u64(fp, "hw.memsize");
    write_sysctl_u64(fp, "hw.physmem");
    write_sysctl_u64(fp, "hw.usermem");
    write_sysctl_u64(fp, "hw.pagesize");
    fputc('\n', fp);

    /* Section 2: Mounted Filesystems */
    fprintf(fp, "=== 2. MOUNTED FILESYSTEMS ===\n");
    dump_mounts(fp);
    fputc('\n', fp);

    /* Section 3: Crash Reports */
    fprintf(fp, "=== 3. CRASH REPORTS (DiagnosticReports) ===\n");
    int dumped_crashes = 0;
    dump_crash_reports_all_users(fp, &dumped_crashes);
    fputc('\n', fp);

    fprintf(fp, "=== 3b. DOCK LOG (tail) ===\n");
    dump_dock_log(fp);
    fputc('\n', fp);

    /* Section 4: Running Processes */
    fprintf(fp, "=== 4. RUNNING PROCESSES (ps aux) ===\n");
    {
        char *ps_argv[] = { (char *)"ps", (char *)"aux", NULL };
        run_cmd_to_fp(fp, "/bin/ps", ps_argv, 3000, 65536);
    }
    fputc('\n', fp);

    /* Section 5: Launchd Services */
    fprintf(fp, "=== 5. LAUNCHD SERVICES (launchctl list) ===\n");
    {
        char *lc_argv[] = { (char *)"launchctl", (char *)"list", NULL };
        run_cmd_to_fp(fp, "/bin/launchctl", lc_argv, 3000, 32768);
    }
    fputc('\n', fp);

    /* Section 6: Key IORegistry Properties (IOResources, I2C, HID, USB, PS2, Display) */
    fprintf(fp, "=== 6. DETAILED IOREGISTRY PROPERTIES (IOResources / I2C / HID / USB / PS2 / Display) ===\n");
    io_registry_entry_t root = IORegistryGetRootEntry(kIOMasterPortDefault);
    if (root != IO_OBJECT_NULL) {
        int node_count = 0;
        dump_interesting_ioreg(fp, root, 0, &node_count);
        fprintf(fp, "(dumped %d matching IORegistry services)\n", node_count);
        IOObjectRelease(root);
    } else {
        fprintf(fp, "(IORegistryGetRootEntry failed)\n");
    }
    fputc('\n', fp);

    /* Section 7: /var/log tails */
    fprintf(fp, "=== 7. /var/log FILES ===\n");
    dump_var_logs(fp);
    fputc('\n', fp);

    /* Section 8: Kernel log snapshot (keeps previous_boot.log self-contained after rotation) */
    fprintf(fp, "=== 8. KERNEL MESSAGE BUFFER SNAPSHOT ===\n");
    dump_file_tail(fp, klog_stage_path, 131072);

    fflush(fp);
    fsync(fileno(fp));
    fclose(fp);
}

static void
rotate_previous_boot_log_once(const char *logs_dir)
{
    struct stat st;
    if (stat(EDEN_ROTATED_MARKER, &st) == 0)
        return;

    char cur_path[256];
    char prev_path[256];
    snprintf(cur_path, sizeof(cur_path), "%s/current_boot.log", logs_dir);
    snprintf(prev_path, sizeof(prev_path), "%s/previous_boot.log", logs_dir);

    if (stat(cur_path, &st) == 0 && S_ISREG(st.st_mode)) {
        unlink(prev_path);
        if (rename(cur_path, prev_path) != 0) {
            /* Fallback copy if FAT32 rename fails for any reason. */
            if (copy_file_sync(cur_path, prev_path))
                unlink(cur_path);
        }
    }

    mkdir("/var/run", 0755);
    int fd = open(EDEN_ROTATED_MARKER, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        const char msg[] = "rotated\n";
        (void)write(fd, msg, sizeof(msg) - 1);
        close(fd);
    }
}

static bool
is_screenshot_png_name(const char *name)
{
    const char prefix[] = "Screenshot ";
    const char suffix[] = ".png";
    size_t plen = sizeof(prefix) - 1;
    size_t slen = sizeof(suffix) - 1;
    size_t len = strlen(name);
    if (len <= plen + slen)
        return false;
    return strncmp(name, prefix, plen) == 0 &&
           strcmp(name + len - slen, suffix) == 0;
}

static int
sync_screenshots_from_dir(const char *desktop_dir, const char *usb_ss_dir)
{
    struct stat dst_dir_st;
    if (lstat(desktop_dir, &dst_dir_st) != 0 || !S_ISDIR(dst_dir_st.st_mode))
        return 0;

    DIR *dir = opendir(desktop_dir);
    if (!dir)
        return 0;

    int copied = 0;
    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL) {
        if (ent->d_name[0] == '.' || !is_screenshot_png_name(ent->d_name))
            continue;

        char src_path[PATH_MAX];
        int sn = snprintf(src_path, sizeof(src_path), "%s/%s", desktop_dir, ent->d_name);
        if (sn <= 0 || (size_t)sn >= sizeof(src_path))
            continue;

        struct stat src_st;
        if (lstat(src_path, &src_st) != 0 || !S_ISREG(src_st.st_mode) || src_st.st_size <= 0)
            continue;

        char dst_path[PATH_MAX];
        int dn = snprintf(dst_path, sizeof(dst_path), "%s/%s", usb_ss_dir, ent->d_name);
        if (dn <= 0 || (size_t)dn >= sizeof(dst_path))
            continue;

        struct stat existing_st;
        if (stat(dst_path, &existing_st) == 0 && S_ISREG(existing_st.st_mode) &&
            existing_st.st_size == src_st.st_size) {
            continue;
        }

        if (mkdir(usb_ss_dir, 0755) != 0 && errno != EEXIST)
            continue;

        if (copy_file_sync(src_path, dst_path))
            copied++;
    }
    closedir(dir);
    return copied;
}

static int
sync_screenshots_to_usb(const char *usb_mount_point)
{
    char usb_ss_dir[PATH_MAX];
    int un = snprintf(usb_ss_dir, sizeof(usb_ss_dir), "%s/Screenshots", usb_mount_point);
    if (un <= 0 || (size_t)un >= sizeof(usb_ss_dir))
        return 0;

    int total_copied = 0;
    DIR *users_dir = opendir(EDEN_USERS_DIR);
    if (users_dir) {
        struct dirent *ent;
        while ((ent = readdir(users_dir)) != NULL) {
            if (ent->d_name[0] == '.')
                continue;
            char user_path[PATH_MAX];
            int pn = snprintf(user_path, sizeof(user_path), "%s/%s", EDEN_USERS_DIR, ent->d_name);
            if (pn <= 0 || (size_t)pn >= sizeof(user_path))
                continue;
            struct stat ust;
            if (lstat(user_path, &ust) != 0 || !S_ISDIR(ust.st_mode))
                continue;
            char desktop_dir[PATH_MAX];
            int dn = snprintf(desktop_dir, sizeof(desktop_dir), "%s/Desktop", user_path);
            if (dn <= 0 || (size_t)dn >= sizeof(desktop_dir))
                continue;
            total_copied += sync_screenshots_from_dir(desktop_dir, usb_ss_dir);
        }
        closedir(users_dir);
    }

    if (strcmp(EDEN_USERS_DIR, "/Users") == 0)
        total_copied += sync_screenshots_from_dir("/var/root/Desktop", usb_ss_dir);

    return total_copied;
}

static bool
mount_edenusb_verified(const char *blk_dev, bool verbose_log)
{
    mkdir(EDEN_USB_MOUNT_POINT, 0700);
    (void)KextManagerLoadKextWithIdentifier(
        CFSTR("com.apple.filesystems.msdosfs"), NULL);

    struct eden_msdosfs_args margs;
    memset(&margs, 0, sizeof(margs));
    margs.fspec = (char *)blk_dev;
    margs.uid = 0;
    margs.gid = 0;
    margs.mask = 0755;
    margs.magic = EDEN_MSDOS_MAGIC;

    if (mount("msdos", EDEN_USB_MOUNT_POINT, 0, &margs) != 0) {
        if (verbose_log) {
            fprintf(stderr, "eden-laptop-log: mount msdos %s failed: %s\n",
                    blk_dev, strerror(errno));
        }
        return false;
    }

    /* Double-check USB stick marker files before writing anything. */
    struct stat st1, st2;
    if (stat(EDEN_USB_MOUNT_POINT "/EFI/BOOT/BOOTX64.EFI", &st1) != 0 ||
        (stat(EDEN_USB_MOUNT_POINT "/eden/root.img", &st2) != 0 &&
         stat(EDEN_USB_MOUNT_POINT "/ravyn/root.img", &st2) != 0 && /* older sticks */
         stat(EDEN_USB_MOUNT_POINT "/System/Library/Kernels/kernel", &st2) != 0)) {
        fprintf(stderr, "eden-laptop-log: %s missing EdenOS USB markers; aborting without write\n",
                blk_dev);
        unmount(EDEN_USB_MOUNT_POINT, 0);
        return false;
    }

    return true;
}

static void
unmount_edenusb(void)
{
    /* Unmount directly in-kernel (avoids spawning /sbin/umount); fall back to
     * /sbin/umount only if unmount() fails. */
    if (unmount(EDEN_USB_MOUNT_POINT, 0) != 0) {
        char *umount_argv[] = { (char *)"umount", (char *)EDEN_USB_MOUNT_POINT, NULL };
        (void)run_cmd("/sbin/umount", umount_argv, NULL);
    }
}

static bool
sync_screenshots_only(bool verbose_log)
{
    char blk_dev[64] = {0};
    if (!find_edenusb_device(blk_dev, sizeof(blk_dev))) {
        if (verbose_log) {
            fprintf(stderr, "eden-laptop-log: EDENUSB volume not found for screenshot sync\n");
        }
        return false;
    }

    if (!mount_edenusb_verified(blk_dev, verbose_log))
        return false;

    int copied = sync_screenshots_to_usb(EDEN_USB_MOUNT_POINT);
    unmount_edenusb();

    if (verbose_log && copied > 0) {
        fprintf(stderr, "eden-laptop-log: synced %d screenshot(s) to %s (EDENUSB/Screenshots)\n",
                copied, blk_dev);
    }
    return true;
}

static bool
take_snapshot(bool wait_for_usb, unsigned int snapshot_num, bool verbose_log)
{
    char blk_dev[64] = {0};
    bool found = false;
    int max_attempts = wait_for_usb ? 6 : 1;
    for (int attempt = 0; attempt < max_attempts; attempt++) {
        if (find_edenusb_device(blk_dev, sizeof(blk_dev))) {
            found = true;
            break;
        }
        if (attempt + 1 < max_attempts)
            sleep(2);
    }

    if (!found) {
        if (verbose_log) {
            fprintf(stderr, "eden-laptop-log: EDENUSB volume not found; refusing to write anywhere else\n");
        }
        return false;
    }

    /* Stage all logs in RAM first so EDENUSB stays mounted for milliseconds only. */
    mkdir(EDEN_STAGE_DIR, 0700);
    const char *stage_klog = EDEN_STAGE_DIR "/kernel.log";
    const char *stage_dlog = EDEN_STAGE_DIR "/devices.log";
    const char *stage_blog = EDEN_STAGE_DIR "/current_boot.log";

    save_kernel_log(stage_klog);
    /* IORegistry attached-device tree is static after boot; dump once per boot
     * instead of walking the entire registry on every periodic snapshot. */
    static bool devices_dumped_once = false;
    if (!devices_dumped_once || access(stage_dlog, R_OK) != 0) {
        save_devices_log(stage_dlog);
        devices_dumped_once = true;
    }
    save_current_boot_log(stage_blog, blk_dev, snapshot_num, stage_klog);

    if (!mount_edenusb_verified(blk_dev, verbose_log))
        return false;

    const char *usb_logs_dir = EDEN_USB_MOUNT_POINT "/eden/logs";
    mkdir(usb_logs_dir, 0755);

    rotate_previous_boot_log_once(usb_logs_dir);

    copy_file_sync(stage_klog, EDEN_USB_MOUNT_POINT "/eden/logs/kernel.log");
    copy_file_sync(stage_dlog, EDEN_USB_MOUNT_POINT "/eden/logs/devices.log");
    copy_file_sync(stage_blog, EDEN_USB_MOUNT_POINT "/eden/logs/current_boot.log");
    (void)sync_screenshots_to_usb(EDEN_USB_MOUNT_POINT);
    unmount_edenusb();

    if (verbose_log) {
        fprintf(stderr, "eden-laptop-log: saved snapshot #%u (current_boot.log, kernel.log, devices.log) to %s (EDENUSB)\n",
                snapshot_num, blk_dev);
    }
    return true;
}

static long long
monotonic_ms(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0;
    return (long long)ts.tv_sec * 1000LL + (long long)(ts.tv_nsec / 1000000L);
}

int
main(int argc, char **argv)
{
    bool immediate = false;
    bool daemon_mode = false;
    bool sync_screenshots_flag = false;
    unsigned int interval_s = EDEN_DAEMON_INTERVAL_S;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--now") == 0) {
            immediate = true;
        } else if (strcmp(argv[i], "--daemon") == 0) {
            daemon_mode = true;
        } else if (strcmp(argv[i], "--sync-screenshots") == 0) {
            sync_screenshots_flag = true;
        } else if (strcmp(argv[i], "--interval") == 0 && i + 1 < argc) {
            unsigned long v = strtoul(argv[++i], NULL, 10);
            if (v >= 5 && v <= 3600)
                interval_s = (unsigned int)v;
        }
    }

    if (sync_screenshots_flag)
        return sync_screenshots_only(true) ? 0 : 1;

    if (!immediate)
        sleep(8);

    unsigned int snapshot_num = 1;
    bool ok = take_snapshot(!immediate, snapshot_num, true);

    if (!daemon_mode)
        return ok ? 0 : 1;

    int notify_fd = -1;
    int notify_tok = 0;
    if (notify_register_file_descriptor(EDEN_SCREENSHOT_SAVED_NOTIFY, &notify_fd, 0,
                                        &notify_tok) == NOTIFY_STATUS_OK &&
        notify_fd >= 0) {
        int fl = fcntl(notify_fd, F_GETFL, 0);
        if (fl >= 0)
            fcntl(notify_fd, F_SETFL, fl | O_NONBLOCK);
    } else {
        notify_fd = -1;
    }

    unsigned int sleep_s = ok ? interval_s : (interval_s < 120u ? interval_s : 120u);
    long long next_snapshot_ms = monotonic_ms() + (long long)sleep_s * 1000LL;

    while (1) {
        if (notify_fd < 0) {
            sleep(sleep_s);
            snapshot_num++;
            bool snap_ok = take_snapshot(false, snapshot_num, snapshot_num <= 2);
            if (snap_ok) {
                sleep_s = interval_s;
            } else if (sleep_s < 120u) {
                unsigned int next_s = sleep_s * 2u;
                sleep_s = (next_s > 120u) ? 120u : next_s;
            }
            continue;
        }

        long long now_ms = monotonic_ms();
        long long rem_ms = next_snapshot_ms - now_ms;
        if (rem_ms <= 0) {
            snapshot_num++;
            bool snap_ok = take_snapshot(false, snapshot_num, snapshot_num <= 2);
            if (snap_ok) {
                sleep_s = interval_s;
            } else if (sleep_s < 120u) {
                unsigned int next_s = sleep_s * 2u;
                sleep_s = (next_s > 120u) ? 120u : next_s;
            }
            next_snapshot_ms = monotonic_ms() + (long long)sleep_s * 1000LL;
            continue;
        }

        int wait_ms = (rem_ms > INT_MAX) ? INT_MAX : (int)rem_ms;
        struct pollfd pfd;
        pfd.fd = notify_fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int rc = poll(&pfd, 1, wait_ms);
        if (rc > 0 && (pfd.revents & POLLIN)) {
            int drain_tok = 0;
            while (read(notify_fd, &drain_tok, sizeof(drain_tok)) > 0) {
                /* Drain queued notifications. */
            }
            (void)sync_screenshots_only(true);
        }
    }
}
