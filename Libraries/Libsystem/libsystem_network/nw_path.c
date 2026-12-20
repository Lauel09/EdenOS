/* SPDX-License-Identifier: MPL-2.0 */
#include "nw_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <dlfcn.h>
#include <ifaddrs.h>
#include <sys/sysctl.h>
#include <net/if.h>
#include <net/route.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <Block.h>

/* ---- Optional SystemConfiguration (configd) dynamic bridge ---- */

typedef const void *nw_cf_ref_t;
typedef void *nw_sc_store_t;
typedef struct {
    long version;
    void *info;
    const void *(*retain)(const void *info);
    void (*release)(const void *info);
    nw_cf_ref_t (*copyDescription)(const void *info);
} nw_sc_context_t;
typedef void (*nw_sc_callback_t)(nw_sc_store_t store, nw_cf_ref_t changedKeys, void *info);

static pthread_once_t g_sc_once = PTHREAD_ONCE_INIT;
static nw_sc_store_t (*p_SCDynamicStoreCreate)(nw_cf_ref_t, nw_cf_ref_t, nw_sc_callback_t, nw_sc_context_t *);
static nw_cf_ref_t (*p_SCDynamicStoreCopyValue)(nw_sc_store_t, nw_cf_ref_t);
static bool (*p_SCDynamicStoreSetNotificationKeys)(nw_sc_store_t, nw_cf_ref_t, nw_cf_ref_t);
static bool (*p_SCDynamicStoreSetDispatchQueue)(nw_sc_store_t, dispatch_queue_t);
static nw_cf_ref_t (*p_CFStringCreateWithCString)(nw_cf_ref_t, const char *, uint32_t);
static nw_cf_ref_t (*p_CFArrayCreate)(nw_cf_ref_t, const void **, long, const void *);
static void (*p_CFRelease)(nw_cf_ref_t);

static void _sc_load_once(void) {
    void *sc = dlopen("/System/Library/Frameworks/SystemConfiguration.framework/Versions/A/SystemConfiguration",
                      RTLD_LAZY | RTLD_LOCAL);
    void *cf = dlopen("/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation",
                      RTLD_LAZY | RTLD_LOCAL);
    if (!sc || !cf) return;
    p_SCDynamicStoreCreate = dlsym(sc, "SCDynamicStoreCreate");
    p_SCDynamicStoreCopyValue = dlsym(sc, "SCDynamicStoreCopyValue");
    p_SCDynamicStoreSetNotificationKeys = dlsym(sc, "SCDynamicStoreSetNotificationKeys");
    p_SCDynamicStoreSetDispatchQueue = dlsym(sc, "SCDynamicStoreSetDispatchQueue");
    p_CFStringCreateWithCString = dlsym(cf, "CFStringCreateWithCString");
    p_CFArrayCreate = dlsym(cf, "CFArrayCreate");
    p_CFRelease = dlsym(cf, "CFRelease");
}

static bool _sc_has_key(const char *key_cstr) {
    pthread_once(&g_sc_once, _sc_load_once);
    if (!p_SCDynamicStoreCreate || !p_SCDynamicStoreCopyValue ||
        !p_CFStringCreateWithCString || !p_CFRelease) {
        return false;
    }
    nw_cf_ref_t name = p_CFStringCreateWithCString(NULL, "nw_path_probe", 0x08000100u);
    nw_cf_ref_t key = p_CFStringCreateWithCString(NULL, key_cstr, 0x08000100u);
    bool found = false;
    if (name && key) {
        nw_sc_store_t store = p_SCDynamicStoreCreate(NULL, name, NULL, NULL);
        if (store) {
            nw_cf_ref_t val = p_SCDynamicStoreCopyValue(store, key);
            if (val) {
                found = true;
                p_CFRelease(val);
            }
            p_CFRelease(store);
        }
    }
    if (key) p_CFRelease(key);
    if (name) p_CFRelease(name);
    return found;
}

/* ---- nw_interface ---- */

