/* SPDX-License-Identifier: MPL-2.0 */
#include "nw_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <net/route.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <Block.h>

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

nw_path_t _nw_path_snapshot_create(bool filter_type, nw_interface_type_t type_filter) {
    struct nw_path_s *path = _nw_alloc(sizeof(*path), NW_KIND_PATH, _path_dispose);
    if (!path) return NULL;

    struct ifaddrs *ifap = NULL;
    if (getifaddrs(&ifap) == 0 && ifap) {
        size_t cap = 16;
        path->interfaces = calloc(cap, sizeof(nw_interface_t));
        for (struct ifaddrs *ifa = ifap; ifa; ifa = ifa->ifa_next) {
            if (!ifa->ifa_name || !ifa->ifa_addr) continue;
            if (!(ifa->ifa_flags & IFF_UP)) continue;
            int fam = ifa->ifa_addr->sa_family;
            if (fam != AF_INET && fam != AF_INET6) continue;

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
    path->status = (path->interface_count > 0 && (path->has_ipv4 || path->has_ipv6))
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
    bool started;
    bool cancelled;
};

static void _path_monitor_dispose(void *p) {
    struct nw_path_monitor_s *m = (struct nw_path_monitor_s *)p;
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

    /* Open PF_ROUTE socket to watch live routing/interface changes via kqueue/libdispatch */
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
    nw_path_monitor_cancel_handler_t ch = monitor->cancel_handler ? Block_copy(monitor->cancel_handler) : NULL;
    dispatch_queue_t q = monitor->queue;
    if (q) dispatch_retain(q);
    pthread_mutex_unlock(&monitor->lock);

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
