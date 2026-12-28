// SPDX-License-Identifier: MPL-2.0
// PrivateFrameworks/NetworkStatistics/NetworkStatistics.c
// Live TCP/UDP source descriptions backed by proc_pidfdinfo(PROC_PIDFDSOCKETINFO).

#include "NetworkStatistics.h"

#include <Block.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/proc_info.h>
#include <sys/socket.h>
#include <unistd.h>

extern int proc_listallpids(void *buffer, int buffersize);
extern int proc_pidinfo(int pid, int flavor, uint64_t arg, void *buffer,
    int buffersize);
extern int proc_pidfdinfo(int pid, int fd, int flavor, void *buffer,
    int buffersize);
extern int proc_pidpath(int pid, void *buffer, uint32_t buffersize);

struct NStatSource {
    struct NStatSource *next;
    struct NStatManager *manager;
    int32_t pid;
    int32_t fd;
    uint64_t gencnt;
    uint32_t family;
    uint32_t protocol;
    NStatSourceDescriptionBlock description_block;
    NStatSourceRemovedBlock removed_block;
};

struct NStatManager {
    dispatch_queue_t queue;
    NStatManagerClientCallback client_callback;
    dispatch_source_t timer;
    int all_tcp;
    int all_udp;
    struct NStatSource *sources;
};

typedef struct {
    int32_t pid;
    int32_t fd;
    uint64_t gencnt;
    uint32_t family;
    uint32_t protocol;
    struct socket_fdinfo info;
} nstat_socket_t;

static int
nstat_protocol(const struct socket_fdinfo *info)
{
    if (info->psi.soi_family != AF_INET && info->psi.soi_family != AF_INET6) {
        return 0;
    }
    if (info->psi.soi_type == SOCK_STREAM || info->psi.soi_protocol == IPPROTO_TCP) {
        return IPPROTO_TCP;
    }
    if (info->psi.soi_type == SOCK_DGRAM || info->psi.soi_protocol == IPPROTO_UDP) {
        return IPPROTO_UDP;
    }
    return 0;
}

static int
nstat_enumerate_protocol(int protocol, nstat_socket_t **result, int *count)
{
    int capacity = proc_listallpids(NULL, 0);
    if (capacity <= 0) {
        *result = NULL;
        *count = 0;
        return 0;
    }
    capacity += 64;
    int *pids = calloc((size_t)capacity, sizeof(*pids));
    if (pids == NULL) {
        return -1;
    }
    int npids = proc_listallpids(pids, capacity * (int)sizeof(*pids));
    if (npids < 0) {
        npids = 0;
    }
    int out_count = 0;
    int out_capacity = 16;
    nstat_socket_t *out = calloc((size_t)out_capacity, sizeof(*out));
    if (out == NULL) {
        free(pids);
        return -1;
    }

    for (int i = 0; i < npids && i < capacity; i++) {
        int pid = pids[i];
        if (pid <= 0) {
            continue;
        }
        int raw_size = proc_pidinfo(pid, PROC_PIDLISTFDS, 0, NULL, 0);
        if (raw_size <= 0) {
            continue;
        }
        int fds_size = raw_size + 16 * (int)sizeof(struct proc_fdinfo);
        struct proc_fdinfo *fds = calloc(1, (size_t)fds_size);
        if (fds == NULL) {
            continue;
        }
        int raw_got = proc_pidinfo(pid, PROC_PIDLISTFDS, 0, fds, fds_size);
        if (raw_got > 0) {
            int nfds = raw_got / (int)sizeof(struct proc_fdinfo);
            for (int j = 0; j < nfds; j++) {
                if (fds[j].proc_fdtype != PROX_FDTYPE_SOCKET) {
                    continue;
                }
                struct socket_fdinfo info;
                memset(&info, 0, sizeof(info));
                int sr = proc_pidfdinfo(pid, fds[j].proc_fd,
                    PROC_PIDFDSOCKETINFO, &info, (int)sizeof(info));
                if (sr != (int)sizeof(info) || nstat_protocol(&info) != protocol) {
                    continue;
                }
                if (out_count == out_capacity) {
                    int new_capacity = out_capacity * 2;
                    nstat_socket_t *grown = realloc(out,
                        (size_t)new_capacity * sizeof(*out));
                    if (grown == NULL) {
                        continue;
                    }
                    out = grown;
                    out_capacity = new_capacity;
                }
                nstat_socket_t *record = &out[out_count++];
                memset(record, 0, sizeof(*record));
                record->pid = pid;
                record->fd = fds[j].proc_fd;
                record->gencnt = info.psi.soi_proto.pri_in.insi_gencnt;
                record->family = (uint32_t)info.psi.soi_family;
                record->protocol = (uint32_t)protocol;
                record->info = info;
            }
        }
        free(fds);
    }
    free(pids);
    *result = out;
    *count = out_count;
    return 0;
}