static nw_interface_type_t _classify_ifname(const char *name, unsigned int flags) {
    if (flags & IFF_LOOPBACK) return nw_interface_type_loopback;
    if (!name) return nw_interface_type_other;
    if (strncmp(name, "lo", 2) == 0) return nw_interface_type_loopback;
    if (strncmp(name, "en", 2) == 0 || strncmp(name, "vtnet", 5) == 0 ||
        strncmp(name, "eth", 3) == 0 || strncmp(name, "re", 2) == 0 ||
        strncmp(name, "em", 2) == 0) {
        return nw_interface_type_wired;
    }
    if (strncmp(name, "wlan", 4) == 0 || strncmp(name, "awdl", 4) == 0) {
        return nw_interface_type_wifi;
    }
    if (strncmp(name, "pdp_ip", 6) == 0) {
        return nw_interface_type_cellular;
    }
    return nw_interface_type_other;
}

static nw_interface_t _interface_create(const char *name, uint32_t index, nw_interface_type_t type) {
    struct nw_interface_s *iface = _nw_alloc(sizeof(*iface), NW_KIND_INTERFACE, NULL);
    if (!iface) return NULL;
    iface->type = type;
    iface->index = index;
    if (name) {
        strncpy(iface->name, name, sizeof(iface->name) - 1);
        iface->name[sizeof(iface->name) - 1] = '\0';
    }
    return iface;
}

nw_interface_type_t nw_interface_get_type(nw_interface_t interface) {
    return interface ? interface->type : nw_interface_type_other;
}

const char *nw_interface_get_name(nw_interface_t interface) {
    return interface ? interface->name : NULL;
}

uint32_t nw_interface_get_index(nw_interface_t interface) {
    return interface ? interface->index : 0;
}

/* ---- nw_path ---- */

static void _path_dispose(void *p) {
    struct nw_path_s *path = (struct nw_path_s *)p;
    for (size_t i = 0; i < path->interface_count; i++) {
        nw_release(path->interfaces[i]);
    }
    free(path->interfaces);
}

static bool _has_resolv_conf_dns(void) {
    if (_sc_has_key("State:/Network/Global/DNS")) return true;
    FILE *f = fopen("/etc/resolv.conf", "r");
    if (!f) return false;
    char line[256];
    bool found = false;
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "nameserver", 10) == 0) {
            found = true;
            break;
        }
    }
    fclose(f);
    return found;
}

/* Check kernel routing table via PF_ROUTE sysctl for a valid UP route on one of
 * our active interfaces. */
static bool _has_valid_route_on_interfaces(nw_interface_t *ifaces, size_t count) {
    if (!ifaces || count == 0) return false;

    int mib[6] = { CTL_NET, PF_ROUTE, 0, 0, NET_RT_DUMP, 0 };
    size_t needed = 0;
    if (sysctl(mib, 6, NULL, &needed, NULL, 0) < 0 || needed == 0) {
        /* Fallback to configd Global IPv4/IPv6 state if sysctl unavailable */
        return _sc_has_key("State:/Network/Global/IPv4") ||
               _sc_has_key("State:/Network/Global/IPv6");
    }

    uint8_t *buf = malloc(needed);
    if (!buf) return false;
    if (sysctl(mib, 6, buf, &needed, NULL, 0) < 0) {
        free(buf);
        return false;
    }

    bool found = false;
    uint8_t *lim = buf + needed;
    for (uint8_t *next = buf; next < lim; ) {
        struct rt_msghdr *rtm = (struct rt_msghdr *)next;
        if (rtm->rtm_msglen == 0) break;
        next += rtm->rtm_msglen;

        if (!(rtm->rtm_flags & RTF_UP)) continue;
        if (rtm->rtm_flags & (RTF_REJECT | RTF_BLACKHOLE)) continue;

        /* Match route's interface index against our active (non-loopback) interfaces */
        uint32_t ridx = rtm->rtm_index;
        for (size_t i = 0; i < count; i++) {
            if (ifaces[i]->index == ridx) {
                found = true;
                break;
            }
        }
        if (found) break;
    }

    free(buf);
    return found;
}

