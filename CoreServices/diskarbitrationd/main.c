/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * diskarbitrationd - Event-Driven Disk Arbitration LaunchDaemon for EdenOS.
 * Uses IOKit IOServiceAddMatchingNotification (IOMedia publish + terminate)
 * integrated into CFRunLoop (zero 500ms busy-polling), implements server-side
 * DADissenterRef approval arbitration (mount/unmount/eject), and broadcasts
 * DiskAppeared, DiskDescriptionChanged, and DiskDisappeared events to clients.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <DiskArbitration/DiskArbitration.h>
#include <DiskArbitration/DAProtocol.h>
#include <DiskArbitration/DADiskProbe.h>

#include "da_auth.h"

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
#define MAX_APPROVERS   64
#define MAX_CLAIMS      64
#define APPROVAL_TIMEOUT_MS 5000

static volatile sig_atomic_t g_running = 1;
static int g_sig_pipe[2] = { -1, -1 };
static CFRunLoopRef g_main_rl = NULL;
static CFDictionaryRef g_disks = NULL;
static int g_subs[MAX_SUBSCRIBERS];
static size_t g_sub_count = 0;

static bool g_iokit_active = false;
static uint64_t g_iomedia_events = 0;
static uint32_t g_approval_req_id = 1;

typedef struct {
    int fd;
    uint32_t mask;
} da_approver_t;

static da_approver_t g_approvers[MAX_APPROVERS];
static size_t g_approver_count = 0;

typedef struct {
    char bsd[64];
} da_claim_t;
static da_claim_t g_claims[MAX_CLAIMS];
static size_t g_claim_count = 0;

#define MAX_DISK_OWNERS 64
typedef struct {
    char bsd[64];
    uid_t uid;
} da_disk_owner_t;
static da_disk_owner_t g_disk_owners[MAX_DISK_OWNERS];
static size_t g_disk_owner_count = 0;

static bool da_same_whole_disk(const char *a, const char *b) {
    char wa[64], wb[64];
    if (!a || !b || !a[0] || !b[0])
        return false;
    if (!da_whole_disk_name(a, wa, sizeof(wa)) || !da_whole_disk_name(b, wb, sizeof(wb))) {
        return strcmp(a, b) == 0;
    }
    return strcmp(wa, wb) == 0;
}

static bool disk_owner_lookup(const char *bsd, uid_t *out_uid) {
    if (!bsd || !bsd[0])
        return false;
    for (size_t i = 0; i < g_disk_owner_count; i++) {
        if (da_same_whole_disk(g_disk_owners[i].bsd, bsd)) {
            if (out_uid)
                *out_uid = g_disk_owners[i].uid;
            return true;
        }
    }
    return false;
}

static void disk_owner_clear(const char *bsd) {
    if (!bsd || !bsd[0])
        return;
    size_t i = 0;
    while (i < g_disk_owner_count) {
        if (da_same_whole_disk(g_disk_owners[i].bsd, bsd)) {
            g_disk_owners[i] = g_disk_owners[g_disk_owner_count - 1];
            g_disk_owner_count--;
        } else {
            i++;
        }
    }
}

static void disk_owner_set(const char *bsd, uid_t uid) {
    if (!bsd || !bsd[0])
        return;
    disk_owner_clear(bsd);
    if (g_disk_owner_count >= MAX_DISK_OWNERS)
        return;
    snprintf(g_disk_owners[g_disk_owner_count].bsd, sizeof(g_disk_owners[g_disk_owner_count].bsd),
             "%s", bsd);
    g_disk_owners[g_disk_owner_count].uid = uid;
    g_disk_owner_count++;
}

