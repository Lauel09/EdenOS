/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * diskarbitrationd - Disk Arbitration LaunchDaemon for EdenOS.
 * Tracks /dev/disk* + IOKit IOMedia + getfsstat(2) mount state, handles
 * mount/unmount/eject/claim requests, and broadcasts DiskAppeared,
 * DiskDescriptionChanged, and DiskDisappeared events to DASession clients.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <DiskArbitration/DiskArbitration.h>
#include <DiskArbitration/DAProtocol.h>
#include <DiskArbitration/DADiskProbe.h>

#include <errno.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

extern kern_return_t bootstrap_check_in(mach_port_t bp, const char *service_name, mach_port_t *sp);

#define MAX_SUBSCRIBERS 64
#define MAX_CLAIMS      64

static volatile sig_atomic_t g_running = 1;
static CFDictionaryRef g_disks = NULL;
static int g_subs[MAX_SUBSCRIBERS];
static size_t g_sub_count = 0;

typedef struct {
    char bsd[64];
} da_claim_t;
static da_claim_t g_claims[MAX_CLAIMS];
static size_t g_claim_count = 0;

static void handle_sig(int sig) {
    (void)sig;
    g_running = 0;
}

static void send_plist_frame(int fd, uint32_t type, uint32_t req_id, CFPropertyListRef pl) {
    CFDataRef data = pl ? da_serialize_plist(pl) : NULL;
    const void *bytes = data ? CFDataGetBytePtr(data) : NULL;
    uint32_t len = data ? (uint32_t)CFDataGetLength(data) : 0;
    (void)da_send_frame(fd, type, req_id, bytes, len);
    if (data) CFRelease(data);
}

static void broadcast_event(uint32_t evt_type,
                            CFStringRef bsd_name,
                            CFDictionaryRef desc,
                            CFArrayRef changed_keys) {
    if (g_sub_count == 0 || !bsd_name || !desc) return;

    CFDictionaryRef wire = da_desc_to_wire(desc);
    if (!wire) return;

    CFMutableDictionaryRef evt = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 3,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(evt, CFSTR("bsd"), bsd_name);
    CFDictionarySetValue(evt, CFSTR("desc"), wire);
    if (changed_keys) {
        CFDictionarySetValue(evt, CFSTR("keys"), changed_keys);
    }
    CFRelease(wire);

    CFDataRef data = da_serialize_plist(evt);
    CFRelease(evt);
    if (!data) return;

    const void *bytes = CFDataGetBytePtr(data);
    uint32_t len = (uint32_t)CFDataGetLength(data);

    size_t i = 0;
    while (i < g_sub_count) {
        if (da_send_frame(g_subs[i], evt_type, 0, bytes, len) != 0) {
            close(g_subs[i]);
            g_subs[i] = g_subs[g_sub_count - 1];
            g_sub_count--;
        } else {
            i++;
        }
    }
    CFRelease(data);
}

static void refresh_and_broadcast(bool emit_events) {
    CFDictionaryRef fresh = da_probe_all_disks();
    if (!fresh) return;

    if (emit_events && g_disks) {
        /* 1. Check appeared and changed disks */
        CFIndex n_new = CFDictionaryGetCount(fresh);
        if (n_new > 0) {
            const void **keys = (const void **)malloc((size_t)n_new * sizeof(void *));
            const void **vals = (const void **)malloc((size_t)n_new * sizeof(void *));
            if (keys && vals) {
                CFDictionaryGetKeysAndValues(fresh, keys, vals);
                for (CFIndex i = 0; i < n_new; i++) {
                    CFStringRef bsd = (CFStringRef)keys[i];
                    CFDictionaryRef new_d = (CFDictionaryRef)vals[i];
                    CFDictionaryRef old_d = (CFDictionaryRef)CFDictionaryGetValue(g_disks, bsd);
                    if (!old_d) {
                        broadcast_event(DA_EVT_DISK_APPEARED, bsd, new_d, NULL);
                    } else {
                        CFArrayRef diff = da_diff_descriptions(old_d, new_d);
                        if (diff) {
                            broadcast_event(DA_EVT_DISK_DESC_CHANGED, bsd, new_d, diff);
                            CFRelease(diff);
                        }
                    }
                }
            }
            free(keys);
            free(vals);
        }

        /* 2. Check disappeared disks */
        CFIndex n_old = CFDictionaryGetCount(g_disks);
        if (n_old > 0) {
            const void **keys = (const void **)malloc((size_t)n_old * sizeof(void *));
            const void **vals = (const void **)malloc((size_t)n_old * sizeof(void *));
            if (keys && vals) {
                CFDictionaryGetKeysAndValues(g_disks, keys, vals);
                for (CFIndex i = 0; i < n_old; i++) {
                    CFStringRef bsd = (CFStringRef)keys[i];
                    if (!CFDictionaryContainsKey(fresh, bsd)) {
                        broadcast_event(DA_EVT_DISK_DISAPPEARED, bsd, (CFDictionaryRef)vals[i], NULL);
                    }
                }
            }
            free(keys);
            free(vals);
        }
    }

    if (g_disks) CFRelease(g_disks);
    g_disks = fresh;
}