nw_path_t _nw_path_snapshot_create(bool filter_type, nw_interface_type_t type_filter) {
    struct nw_path_s *path = _nw_alloc(sizeof(*path), NW_KIND_PATH, _path_dispose);
    if (!path) return NULL;

    bool allow_loopback = (filter_type && type_filter == nw_interface_type_loopback);

    struct ifaddrs *ifap = NULL;
    if (getifaddrs(&ifap) == 0 && ifap) {
        size_t cap = 16;
        path->interfaces = calloc(cap, sizeof(nw_interface_t));
        for (struct ifaddrs *ifa = ifap; ifa; ifa = ifa->ifa_next) {
            if (!ifa->ifa_name || !ifa->ifa_addr) continue;

            bool is_lo = (ifa->ifa_flags & IFF_LOOPBACK) != 0 ||
                         strncmp(ifa->ifa_name, "lo", 2) == 0;
            if (is_lo && !allow_loopback) continue;

            /* Require IFF_UP | IFF_RUNNING for real interfaces; IFF_UP for explicit loopback */
            unsigned int req_flags = is_lo ? IFF_UP : (IFF_UP | IFF_RUNNING);
            if ((ifa->ifa_flags & req_flags) != req_flags) continue;

            int fam = ifa->ifa_addr->sa_family;
            if (fam != AF_INET && fam != AF_INET6) continue;

            /* Skip IPv6 link-local (fe80::) when evaluating general internet connectivity
             * unless loopback was explicitly requested */
            if (fam == AF_INET6 && !allow_loopback) {
                const struct sockaddr_in6 *s6 = (const struct sockaddr_in6 *)ifa->ifa_addr;
                if (IN6_IS_ADDR_LINKLOCAL(&s6->sin6_addr)) continue;
            }

            nw_interface_type_t itype = _classify_ifname(ifa->ifa_name, ifa->ifa_flags);
            if (filter_type && itype != type_filter) continue;

            if (fam == AF_INET) path->has_ipv4 = true;
            if (fam == AF_INET6) path->has_ipv6 = true;

            bool dup = false;
            for (size_t i = 0; i < path->interface_count; i++) {
                if (strcmp(path->interfaces[i]->name, ifa->ifa_name) == 0) {
                    dup = true;
                    break;
                }
            }
            if (!dup && path->interfaces) {
                if (path->interface_count >= cap) {
                    cap *= 2;
                    nw_interface_t *ni = realloc(path->interfaces, cap * sizeof(nw_interface_t));
                    if (!ni) continue;
                    path->interfaces = ni;
                }
                uint32_t idx = if_nametoindex(ifa->ifa_name);
                nw_interface_t iface = _interface_create(ifa->ifa_name, idx, itype);
                if (iface) path->interfaces[path->interface_count++] = iface;
            }
        }
        freeifaddrs(ifap);
    }

    path->has_dns = _has_resolv_conf_dns();
    path->is_expensive = false;
    path->is_constrained = false;

    bool has_route = allow_loopback
        ? (path->interface_count > 0)
        : _has_valid_route_on_interfaces(path->interfaces, path->interface_count);

    path->status = (path->interface_count > 0 && (path->has_ipv4 || path->has_ipv6) && has_route)
                 ? nw_path_status_satisfied
                 : nw_path_status_unsatisfied;
    return path;
}

nw_path_status_t nw_path_get_status(nw_path_t path) {
    return path ? path->status : nw_path_status_invalid;
}

bool nw_path_is_expensive(nw_path_t path) {
    return path ? path->is_expensive : false;
}

bool nw_path_is_constrained(nw_path_t path) {
    return path ? path->is_constrained : false;
}

bool nw_path_has_ipv4(nw_path_t path) {
    return path ? path->has_ipv4 : false;
}

bool nw_path_has_ipv6(nw_path_t path) {
    return path ? path->has_ipv6 : false;
}

bool nw_path_has_dns(nw_path_t path) {
    return path ? path->has_dns : false;
}

bool nw_path_uses_interface_type(nw_path_t path, nw_interface_type_t interface_type) {
    if (!path) return false;
    for (size_t i = 0; i < path->interface_count; i++) {
        if (path->interfaces[i]->type == interface_type) return true;
    }
    return false;
}

void nw_path_enumerate_interfaces(nw_path_t path, nw_path_enumerate_interfaces_block_t enumerate_block) {
    if (!path || !enumerate_block) return;
    for (size_t i = 0; i < path->interface_count; i++) {
        if (!enumerate_block(path->interfaces[i])) break;
    }
}

/* ---- nw_path_monitor ---- */

struct nw_path_monitor_s {
    struct nw_object_base base;
    pthread_mutex_t lock;
    bool filter_type;
    nw_interface_type_t type_filter;
    dispatch_queue_t queue;
    nw_path_monitor_update_handler_t update_handler;
    nw_path_monitor_cancel_handler_t cancel_handler;
    int route_fd;
    dispatch_source_t route_src;
    nw_sc_store_t sc_store;
    bool started;
    bool cancelled;
};