static int
nstat_fetch_socket(int32_t pid, int32_t fd, struct socket_fdinfo *info)
{
    memset(info, 0, sizeof(*info));
    int sr = proc_pidfdinfo(pid, fd, PROC_PIDFDSOCKETINFO, info,
        (int)sizeof(*info));
    return sr == (int)sizeof(*info) ? 0 : -1;
}

static int
nstat_socket_matches(const nstat_socket_t *socket, const struct NStatSource *source)
{
    return socket->pid == source->pid && socket->fd == source->fd &&
        socket->gencnt == source->gencnt &&
        socket->protocol == source->protocol && socket->family == source->family;
}

static int
nstat_fill_sockaddr(const struct socket_fdinfo *info, int remote,
    struct sockaddr_storage *storage)
{
    memset(storage, 0, sizeof(*storage));
    const struct in_sockinfo *in = &info->psi.soi_proto.pri_in;
    if (info->psi.soi_family == AF_INET) {
        struct sockaddr_in *sin = (struct sockaddr_in *)storage;
        sin->sin_len = sizeof(*sin);
        sin->sin_family = AF_INET;
        sin->sin_port = (in_port_t)(remote ? in->insi_fport : in->insi_lport);
        memcpy(&sin->sin_addr,
            remote ? &in->insi_faddr.ina_46.i46a_addr4 :
                     &in->insi_laddr.ina_46.i46a_addr4,
            sizeof(sin->sin_addr));
        return 1;
    }
    if (info->psi.soi_family == AF_INET6) {
        struct sockaddr_in6 *sin6 = (struct sockaddr_in6 *)storage;
        sin6->sin6_len = sizeof(*sin6);
        sin6->sin6_family = AF_INET6;
        sin6->sin6_port = (in_port_t)(remote ? in->insi_fport : in->insi_lport);
        memcpy(&sin6->sin6_addr,
            remote ? &in->insi_faddr.ina_6 : &in->insi_laddr.ina_6,
            sizeof(sin6->sin6_addr));
        return 1;
    }
    return 0;
}

static CFStringRef
nstat_tcp_state(const struct socket_fdinfo *info)
{
    if (info->psi.soi_protocol != IPPROTO_TCP ||
        info->psi.soi_kind != SOCKINFO_TCP) {
        return CFSTR("");
    }
    switch (info->psi.soi_proto.pri_tcp.tcpsi_state) {
    case TSI_S_CLOSED: return CFSTR("CLOSED");
    case TSI_S_LISTEN: return CFSTR("LISTEN");
    case TSI_S_SYN_SENT: return CFSTR("SYN_SENT");
    case TSI_S_SYN_RECEIVED: return CFSTR("SYN_RECEIVED");
    case TSI_S_ESTABLISHED: return CFSTR("ESTABLISHED");
    case TSI_S__CLOSE_WAIT: return CFSTR("CLOSE_WAIT");
    case TSI_S_FIN_WAIT_1: return CFSTR("FIN_WAIT_1");
    case TSI_S_CLOSING: return CFSTR("CLOSING");
    case TSI_S_LAST_ACK: return CFSTR("LAST_ACK");
    case TSI_S_FIN_WAIT_2: return CFSTR("FIN_WAIT_2");
    case TSI_S_TIME_WAIT: return CFSTR("TIME_WAIT");
    default: return CFSTR("CLOSED");
    }
}

static void
nstat_dictionary_set_int(CFMutableDictionaryRef dict, CFStringRef key, int64_t value)
{
    CFNumberRef number = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type,
        &value);
    if (number != NULL) {
        CFDictionarySetValue(dict, key, number);
        CFRelease(number);
    }
}