static void send_status_reply(int fd, uint32_t req_id, int32_t status, const char *msg) {
    CFMutableDictionaryRef rep = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 2,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFNumberRef st = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &status);
    CFDictionarySetValue(rep, CFSTR("status"), st);
    CFRelease(st);
    if (msg && msg[0]) {
        CFStringRef ms = CFStringCreateWithCString(kCFAllocatorDefault, msg, kCFStringEncodingUTF8);
        if (ms) {
            CFDictionarySetValue(rep, CFSTR("message"), ms);
            CFRelease(ms);
        }
    }
    send_plist_frame(fd, DA_MSG_REPLY, req_id, rep);
    CFRelease(rep);
}

static bool handle_client_fd(int cfd) {
    da_msg_hdr_t hdr;
    if (da_read_full(cfd, &hdr, sizeof(hdr)) != 0 ||
        hdr.magic != DA_PROTO_MAGIC ||
        hdr.payload_len > DA_MAX_PAYLOAD) {
        return false; /* close */
    }

    CFDictionaryRef req = NULL;
    if (hdr.payload_len > 0) {
        void *buf = malloc(hdr.payload_len);
        if (!buf) return false;
        if (da_read_full(cfd, buf, hdr.payload_len) != 0) {
            free(buf);
            return false;
        }
        CFPropertyListRef pl = da_deserialize_plist(buf, hdr.payload_len);
        free(buf);
        if (pl && CFGetTypeID(pl) == CFDictionaryGetTypeID()) {
            req = (CFDictionaryRef)pl;
        } else if (pl) {
            CFRelease(pl);
        }
    }

    bool keep_open = false;

    switch (hdr.type) {
        case DA_MSG_PING: {
            send_status_reply(cfd, hdr.req_id, kDAReturnSuccess, "ok");
            break;
        }
        case DA_MSG_SUBSCRIBE: {
            if (g_sub_count < MAX_SUBSCRIBERS) {
                g_subs[g_sub_count++] = cfd;
                keep_open = true;
            }
            break;
        }
        case DA_MSG_LIST_DISKS: {
            refresh_and_broadcast(true);
            CFMutableDictionaryRef wire_map = CFDictionaryCreateMutable(
                kCFAllocatorDefault, g_disks ? CFDictionaryGetCount(g_disks) : 0,
                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            if (g_disks) {
                CFIndex n = CFDictionaryGetCount(g_disks);
                const void **keys = (const void **)malloc((size_t)n * sizeof(void *));
                const void **vals = (const void **)malloc((size_t)n * sizeof(void *));
                if (keys && vals) {
                    CFDictionaryGetKeysAndValues(g_disks, keys, vals);
                    for (CFIndex i = 0; i < n; i++) {
                        CFDictionaryRef w = da_desc_to_wire((CFDictionaryRef)vals[i]);
                        if (w) {
                            CFDictionarySetValue(wire_map, keys[i], w);
                            CFRelease(w);
                        }
                    }
                }
                free(keys);
                free(vals);
            }
            CFMutableDictionaryRef rep = CFDictionaryCreateMutable(
                kCFAllocatorDefault, 1,
                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CFDictionarySetValue(rep, CFSTR("disks"), wire_map);
            CFRelease(wire_map);
            send_plist_frame(cfd, DA_MSG_REPLY, hdr.req_id, rep);
            CFRelease(rep);
            break;
        }
        case DA_MSG_GET_DISK_DESC: {
            char bsd[64] = "";
            if (req) {
                CFStringRef s = (CFStringRef)CFDictionaryGetValue(req, CFSTR("bsd"));
                if (s && CFGetTypeID(s) == CFStringGetTypeID()) {
                    CFStringGetCString(s, bsd, sizeof(bsd), kCFStringEncodingUTF8);
                }
            }
            CFDictionaryRef desc = bsd[0] ? da_probe_disk_description(bsd) : NULL;
            CFMutableDictionaryRef rep = CFDictionaryCreateMutable(
                kCFAllocatorDefault, 1,
                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            if (desc) {
                CFDictionaryRef w = da_desc_to_wire(desc);
                if (w) {
                    CFDictionarySetValue(rep, CFSTR("desc"), w);
                    CFRelease(w);
                }
                CFRelease(desc);
            }
            send_plist_frame(cfd, DA_MSG_REPLY, hdr.req_id, rep);
            CFRelease(rep);
            break;
        }
        case DA_MSG_MOUNT: {
            char bsd[64] = "", path[PATH_MAX] = "", msg[256] = "";
            int32_t opts = 0;
            const char *cargs[32];
            char cbufs[32][128];
            size_t nc = 0;
            if (req) {
                CFStringRef s = (CFStringRef)CFDictionaryGetValue(req, CFSTR("bsd"));
                if (s && CFGetTypeID(s) == CFStringGetTypeID())
                    CFStringGetCString(s, bsd, sizeof(bsd), kCFStringEncodingUTF8);
                CFStringRef p = (CFStringRef)CFDictionaryGetValue(req, CFSTR("path"));
                if (p && CFGetTypeID(p) == CFStringGetTypeID())
                    CFStringGetCString(p, path, sizeof(path), kCFStringEncodingUTF8);
                CFNumberRef on = (CFNumberRef)CFDictionaryGetValue(req, CFSTR("options"));
                if (on && CFGetTypeID(on) == CFNumberGetTypeID())
                    CFNumberGetValue(on, kCFNumberSInt32Type, &opts);
                CFArrayRef aa = (CFArrayRef)CFDictionaryGetValue(req, CFSTR("arguments"));
                if (aa && CFGetTypeID(aa) == CFArrayGetTypeID()) {
                    CFIndex na = CFArrayGetCount(aa);
                    for (CFIndex i = 0; i < na && nc < 32; i++) {
                        CFStringRef a = (CFStringRef)CFArrayGetValueAtIndex(aa, i);
                        if (CFGetTypeID(a) == CFStringGetTypeID() &&
                            CFStringGetCString(a, cbufs[nc], sizeof(cbufs[nc]), kCFStringEncodingUTF8)) {
                            cargs[nc] = cbufs[nc];
                            nc++;
                        }
                    }
                }
            }
            int32_t rc = da_perform_mount(bsd, path[0] ? path : NULL,
                                          (uint32_t)opts, cargs, nc, msg, sizeof(msg));
            refresh_and_broadcast(true);
            send_status_reply(cfd, hdr.req_id, rc, msg);
            syslog(LOG_INFO, "mount %s -> rc=%d", bsd, rc);
            break;
        }
        case DA_MSG_UNMOUNT: {
            char bsd[64] = "", msg[256] = "";
            int32_t opts = 0;
            if (req) {
                CFStringRef s = (CFStringRef)CFDictionaryGetValue(req, CFSTR("bsd"));
                if (s && CFGetTypeID(s) == CFStringGetTypeID())
                    CFStringGetCString(s, bsd, sizeof(bsd), kCFStringEncodingUTF8);
                CFNumberRef on = (CFNumberRef)CFDictionaryGetValue(req, CFSTR("options"));
                if (on && CFGetTypeID(on) == CFNumberGetTypeID())
                    CFNumberGetValue(on, kCFNumberSInt32Type, &opts);
            }
            int32_t rc = da_perform_unmount(bsd, (uint32_t)opts, msg, sizeof(msg));
            refresh_and_broadcast(true);
            send_status_reply(cfd, hdr.req_id, rc, msg);
            syslog(LOG_INFO, "unmount %s -> rc=%d", bsd, rc);
            break;
        }
        case DA_MSG_EJECT: {
            char bsd[64] = "", msg[256] = "";
            int32_t opts = 0;
            if (req) {
                CFStringRef s = (CFStringRef)CFDictionaryGetValue(req, CFSTR("bsd"));
                if (s && CFGetTypeID(s) == CFStringGetTypeID())
                    CFStringGetCString(s, bsd, sizeof(bsd), kCFStringEncodingUTF8);
                CFNumberRef on = (CFNumberRef)CFDictionaryGetValue(req, CFSTR("options"));
                if (on && CFGetTypeID(on) == CFNumberGetTypeID())
                    CFNumberGetValue(on, kCFNumberSInt32Type, &opts);
            }
            int32_t rc = da_perform_eject(bsd, (uint32_t)opts, msg, sizeof(msg));
            refresh_and_broadcast(true);
            send_status_reply(cfd, hdr.req_id, rc, msg);
            syslog(LOG_INFO, "eject %s -> rc=%d", bsd, rc);
            break;
        }
        case DA_MSG_CLAIM: {
            char bsd[64] = "";
            if (req) {
                CFStringRef s = (CFStringRef)CFDictionaryGetValue(req, CFSTR("bsd"));
                if (s && CFGetTypeID(s) == CFStringGetTypeID())
                    CFStringGetCString(s, bsd, sizeof(bsd), kCFStringEncodingUTF8);
            }
            bool already = false;
            for (size_t i = 0; i < g_claim_count; i++) {
                if (strcmp(g_claims[i].bsd, bsd) == 0) { already = true; break; }
            }
            if (!bsd[0]) {
                send_status_reply(cfd, hdr.req_id, kDAReturnBadArgument, "Invalid disk");
            } else if (already) {
                send_status_reply(cfd, hdr.req_id, kDAReturnExclusiveAccess, "Disk already claimed");
            } else if (g_claim_count < MAX_CLAIMS) {
                snprintf(g_claims[g_claim_count++].bsd, 64, "%s", bsd);
                send_status_reply(cfd, hdr.req_id, kDAReturnSuccess, NULL);
            } else {
                send_status_reply(cfd, hdr.req_id, kDAReturnNoResources, "Claim table full");
            }
            break;
        }
        case DA_MSG_UNCLAIM: {
            char bsd[64] = "";
            if (req) {
                CFStringRef s = (CFStringRef)CFDictionaryGetValue(req, CFSTR("bsd"));
                if (s && CFGetTypeID(s) == CFStringGetTypeID())
                    CFStringGetCString(s, bsd, sizeof(bsd), kCFStringEncodingUTF8);
            }
            for (size_t i = 0; i < g_claim_count; i++) {
                if (strcmp(g_claims[i].bsd, bsd) == 0) {
                    g_claims[i] = g_claims[g_claim_count - 1];
                    g_claim_count--;
                    break;
                }
            }
            send_status_reply(cfd, hdr.req_id, kDAReturnSuccess, NULL);
            break;
        }
        case DA_MSG_IS_CLAIMED: {
            char bsd[64] = "";
            if (req) {
                CFStringRef s = (CFStringRef)CFDictionaryGetValue(req, CFSTR("bsd"));
                if (s && CFGetTypeID(s) == CFStringGetTypeID())
                    CFStringGetCString(s, bsd, sizeof(bsd), kCFStringEncodingUTF8);
            }
            bool found = false;
            for (size_t i = 0; i < g_claim_count; i++) {
                if (strcmp(g_claims[i].bsd, bsd) == 0) { found = true; break; }
            }
            CFMutableDictionaryRef rep = CFDictionaryCreateMutable(
                kCFAllocatorDefault, 1,
                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CFDictionarySetValue(rep, CFSTR("claimed"), found ? kCFBooleanTrue : kCFBooleanFalse);
            send_plist_frame(cfd, DA_MSG_REPLY, hdr.req_id, rep);
            CFRelease(rep);
            break;
        }
        default:
            send_status_reply(cfd, hdr.req_id, kDAReturnUnsupported, "Unsupported operation");
            break;
    }

    if (req) CFRelease(req);
    return keep_open;
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, handle_sig);
    signal(SIGINT, handle_sig);

    openlog("diskarbitrationd", LOG_PID, LOG_DAEMON);

    /* Check in Mach service with launchd if available */
    mach_port_t mach_srv = MACH_PORT_NULL;
    (void)bootstrap_check_in(bootstrap_port, DA_MACH_SERVICE, &mach_srv);

    mkdir("/var/run", 0755);
    unlink(DA_SOCK_PATH);

    int listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        syslog(LOG_ERR, "socket() failed: %d", errno);
        return 1;
    }

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", DA_SOCK_PATH);

    if (bind(listen_fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        syslog(LOG_ERR, "bind(%s) failed: %d", DA_SOCK_PATH, errno);
        close(listen_fd);
        return 1;
    }
    chmod(DA_SOCK_PATH, 0666);

    if (listen(listen_fd, 32) != 0) {
        syslog(LOG_ERR, "listen() failed: %d", errno);
        close(listen_fd);
        return 1;
    }

    /* Initial disk scan */
    refresh_and_broadcast(false);
    syslog(LOG_INFO, "diskarbitrationd ready on %s (%ld disks)",
           DA_SOCK_PATH, (long)(g_disks ? CFDictionaryGetCount(g_disks) : 0));

    while (g_running) {
        struct pollfd pfd;
        pfd.fd = listen_fd;
        pfd.events = POLLIN;
        pfd.revents = 0;

        int prc = poll(&pfd, 1, 500);
        if (prc > 0 && (pfd.revents & POLLIN)) {
            int cfd = accept(listen_fd, NULL, NULL);
            if (cfd >= 0) {
                if (!handle_client_fd(cfd)) {
                    close(cfd);
                }
            }
        }
        refresh_and_broadcast(true);
    }

    for (size_t i = 0; i < g_sub_count; i++) {
        close(g_subs[i]);
    }
    close(listen_fd);
    unlink(DA_SOCK_PATH);
    if (g_disks) CFRelease(g_disks);
    return 0;
}