static void _deliver_path_update(nw_path_monitor_t m);

static void _sc_store_changed_cb(nw_sc_store_t store, nw_cf_ref_t changedKeys, void *info) {
    (void)store; (void)changedKeys;
    nw_path_monitor_t m = (nw_path_monitor_t)info;
    if (m) _deliver_path_update(m);
}

static void _path_monitor_dispose(void *p) {
    struct nw_path_monitor_s *m = (struct nw_path_monitor_s *)p;
    if (m->sc_store) {
        if (p_SCDynamicStoreSetDispatchQueue) p_SCDynamicStoreSetDispatchQueue(m->sc_store, NULL);
        if (p_CFRelease) p_CFRelease(m->sc_store);
        m->sc_store = NULL;
    }
    if (m->route_src) {
        dispatch_source_cancel(m->route_src);
        dispatch_release(m->route_src);
        m->route_src = NULL;
    } else if (m->route_fd >= 0) {
        close(m->route_fd);
        m->route_fd = -1;
    }
    if (m->update_handler) Block_release(m->update_handler);
    if (m->cancel_handler) Block_release(m->cancel_handler);
    if (m->queue) dispatch_release(m->queue);
    pthread_mutex_destroy(&m->lock);
}

nw_path_monitor_t nw_path_monitor_create(void) {
    struct nw_path_monitor_s *m = _nw_alloc(sizeof(*m), NW_KIND_PATH_MONITOR, _path_monitor_dispose);
    if (!m) return NULL;
    pthread_mutex_init(&m->lock, NULL);
    m->route_fd = -1;
    m->filter_type = false;
    return m;
}

nw_path_monitor_t nw_path_monitor_create_with_type(nw_interface_type_t required_interface_type) {
    nw_path_monitor_t m = nw_path_monitor_create();
    if (!m) return NULL;
    m->filter_type = true;
    m->type_filter = required_interface_type;
    return m;
}

void nw_path_monitor_set_queue(nw_path_monitor_t monitor, dispatch_queue_t queue) {
    if (!monitor) return;
    pthread_mutex_lock(&monitor->lock);
    if (monitor->queue) dispatch_release(monitor->queue);
    if (queue) dispatch_retain(queue);
    monitor->queue = queue;
    pthread_mutex_unlock(&monitor->lock);
}

void nw_path_monitor_set_update_handler(nw_path_monitor_t monitor, nw_path_monitor_update_handler_t update_handler) {
    if (!monitor) return;
    pthread_mutex_lock(&monitor->lock);
    if (monitor->update_handler) Block_release(monitor->update_handler);
    monitor->update_handler = update_handler ? Block_copy(update_handler) : NULL;
    pthread_mutex_unlock(&monitor->lock);
}

void nw_path_monitor_set_cancel_handler(nw_path_monitor_t monitor, nw_path_monitor_cancel_handler_t cancel_handler) {
    if (!monitor) return;
    pthread_mutex_lock(&monitor->lock);
    if (monitor->cancel_handler) Block_release(monitor->cancel_handler);
    monitor->cancel_handler = cancel_handler ? Block_copy(cancel_handler) : NULL;
    pthread_mutex_unlock(&monitor->lock);
}

static void _deliver_path_update(nw_path_monitor_t m) {
    pthread_mutex_lock(&m->lock);
    if (m->cancelled || !m->update_handler) {
        pthread_mutex_unlock(&m->lock);
        return;
    }
    nw_path_monitor_update_handler_t h = Block_copy(m->update_handler);
    bool filt = m->filter_type;
    nw_interface_type_t ftype = m->type_filter;
    pthread_mutex_unlock(&m->lock);

    nw_path_t snap = _nw_path_snapshot_create(filt, ftype);
    if (snap) {
        h(snap);
        nw_release(snap);
    }
    Block_release(h);
}