static void
nstat_dictionary_set_data(CFMutableDictionaryRef dict, CFStringRef key,
    const void *bytes, CFIndex length)
{
    CFDataRef data = CFDataCreate(kCFAllocatorDefault, bytes, length);
    if (data != NULL) {
        CFDictionarySetValue(dict, key, data);
        CFRelease(data);
    }
}

static void
nstat_dictionary_set_string(CFMutableDictionaryRef dict, CFStringRef key,
    const char *value)
{
    CFStringRef string = CFStringCreateWithCString(kCFAllocatorDefault,
        value != NULL ? value : "", kCFStringEncodingUTF8);
    if (string != NULL) {
        CFDictionarySetValue(dict, key, string);
        CFRelease(string);
    }
}

static void
nstat_source_query(struct NStatSource *source)
{
    if (source == NULL || source->description_block == NULL) {
        return;
    }
    struct socket_fdinfo info;
    if (nstat_fetch_socket(source->pid, source->fd, &info) != 0) {
        return;
    }
    if (info.psi.soi_proto.pri_in.insi_gencnt != source->gencnt ||
        nstat_protocol(&info) != (int)source->protocol ||
        (uint32_t)info.psi.soi_family != source->family) {
        return;
    }

    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(kCFAllocatorDefault,
        0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (dict == NULL) {
        return;
    }
    nstat_dictionary_set_int(dict, CFSTR("processID"), source->pid);
    nstat_dictionary_set_int(dict, CFSTR("epid"), source->pid);

    char path[PROC_PIDPATHINFO_MAXSIZE];
    char name[64] = "";
    if (proc_pidpath(source->pid, path, sizeof(path)) > 0) {
        const char *base = strrchr(path, '/');
        base = base != NULL ? base + 1 : path;
        strlcpy(name, base, sizeof(name));
    }
    nstat_dictionary_set_string(dict, CFSTR("processName"), name);
    nstat_dictionary_set_string(dict, CFSTR("provider"),
        source->protocol == IPPROTO_TCP ? "TCP" : "UDP");
    char state_buffer[32] = "";
    CFStringRef state = nstat_tcp_state(&info);
    if (state != NULL) {
        CFStringGetCString(state, state_buffer, sizeof(state_buffer),
            kCFStringEncodingUTF8);
    }
    nstat_dictionary_set_string(dict, CFSTR("TCPState"), state_buffer);

    struct sockaddr_storage local;
    struct sockaddr_storage remote;
    if (nstat_fill_sockaddr(&info, 0, &local)) {
        nstat_dictionary_set_data(dict, CFSTR("localAddress"), &local,
            source->family == AF_INET ? sizeof(struct sockaddr_in) :
                sizeof(struct sockaddr_in6));
    }
    if (nstat_fill_sockaddr(&info, 1, &remote)) {
        nstat_dictionary_set_data(dict, CFSTR("remoteAddress"), &remote,
            source->family == AF_INET ? sizeof(struct sockaddr_in) :
                sizeof(struct sockaddr_in6));
    }
    nstat_dictionary_set_int(dict, CFSTR("rxBytes"), info.psi.soi_rcv.sbi_cc);
    nstat_dictionary_set_int(dict, CFSTR("txBytes"), info.psi.soi_snd.sbi_cc);

    source->description_block(dict);
    CFRelease(dict);
}

static void
nstat_source_destroy(struct NStatSource *source)
{
    if (source->description_block != NULL) {
        Block_release(source->description_block);
    }
    if (source->removed_block != NULL) {
        Block_release(source->removed_block);
    }
    free(source);
}

static void
nstat_scan(struct NStatManager *manager)
{
    nstat_socket_t *sockets = NULL;
    int nsockets = 0;
    if (manager->all_tcp || manager->all_udp) {
        nstat_socket_t *tcp = NULL, *udp = NULL;
        int ntcp = 0, nudp = 0;
        if (manager->all_tcp) {
            nstat_enumerate_protocol(IPPROTO_TCP, &tcp, &ntcp);
        }
        if (manager->all_udp) {
            nstat_enumerate_protocol(IPPROTO_UDP, &udp, &nudp);
        }
        nsockets = ntcp + nudp;
        if (nsockets > 0) {
            sockets = calloc((size_t)nsockets, sizeof(*sockets));
            if (sockets != NULL) {
                if (ntcp > 0) {
                    memcpy(sockets, tcp, (size_t)ntcp * sizeof(*tcp));
                }
                if (nudp > 0) {
                    memcpy(sockets + ntcp, udp, (size_t)nudp * sizeof(*udp));
                }
            } else {
                nsockets = 0;
            }
        }
        free(tcp);
        free(udp);
    }

    struct NStatSource **link = &manager->sources;
    while (*link != NULL) {
        struct NStatSource *source = *link;
        int found = 0;
        for (int i = 0; i < nsockets; i++) {
            if (nstat_socket_matches(&sockets[i], source)) {
                found = 1;
                break;
            }
        }
        if (!found) {
            *link = source->next;
            if (source->removed_block != NULL) {
                source->removed_block();
            }
            nstat_source_destroy(source);
        } else {
            link = &source->next;
        }
    }

    for (int i = 0; i < nsockets; i++) {
        int found = 0;
        for (struct NStatSource *source = manager->sources; source != NULL;
            source = source->next) {
            if (nstat_socket_matches(&sockets[i], source)) {
                found = 1;
                break;
            }
        }
        if (found) {
            continue;
        }
        struct NStatSource *source = calloc(1, sizeof(*source));
        if (source == NULL) {
            continue;
        }
        source->manager = manager;
        source->pid = sockets[i].pid;
        source->fd = sockets[i].fd;
        source->gencnt = sockets[i].gencnt;
        source->family = sockets[i].family;
        source->protocol = sockets[i].protocol;
        source->next = manager->sources;
        manager->sources = source;
        if (manager->client_callback != NULL) {
            manager->client_callback(source);
        }
    }
    free(sockets);
}

static void
nstat_enable_protocol(struct NStatManager *manager, int protocol)
{
    if (protocol == IPPROTO_TCP) {
        manager->all_tcp = 1;
    } else {
        manager->all_udp = 1;
    }
    nstat_scan(manager);
}

NStatManagerRef
NStatManagerCreate(CFAllocatorRef allocator, dispatch_queue_t queue,
    NStatManagerClientCallback callback)
{
    (void)allocator;
    struct NStatManager *manager = calloc(1, sizeof(*manager));
    if (manager == NULL) {
        return NULL;
    }
    manager->queue = queue != NULL ? queue :
        dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0);
    manager->client_callback = callback != NULL ? Block_copy(callback) : NULL;

    manager->timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0,
        manager->queue);
    if (manager->timer != NULL) {
        dispatch_source_set_timer(manager->timer,
            dispatch_time(DISPATCH_TIME_NOW, 500 * NSEC_PER_MSEC),
            500 * NSEC_PER_MSEC, 100 * NSEC_PER_MSEC);
        dispatch_source_set_event_handler(manager->timer, ^{
            nstat_scan(manager);
        });
        dispatch_resume(manager->timer);
    }
    return manager;
}