static void handle_sig(int sig) {
    (void)sig;
    g_running = 0;
    if (g_sig_pipe[1] >= 0) {
        uint8_t b = 1;
        (void)write(g_sig_pipe[1], &b, 1);
    }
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

/* =========================================================================
 * Server-Side DADissenterRef Approval Arbitration
 * ========================================================================= */

static void remove_approver_at(size_t idx) {
    if (idx >= g_approver_count) return;
    if (g_approvers[idx].fd >= 0) {
        close(g_approvers[idx].fd);
    }
    g_approvers[idx] = g_approvers[g_approver_count - 1];
    g_approver_count--;
}

static bool register_approver_fd(int cfd, uint32_t mask) {
    if (g_approver_count >= MAX_APPROVERS) return false;
    int one = 1;
    (void)setsockopt(cfd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
    da_approver_t *ap = &g_approvers[g_approver_count++];
    ap->fd = cfd;
    ap->mask = mask;
    return true;
}

/* Drain any queued mask updates or EOF on approver[idx] before querying it.
 * Returns false if the approver disconnected and was removed. */
static bool drain_approver_updates(size_t idx) {
    for (;;) {
        struct pollfd pfd;
        pfd.fd = g_approvers[idx].fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int prc = poll(&pfd, 1, 0);
        if (prc == 0) return true;
        if (prc < 0) {
            if (errno == EINTR) continue;
            remove_approver_at(idx);
            return false;
        }
        if (pfd.revents & (POLLERR | POLLNVAL)) {
            remove_approver_at(idx);
            return false;
        }
        if ((pfd.revents & POLLIN) == 0 && (pfd.revents & POLLHUP)) {
            remove_approver_at(idx);
            return false;
        }
        da_msg_hdr_t hdr;
        if (da_read_full(g_approvers[idx].fd, &hdr, sizeof(hdr)) != 0 ||
            hdr.magic != DA_PROTO_MAGIC ||
            hdr.payload_len > DA_MAX_PAYLOAD) {
            remove_approver_at(idx);
            return false;
        }
        CFDictionaryRef req = NULL;
        if (hdr.payload_len > 0) {
            void *buf = malloc(hdr.payload_len);
            if (!buf) { remove_approver_at(idx); return false; }
            if (da_read_full(g_approvers[idx].fd, buf, hdr.payload_len) != 0) {
                free(buf);
                remove_approver_at(idx);
                return false;
            }
            CFPropertyListRef pl = da_deserialize_plist(buf, hdr.payload_len);
            free(buf);
            if (pl && CFGetTypeID(pl) == CFDictionaryGetTypeID()) req = (CFDictionaryRef)pl;
            else if (pl) CFRelease(pl);
        }
        if (hdr.type == DA_MSG_REGISTER_APPROVAL && req) {
            int32_t m32 = 0;
            CFNumberRef mn = (CFNumberRef)CFDictionaryGetValue(req, CFSTR("mask"));
            if (mn && CFGetTypeID(mn) == CFNumberGetTypeID()) {
                CFNumberGetValue(mn, kCFNumberSInt32Type, &m32);
            }
            g_approvers[idx].mask = (uint32_t)m32;
        }
        if (req) CFRelease(req);
    }
}

/* Query all registered approvers for a mount/unmount/eject operation.
 * Returns kDAReturnSuccess if all approve, or the first dissenter's status + message. */
static int32_t query_approvers(uint32_t evt_type, uint32_t mask_bit,
                               const char *bsd_name,
                               char *out_msg, size_t out_msg_sz) {
    if (g_approver_count == 0 || !bsd_name || !bsd_name[0]) return kDAReturnSuccess;

    CFDictionaryRef desc = da_probe_disk_description(bsd_name);
    CFDictionaryRef wire = desc ? da_desc_to_wire(desc) : NULL;
    if (desc) CFRelease(desc);

    CFMutableDictionaryRef payload = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 2,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFStringRef bsd_s = CFStringCreateWithCString(kCFAllocatorDefault, bsd_name, kCFStringEncodingUTF8);
    if (bsd_s) {
        CFDictionarySetValue(payload, CFSTR("bsd"), bsd_s);
        CFRelease(bsd_s);
    }
    if (wire) {
        CFDictionarySetValue(payload, CFSTR("desc"), wire);
        CFRelease(wire);
    }

    CFDataRef pdata = da_serialize_plist(payload);
    CFRelease(payload);
    if (!pdata) return kDAReturnSuccess;

    const void *pbytes = CFDataGetBytePtr(pdata);
    uint32_t plen = (uint32_t)CFDataGetLength(pdata);

    int32_t veto_status = kDAReturnSuccess;
    size_t i = 0;
    while (i < g_approver_count) {
        if (!drain_approver_updates(i)) {
            continue;
        }
        if ((g_approvers[i].mask & mask_bit) == 0) {
            i++;
            continue;
        }
        int afd = g_approvers[i].fd;
        uint32_t rid = g_approval_req_id++;
        if (da_send_frame(afd, evt_type, rid, pbytes, plen) != 0) {
            remove_approver_at(i);
            continue;
        }

        /* Wait for DA_MSG_APPROVAL_REPLY (consuming any in-flight mask updates) */
        bool got_reply = false;
        while (!got_reply) {
            struct pollfd pfd;
            pfd.fd = afd;
            pfd.events = POLLIN;
            pfd.revents = 0;
            int prc = poll(&pfd, 1, APPROVAL_TIMEOUT_MS);
            if (prc <= 0) {
                if (prc < 0 && errno == EINTR) continue;
                /* Timeout or error -> drop stale approver */
                remove_approver_at(i);
                goto next_approver;
            }
            da_msg_hdr_t rhdr;
            if (da_read_full(afd, &rhdr, sizeof(rhdr)) != 0 ||
                rhdr.magic != DA_PROTO_MAGIC ||
                rhdr.payload_len > DA_MAX_PAYLOAD) {
                remove_approver_at(i);
                goto next_approver;
            }
            CFDictionaryRef rep = NULL;
            if (rhdr.payload_len > 0) {
                void *rbuf = malloc(rhdr.payload_len);
                if (!rbuf) { remove_approver_at(i); goto next_approver; }
                if (da_read_full(afd, rbuf, rhdr.payload_len) != 0) {
                    free(rbuf);
                    remove_approver_at(i);
                    goto next_approver;
                }
                CFPropertyListRef pl = da_deserialize_plist(rbuf, rhdr.payload_len);
                free(rbuf);
                if (pl && CFGetTypeID(pl) == CFDictionaryGetTypeID()) rep = (CFDictionaryRef)pl;
                else if (pl) CFRelease(pl);
            }

            if (rhdr.type == DA_MSG_REGISTER_APPROVAL && rep) {
                int32_t m32 = 0;
                CFNumberRef mn = (CFNumberRef)CFDictionaryGetValue(rep, CFSTR("mask"));
                if (mn && CFGetTypeID(mn) == CFNumberGetTypeID()) {
                    CFNumberGetValue(mn, kCFNumberSInt32Type, &m32);
                }
                g_approvers[i].mask = (uint32_t)m32;
                CFRelease(rep);
                continue;
            }
            if (rhdr.type == DA_MSG_APPROVAL_REPLY) {
                got_reply = true;
                if (rep) {
                    int32_t st = kDAReturnSuccess;
                    CFNumberRef stn = (CFNumberRef)CFDictionaryGetValue(rep, CFSTR("status"));
                    if (stn && CFGetTypeID(stn) == CFNumberGetTypeID()) {
                        CFNumberGetValue(stn, kCFNumberSInt32Type, &st);
                    }
                    if (st != kDAReturnSuccess) {
                        veto_status = st;
                        if (out_msg && out_msg_sz > 0) {
                            out_msg[0] = '\0';
                            CFStringRef ms = (CFStringRef)CFDictionaryGetValue(rep, CFSTR("message"));
                            if (ms && CFGetTypeID(ms) == CFStringGetTypeID()) {
                                CFStringGetCString(ms, out_msg, (CFIndex)out_msg_sz, kCFStringEncodingUTF8);
                            }
                            if (!out_msg[0]) {
                                snprintf(out_msg, out_msg_sz, "Operation vetoed by DiskArbitration client");
                            }
                        }
                    }
                    CFRelease(rep);
                }
            } else if (rep) {
                CFRelease(rep);
            }
        }
        if (veto_status != kDAReturnSuccess) {
            break;
        }
        i++;
    next_approver:;
    }

    CFRelease(pdata);
    return veto_status;
}

static bool handle_client_fd(int cfd) {
    da_msg_hdr_t hdr;
    if (da_read_full(cfd, &hdr, sizeof(hdr)) != 0 ||
        hdr.magic != DA_PROTO_MAGIC ||
        hdr.payload_len > DA_MAX_PAYLOAD) {
        return false;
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
            CFMutableDictionaryRef rep = CFDictionaryCreateMutable(
                kCFAllocatorDefault, 5,
                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            int32_t st = kDAReturnSuccess;
            int64_t evts = (int64_t)g_iomedia_events;
            CFNumberRef stn = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &st);
            CFNumberRef evn = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &evts);
            CFDictionarySetValue(rep, CFSTR("status"), stn);
            CFDictionarySetValue(rep, CFSTR("message"), CFSTR("ok"));
            CFDictionarySetValue(rep, CFSTR("event_driven"), kCFBooleanTrue);
            CFDictionarySetValue(rep, CFSTR("iokit_active"), g_iokit_active ? kCFBooleanTrue : kCFBooleanFalse);
            CFDictionarySetValue(rep, CFSTR("iomedia_events"), evn);
            CFRelease(stn);
            CFRelease(evn);
            send_plist_frame(cfd, DA_MSG_REPLY, hdr.req_id, rep);
            CFRelease(rep);
            break;
        }
        case DA_MSG_SUBSCRIBE: {
            if (g_sub_count < MAX_SUBSCRIBERS) {
                g_subs[g_sub_count++] = cfd;
                keep_open = true;
            }
            break;
        }
        case DA_MSG_REGISTER_APPROVAL: {
            int32_t m32 = 0;
            if (req) {
                CFNumberRef mn = (CFNumberRef)CFDictionaryGetValue(req, CFSTR("mask"));
                if (mn && CFGetTypeID(mn) == CFNumberGetTypeID()) {
                    CFNumberGetValue(mn, kCFNumberSInt32Type, &m32);
                }
            }
            if (register_approver_fd(cfd, (uint32_t)m32)) {
                send_status_reply(cfd, hdr.req_id, kDAReturnSuccess, NULL);
                keep_open = true;
            } else {
                send_status_reply(cfd, hdr.req_id, kDAReturnNoResources, "Approver table full");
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
            da_auth_peer_t peer;
            bool have_peer = da_auth_peer_from_socket(cfd, &peer);
            int32_t rc = kDAReturnSuccess;
            if (!have_peer) {
                snprintf(msg, sizeof(msg), "Unable to verify caller");
                rc = kDAReturnNotPermitted;
            } else {
                CFDictionaryRef desc = bsd[0] ? da_probe_disk_description(bsd) : NULL;
                uid_t owner_uid = 0;
                bool have_owner = disk_owner_lookup(bsd, &owner_uid);
                rc = da_auth_check_operation(&peer, DA_AUTH_OP_MOUNT, desc, path[0] ? path : NULL,
                                             (uint32_t)opts, cargs, nc, have_owner ? owner_uid : 0,
                                             msg, sizeof(msg));
                if (desc)
                    CFRelease(desc);
            }
            if (rc == kDAReturnSuccess) {
                rc = query_approvers(DA_EVT_APPROVAL_MOUNT, DA_APPROVAL_MOUNT, bsd, msg,
                                     sizeof(msg));
            }
            if (rc == kDAReturnSuccess) {
                rc = da_perform_mount(bsd, path[0] ? path : NULL, (uint32_t)opts, cargs, nc, msg,
                                      sizeof(msg));
                if (rc == kDAReturnSuccess)
                    disk_owner_set(bsd, peer.uid);
                refresh_and_broadcast(true);
            }
            send_status_reply(cfd, hdr.req_id, rc, msg);
            syslog(LOG_INFO, "mount %s uid=%u -> rc=0x%x (%s)", bsd,
                   have_peer ? (unsigned)peer.uid : 0u, (unsigned)rc, msg);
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
            da_auth_peer_t peer;
            bool have_peer = da_auth_peer_from_socket(cfd, &peer);
            int32_t rc = kDAReturnSuccess;
            if (!have_peer) {
                snprintf(msg, sizeof(msg), "Unable to verify caller");
                rc = kDAReturnNotPermitted;
            } else {
                CFDictionaryRef desc = bsd[0] ? da_probe_disk_description(bsd) : NULL;
                uid_t owner_uid = 0;
                bool have_owner = disk_owner_lookup(bsd, &owner_uid);
                rc = da_auth_check_operation(&peer, DA_AUTH_OP_UNMOUNT, desc, NULL, (uint32_t)opts,
                                             NULL, 0, have_owner ? owner_uid : 0, msg, sizeof(msg));
                if (desc)
                    CFRelease(desc);
            }
            if (rc == kDAReturnSuccess && (opts & kDADiskUnmountOptionForce) == 0) {
                rc = query_approvers(DA_EVT_APPROVAL_UNMOUNT, DA_APPROVAL_UNMOUNT, bsd, msg,
                                     sizeof(msg));
            }
            if (rc == kDAReturnSuccess) {
                rc = da_perform_unmount(bsd, (uint32_t)opts, msg, sizeof(msg));
                if (rc == kDAReturnSuccess)
                    disk_owner_clear(bsd);
                refresh_and_broadcast(true);
            }
            send_status_reply(cfd, hdr.req_id, rc, msg);
            syslog(LOG_INFO, "unmount %s uid=%u -> rc=0x%x (%s)", bsd,
                   have_peer ? (unsigned)peer.uid : 0u, (unsigned)rc, msg);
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
            da_auth_peer_t peer;
            bool have_peer = da_auth_peer_from_socket(cfd, &peer);
            int32_t rc = kDAReturnSuccess;
            if (!have_peer) {
                snprintf(msg, sizeof(msg), "Unable to verify caller");
                rc = kDAReturnNotPermitted;
            } else {
                CFDictionaryRef desc = bsd[0] ? da_probe_disk_description(bsd) : NULL;
                uid_t owner_uid = 0;
                bool have_owner = disk_owner_lookup(bsd, &owner_uid);
                rc = da_auth_check_operation(&peer, DA_AUTH_OP_EJECT, desc, NULL, (uint32_t)opts,
                                             NULL, 0, have_owner ? owner_uid : 0, msg, sizeof(msg));
                if (desc)
                    CFRelease(desc);
            }
            if (rc == kDAReturnSuccess) {
                rc = query_approvers(DA_EVT_APPROVAL_EJECT, DA_APPROVAL_EJECT, bsd, msg,
                                     sizeof(msg));
            }
            if (rc == kDAReturnSuccess) {
                rc = query_approvers(DA_EVT_APPROVAL_UNMOUNT, DA_APPROVAL_UNMOUNT, bsd, msg,
                                     sizeof(msg));
            }
            if (rc == kDAReturnSuccess) {
                rc = da_perform_eject(bsd, (uint32_t)opts, msg, sizeof(msg));
                if (rc == kDAReturnSuccess)
                    disk_owner_clear(bsd);
                refresh_and_broadcast(true);
            }
            send_status_reply(cfd, hdr.req_id, rc, msg);
            syslog(LOG_INFO, "eject %s uid=%u -> rc=0x%x (%s)", bsd,
                   have_peer ? (unsigned)peer.uid : 0u, (unsigned)rc, msg);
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

/* =========================================================================
 * Event-Driven IOKit IOMedia Callbacks & CFRunLoop Sources
 * ========================================================================= */

static void drain_iokit_iterator(io_iterator_t iter, bool emit_events, const char *kind) {
    io_service_t svc;
    size_t count = 0;
    while ((svc = IOIteratorNext(iter)) != IO_OBJECT_NULL) {
        count++;
        IOObjectRelease(svc);
    }
    if (count > 0) {
        g_iomedia_events += count;
        syslog(LOG_INFO, "IOKit IOMedia %s notification (%zu service(s))", kind, count);
        if (emit_events) {
            refresh_and_broadcast(true);
        }
    }
}

static void iomedia_appeared_cb(void *refcon, io_iterator_t iter) {
    (void)refcon;
    drain_iokit_iterator(iter, true, "publish");
}

static void iomedia_terminated_cb(void *refcon, io_iterator_t iter) {
    (void)refcon;
    drain_iokit_iterator(iter, true, "terminate");
}

static void listen_sock_cb(CFSocketRef s, CFSocketCallBackType type,
                           CFDataRef addr, const void *data, void *info) {
    (void)type; (void)addr; (void)data; (void)info;
    int listen_fd = CFSocketGetNative(s);
    int cfd = accept(listen_fd, NULL, NULL);
    if (cfd >= 0) {
        if (!handle_client_fd(cfd)) {
            close(cfd);
        }
    }
}

static void sig_pipe_cb(CFSocketRef s, CFSocketCallBackType type,
                        CFDataRef addr, const void *data, void *info) {
    (void)type; (void)addr; (void)data; (void)info;
    uint8_t buf[16];
    (void)read(CFSocketGetNative(s), buf, sizeof(buf));
    if (g_main_rl) {
        CFRunLoopStop(g_main_rl);
    }
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, handle_sig);
    signal(SIGINT, handle_sig);

    openlog("diskarbitrationd", LOG_PID, LOG_DAEMON);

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

    g_main_rl = CFRunLoopGetCurrent();

    /* Signal wake pipe integrated into CFRunLoop */
    CFSocketRef sig_sock = NULL;
    CFRunLoopSourceRef sig_rls = NULL;
    if (pipe(g_sig_pipe) == 0) {
        fcntl(g_sig_pipe[0], F_SETFL, O_NONBLOCK);
        fcntl(g_sig_pipe[1], F_SETFL, O_NONBLOCK);
        CFSocketContext sc;
        memset(&sc, 0, sizeof(sc));
        sig_sock = CFSocketCreateWithNative(kCFAllocatorDefault, g_sig_pipe[0],
                                            kCFSocketReadCallBack, sig_pipe_cb, &sc);
        if (sig_sock) {
            sig_rls = CFSocketCreateRunLoopSource(kCFAllocatorDefault, sig_sock, 0);
            if (sig_rls) CFRunLoopAddSource(g_main_rl, sig_rls, kCFRunLoopDefaultMode);
        }
    }

    /* AF_UNIX listen socket integrated into CFRunLoop */
    CFSocketContext lctx;
    memset(&lctx, 0, sizeof(lctx));
    CFSocketRef listen_sock = CFSocketCreateWithNative(kCFAllocatorDefault, listen_fd,
                                                       kCFSocketReadCallBack,
                                                       listen_sock_cb, &lctx);
    if (!listen_sock) {
        syslog(LOG_ERR, "CFSocketCreateWithNative(listen_fd) failed");
        close(listen_fd);
        return 1;
    }
    CFRunLoopSourceRef listen_rls = CFSocketCreateRunLoopSource(kCFAllocatorDefault, listen_sock, 0);
    CFRunLoopAddSource(g_main_rl, listen_rls, kCFRunLoopDefaultMode);

    /* Event-driven IOKit IOMedia publish + terminate notifications */
    IONotificationPortRef notify_port = IONotificationPortCreate(kIOMasterPortDefault);
    io_iterator_t appear_iter = IO_OBJECT_NULL;
    io_iterator_t term_iter = IO_OBJECT_NULL;
    if (notify_port) {
        CFRunLoopSourceRef io_rls = IONotificationPortGetRunLoopSource(notify_port);
        if (io_rls) {
            CFRunLoopAddSource(g_main_rl, io_rls, kCFRunLoopDefaultMode);
        }
        CFMutableDictionaryRef match_pub = IOServiceMatching("IOMedia");
        if (match_pub &&
            IOServiceAddMatchingNotification(notify_port, kIOFirstMatchNotification,
                                             match_pub, iomedia_appeared_cb, NULL,
                                             &appear_iter) == KERN_SUCCESS) {
            drain_iokit_iterator(appear_iter, false, "initial-publish");
            g_iokit_active = true;
        }
        CFMutableDictionaryRef match_term = IOServiceMatching("IOMedia");
        if (match_term &&
            IOServiceAddMatchingNotification(notify_port, kIOTerminatedNotification,
                                             match_term, iomedia_terminated_cb, NULL,
                                             &term_iter) == KERN_SUCCESS) {
            drain_iokit_iterator(term_iter, false, "initial-terminate");
        }
    }

    /* Initial disk inventory */
    refresh_and_broadcast(false);
    syslog(LOG_INFO, "diskarbitrationd ready on %s (event-driven IOKit=%d, %ld disks)",
           DA_SOCK_PATH, g_iokit_active ? 1 : 0,
           (long)(g_disks ? CFDictionaryGetCount(g_disks) : 0));

    /* Pure event-driven runloop — zero 500ms busy-polling */
    while (g_running) {
        CFRunLoopRun();
    }

    if (appear_iter != IO_OBJECT_NULL) IOObjectRelease(appear_iter);
    if (term_iter != IO_OBJECT_NULL) IOObjectRelease(term_iter);
    if (notify_port) IONotificationPortDestroy(notify_port);

    while (g_approver_count > 0) {
        remove_approver_at(0);
    }
    for (size_t i = 0; i < g_sub_count; i++) {
        close(g_subs[i]);
    }
    if (listen_rls) {
        CFRunLoopRemoveSource(g_main_rl, listen_rls, kCFRunLoopDefaultMode);
        CFRelease(listen_rls);
    }
    if (listen_sock) {
        CFSocketInvalidate(listen_sock);
        CFRelease(listen_sock);
    }
    if (sig_rls) {
        CFRunLoopRemoveSource(g_main_rl, sig_rls, kCFRunLoopDefaultMode);
        CFRelease(sig_rls);
    }
    if (sig_sock) {
        CFSocketInvalidate(sig_sock);
        CFRelease(sig_sock);
    }
    if (g_sig_pipe[1] >= 0) close(g_sig_pipe[1]);
    unlink(DA_SOCK_PATH);
    if (g_disks) CFRelease(g_disks);
    return 0;
}