void nw_path_monitor_start(nw_path_monitor_t monitor) {
    if (!monitor) return;
    pthread_mutex_lock(&monitor->lock);
    if (monitor->started || monitor->cancelled) {
        pthread_mutex_unlock(&monitor->lock);
        return;
    }
    monitor->started = true;
    if (!monitor->queue) {
        monitor->queue = dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
        dispatch_retain(monitor->queue);
    }
    dispatch_queue_t q = monitor->queue;
    nw_retain(monitor);

    /* 1. Open PF_ROUTE socket to watch live routing/interface changes via kqueue/libdispatch */
    int rfd = socket(PF_ROUTE, SOCK_RAW, 0);
    if (rfd >= 0) {
        int fl = fcntl(rfd, F_GETFL, 0);
        fcntl(rfd, F_SETFL, fl | O_NONBLOCK);
        monitor->route_fd = rfd;
        dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, (uintptr_t)rfd, 0, q);
        if (src) {
            monitor->route_src = src;
            nw_retain(monitor);
            dispatch_source_set_event_handler(src, ^{
                char rbuf[2048];
                while (read(rfd, rbuf, sizeof(rbuf)) > 0) {}
                _deliver_path_update(monitor);
            });
            dispatch_source_set_cancel_handler(src, ^{
                close(rfd);
                nw_release(monitor);
            });
            dispatch_resume(src);
        } else {
            close(rfd);
            monitor->route_fd = -1;
        }
    }

    /* 2. Subscribe to configd SCDynamicStore global network keys if available */
    pthread_once(&g_sc_once, _sc_load_once);
    if (p_SCDynamicStoreCreate && p_SCDynamicStoreSetNotificationKeys &&
        p_SCDynamicStoreSetDispatchQueue && p_CFStringCreateWithCString &&
        p_CFArrayCreate && p_CFRelease) {
        nw_cf_ref_t name = p_CFStringCreateWithCString(NULL, "nw_path_monitor", 0x08000100u);
        if (name) {
            nw_sc_context_t ctx = { 0, monitor, NULL, NULL, NULL };
            nw_sc_store_t store = p_SCDynamicStoreCreate(NULL, name, _sc_store_changed_cb, &ctx);
            p_CFRelease(name);
            if (store) {
                nw_cf_ref_t k1 = p_CFStringCreateWithCString(NULL, "State:/Network/Global/IPv4", 0x08000100u);
                nw_cf_ref_t k2 = p_CFStringCreateWithCString(NULL, "State:/Network/Global/IPv6", 0x08000100u);
                nw_cf_ref_t k3 = p_CFStringCreateWithCString(NULL, "State:/Network/Global/DNS", 0x08000100u);
                const void *keys[3] = { k1, k2, k3 };
                nw_cf_ref_t arr = (k1 && k2 && k3) ? p_CFArrayCreate(NULL, keys, 3, NULL) : NULL;
                if (arr) {
                    p_SCDynamicStoreSetNotificationKeys(store, arr, NULL);
                    p_CFRelease(arr);
                }
                if (k1) p_CFRelease(k1);
                if (k2) p_CFRelease(k2);
                if (k3) p_CFRelease(k3);
                p_SCDynamicStoreSetDispatchQueue(store, q);
                monitor->sc_store = store;
            }
        }
    }

    pthread_mutex_unlock(&monitor->lock);

    dispatch_async(q, ^{
        _deliver_path_update(monitor);
        nw_release(monitor);
    });
}

void nw_path_monitor_cancel(nw_path_monitor_t monitor) {
    if (!monitor) return;
    pthread_mutex_lock(&monitor->lock);
    if (monitor->cancelled) {
        pthread_mutex_unlock(&monitor->lock);
        return;
    }
    monitor->cancelled = true;
    dispatch_source_t src = monitor->route_src;
    monitor->route_src = NULL;
    monitor->route_fd = -1;
    nw_sc_store_t sc = monitor->sc_store;
    monitor->sc_store = NULL;
    nw_path_monitor_cancel_handler_t ch = monitor->cancel_handler ? Block_copy(monitor->cancel_handler) : NULL;
    dispatch_queue_t q = monitor->queue;
    if (q) dispatch_retain(q);
    pthread_mutex_unlock(&monitor->lock);

    if (sc) {
        if (p_SCDynamicStoreSetDispatchQueue) p_SCDynamicStoreSetDispatchQueue(sc, NULL);
        if (p_CFRelease) p_CFRelease(sc);
    }
    if (src) {
        dispatch_source_cancel(src);
        dispatch_release(src);
    }
    if (ch) {
        if (q) {
            dispatch_async(q, ^{ ch(); Block_release(ch); dispatch_release(q); });
        } else {
            ch();
            Block_release(ch);
        }
    } else if (q) {
        dispatch_release(q);
    }
}