void
NStatManagerAddAllTCP(NStatManagerRef manager_ref)
{
    if (manager_ref == NULL) {
        return;
    }
    struct NStatManager *manager = manager_ref;
    dispatch_async(manager->queue, ^{
        nstat_enable_protocol(manager, IPPROTO_TCP);
    });
}

void
NStatManagerAddAllUDP(NStatManagerRef manager_ref)
{
    if (manager_ref == NULL) {
        return;
    }
    struct NStatManager *manager = manager_ref;
    dispatch_async(manager->queue, ^{
        nstat_enable_protocol(manager, IPPROTO_UDP);
    });
}

void
NStatSourceSetDescriptionBlock(NStatSourceRef source_ref,
    NStatSourceDescriptionBlock block)
{
    if (source_ref == NULL) {
        return;
    }
    if (source_ref->description_block != NULL) {
        Block_release(source_ref->description_block);
    }
    source_ref->description_block = block != NULL ? Block_copy(block) : NULL;
}

void
NStatSourceSetRemovedBlock(NStatSourceRef source_ref,
    NStatSourceRemovedBlock block)
{
    if (source_ref == NULL) {
        return;
    }
    if (source_ref->removed_block != NULL) {
        Block_release(source_ref->removed_block);
    }
    source_ref->removed_block = block != NULL ? Block_copy(block) : NULL;
}

void
NStatSourceQueryDescription(NStatSourceRef source_ref)
{
    nstat_source_query(source_ref);
}
