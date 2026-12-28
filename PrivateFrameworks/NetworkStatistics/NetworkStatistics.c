// SPDX-License-Identifier: MPL-2.0
// Contributor name: EdenOS Contributors
// Contributor email: contributors@edenos.dev
// Year: 2026
//
// Live TCP/UDP source descriptions and counters from the XNU
// com.apple.network.statistics kernel control (bsd/net/ntstat.c).

#include "NetworkStatistics.h"

#include <Block.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <net/ntstat.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/kern_control.h>
#include <sys/socket.h>
#include <sys/sys_domain.h>
#include <unistd.h>

#define NSTAT_RECEIVE_BUFFER_SIZE 65536

struct NStatSource {
    struct NStatSource *next;
    struct NStatManager *manager;
    nstat_src_ref_t srcref;
    nstat_provider_id_t provider;
    uint32_t pid;
    uint32_t epid;
    char process_name[64];
    struct sockaddr_storage local_address;
    socklen_t local_address_length;
    struct sockaddr_storage remote_address;
    socklen_t remote_address_length;
    uint32_t tcp_state;
    uint64_t rx_packets;
    uint64_t rx_bytes;
    uint64_t tx_packets;
    uint64_t tx_bytes;
    int seen;
    int query_requested;
    NStatSourceDescriptionBlock description_block;
    NStatSourceRemovedBlock removed_block;
};

struct NStatManager {
    dispatch_queue_t queue;
    NStatManagerClientCallback client_callback;
    dispatch_source_t timer;
    int netstat_fd;
    unsigned char *receive_buffer;
    uint64_t next_context;
    int all_tcp;
    int all_udp;
    struct NStatSource *sources;
};

static int
nstat_open_control_socket(void)
{
    int fd = socket(PF_SYSTEM, SOCK_DGRAM, SYSPROTO_CONTROL);
    if (fd < 0) {
        return -1;
    }
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));

    struct ctl_info ctl;
    memset(&ctl, 0, sizeof(ctl));
    strlcpy(ctl.ctl_name, NET_STAT_CONTROL_NAME, sizeof(ctl.ctl_name));
    if (ioctl(fd, CTLIOCGINFO, &ctl) < 0) {
        close(fd);
        return -1;
    }

    struct sockaddr_ctl sc;
    memset(&sc, 0, sizeof(sc));
    sc.sc_len = sizeof(sc);
    sc.sc_family = AF_SYSTEM;
    sc.ss_sysaddr = SYSPROTO_CONTROL;
    sc.sc_id = ctl.ctl_id;
    sc.sc_unit = 0;
    if (connect(fd, (struct sockaddr *)&sc, sizeof(sc)) < 0) {
        close(fd);
        return -1;
    }

    int receive_size = 512 * 1024;
    setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &receive_size, sizeof(receive_size));
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0) {
        fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    }
    return fd;
}

static int
nstat_send_message(int fd, const void *message, size_t length)
{
    ssize_t sent;
    do {
        sent = send(fd, message, length, 0);
    } while (sent < 0 && errno == EINTR);
    return sent == (ssize_t)length ? 0 : -1;
}

static int
nstat_add_all_sources(struct NStatManager *manager, nstat_provider_id_t provider)
{
    if (manager->netstat_fd < 0) {
        return -1;
    }
    nstat_msg_add_all_srcs request;
    memset(&request, 0, sizeof(request));
    request.hdr.context = ++manager->next_context;
    request.hdr.type = NSTAT_MSG_TYPE_ADD_ALL_SRCS;
    request.hdr.length = sizeof(request);
    request.filter = NSTAT_FILTER_SUPPRESS_SRC_ADDED;
    request.events = 0;
    request.provider = provider;
    return nstat_send_message(manager->netstat_fd, &request, sizeof(request));
}

static struct NStatSource *
nstat_find_source(struct NStatManager *manager, nstat_src_ref_t srcref)
{
    for (struct NStatSource *source = manager->sources; source != NULL;
         source = source->next) {
        if (source->srcref == srcref) {
            return source;
        }
    }
    return NULL;
}

static const char *
nstat_tcp_state_name(uint32_t state)
{
    switch (state) {
    case 0: return "CLOSED";
    case 1: return "LISTEN";
    case 2: return "SYN_SENT";
    case 3: return "SYN_RECEIVED";
    case 4: return "ESTABLISHED";
    case 5: return "CLOSE_WAIT";
    case 6: return "FIN_WAIT_1";
    case 7: return "CLOSING";
    case 8: return "LAST_ACK";
    case 9: return "FIN_WAIT_2";
    case 10: return "TIME_WAIT";
    default: return "CLOSED";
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
nstat_copy_address(const void *input, struct sockaddr_storage *storage,
    socklen_t *length)
{
    memset(storage, 0, sizeof(*storage));
    *length = 0;
    const struct sockaddr *sa = (const struct sockaddr *)input;
    if (sa->sa_family == AF_INET) {
        memcpy(storage, sa, sizeof(struct sockaddr_in));
        *length = sizeof(struct sockaddr_in);
    } else if (sa->sa_family == AF_INET6) {
        memcpy(storage, sa, sizeof(struct sockaddr_in6));
        *length = sizeof(struct sockaddr_in6);
    }
}

static void
nstat_source_update(struct NStatManager *manager,
    const nstat_msg_src_update_hdr *header, const unsigned char *data,
    size_t data_length)
{
    if (header->provider == NSTAT_PROVIDER_TCP_KERNEL) {
        if (data_length < sizeof(nstat_tcp_descriptor)) {
            return;
        }
    } else if (header->provider == NSTAT_PROVIDER_UDP_KERNEL) {
        if (data_length < sizeof(nstat_udp_descriptor)) {
            return;
        }
    } else {
        return;
    }
    struct NStatSource *source = nstat_find_source(manager, header->srcref);
    int is_new = source == NULL;
    if (is_new) {
        source = calloc(1, sizeof(*source));
        if (source == NULL) {
            return;
        }
        source->manager = manager;
        source->srcref = header->srcref;
        source->provider = header->provider;
        source->next = manager->sources;
        manager->sources = source;
    }

    source->seen = 1;
    source->rx_packets = header->counts.nstat_rxpackets;
    source->rx_bytes = header->counts.nstat_rxbytes;
    source->tx_packets = header->counts.nstat_txpackets;
    source->tx_bytes = header->counts.nstat_txbytes;

    if (header->provider == NSTAT_PROVIDER_TCP_KERNEL) {
        nstat_tcp_descriptor descriptor;
        memcpy(&descriptor, data, sizeof(descriptor));
        source->pid = descriptor.pid;
        source->epid = descriptor.epid;
        strlcpy(source->process_name, descriptor.pname,
            sizeof(source->process_name));
        source->tcp_state = descriptor.state;
        nstat_copy_address(&descriptor.local, &source->local_address,
            &source->local_address_length);
        nstat_copy_address(&descriptor.remote, &source->remote_address,
            &source->remote_address_length);
    } else {
        nstat_udp_descriptor descriptor;
        memcpy(&descriptor, data, sizeof(descriptor));
        source->pid = descriptor.pid;
        source->epid = descriptor.epid;
        strlcpy(source->process_name, descriptor.pname,
            sizeof(source->process_name));
        source->tcp_state = 0;
        nstat_copy_address(&descriptor.local, &source->local_address,
            &source->local_address_length);
        nstat_copy_address(&descriptor.remote, &source->remote_address,
            &source->remote_address_length);
    }

    if (is_new && manager->client_callback != NULL) {
        manager->client_callback(source);
    }
}

static int
nstat_source_is_tcp(const struct NStatSource *source)
{
    return source->provider == NSTAT_PROVIDER_TCP_KERNEL;
}

static void
nstat_source_deliver(struct NStatSource *source)
{
    if (source->description_block == NULL) {
        return;
    }
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(kCFAllocatorDefault,
        0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (dict == NULL) {
        return;
    }
    int protocol = nstat_source_is_tcp(source) ? IPPROTO_TCP : IPPROTO_UDP;
    nstat_dictionary_set_int(dict, CFSTR("processID"), source->pid);
    nstat_dictionary_set_int(dict, CFSTR("epid"), source->epid);
    nstat_dictionary_set_string(dict, CFSTR("processName"), source->process_name);
    nstat_dictionary_set_string(dict, CFSTR("provider"),
        protocol == IPPROTO_TCP ? "TCP" : "UDP");
    nstat_dictionary_set_string(dict, CFSTR("TCPState"),
        protocol == IPPROTO_TCP ? nstat_tcp_state_name(source->tcp_state) : "");
    if (source->local_address_length > 0) {
        nstat_dictionary_set_data(dict, CFSTR("localAddress"),
            &source->local_address, source->local_address_length);
    }
    if (source->remote_address_length > 0) {
        nstat_dictionary_set_data(dict, CFSTR("remoteAddress"),
            &source->remote_address, source->remote_address_length);
    }
    nstat_dictionary_set_int(dict, CFSTR("rxPackets"),
        (int64_t)source->rx_packets);
    nstat_dictionary_set_int(dict, CFSTR("txPackets"),
        (int64_t)source->tx_packets);
    nstat_dictionary_set_int(dict, CFSTR("rxBytes"),
        (int64_t)source->rx_bytes);
    nstat_dictionary_set_int(dict, CFSTR("txBytes"),
        (int64_t)source->tx_bytes);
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
nstat_handle_message(struct NStatManager *manager, const unsigned char *message,
    size_t available, uint64_t query_context, int *query_done, int *query_error)
{
    if (available < sizeof(nstat_msg_hdr)) {
        return;
    }
    nstat_msg_hdr header;
    memcpy(&header, message, sizeof(header));
    if (header.length < sizeof(header) || header.length > available) {
        return;
    }

    switch (header.type) {
    case NSTAT_MSG_TYPE_SUCCESS:
        if (header.context == query_context) {
            *query_done = 1;
        }
        break;
    case NSTAT_MSG_TYPE_ERROR:
        if (header.context == query_context) {
            *query_done = 1;
            if (header.length >= sizeof(nstat_msg_error)) {
                nstat_msg_error error_message;
                memcpy(&error_message, message, sizeof(error_message));
                *query_error = (int)error_message.error;
            }
        }
        break;
    case NSTAT_MSG_TYPE_SRC_UPDATE: {
        if (header.length < offsetof(nstat_msg_src_update, data)) {
            break;
        }
        nstat_msg_src_update_hdr update_header;
        memcpy(&update_header, message, sizeof(update_header));
        if (update_header.provider != NSTAT_PROVIDER_TCP_KERNEL &&
            update_header.provider != NSTAT_PROVIDER_UDP_KERNEL) {
            break;
        }
        size_t data_offset = offsetof(nstat_msg_src_update, data);
        size_t data_length = header.length - data_offset;
        nstat_source_update(manager, &update_header, message + data_offset,
            data_length);
        break;
    }
    default:
        break;
    }
}

static void
nstat_poll(struct NStatManager *manager)
{
    if (manager->netstat_fd < 0 || manager->receive_buffer == NULL ||
        (!manager->all_tcp && !manager->all_udp)) {
        return;
    }

    nstat_msg_query_src_req request;
    memset(&request, 0, sizeof(request));
    uint64_t query_context = ++manager->next_context;
    request.hdr.context = query_context;
    request.hdr.type = NSTAT_MSG_TYPE_GET_UPDATE;
    request.hdr.length = sizeof(request);
    request.srcref = NSTAT_SRC_REF_ALL;
    if (nstat_send_message(manager->netstat_fd, &request, sizeof(request)) != 0) {
        return;
    }

    for (struct NStatSource *source = manager->sources; source != NULL;
         source = source->next) {
        source->seen = 0;
    }

    int query_done = 0;
    int query_error = 0;
    uint64_t deadline_ms = 1000;
    for (uint64_t waited = 0; !query_done && waited < deadline_ms; waited += 20) {
        ssize_t received;
        do {
            received = recv(manager->netstat_fd, manager->receive_buffer,
                NSTAT_RECEIVE_BUFFER_SIZE, 0);
        } while (received < 0 && errno == EINTR);
        if (received > 0) {
            size_t offset = 0;
            size_t total = (size_t)received;
            while (offset + sizeof(nstat_msg_hdr) <= total) {
                nstat_msg_hdr header;
                memcpy(&header, manager->receive_buffer + offset, sizeof(header));
                if (header.length < sizeof(header) ||
                    offset + header.length > total) {
                    break;
                }
                nstat_handle_message(manager, manager->receive_buffer + offset,
                    header.length, query_context, &query_done, &query_error);
                offset += header.length;
            }
            if (query_done) {
                break;
            }
            continue;
        }
        if (received < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
            break;
        }
        struct pollfd descriptor;
        descriptor.fd = manager->netstat_fd;
        descriptor.events = POLLIN;
        descriptor.revents = 0;
        int polled = poll(&descriptor, 1, 20);
        if (polled < 0 && errno != EINTR) {
            break;
        }
    }

    if (!query_done || query_error != 0) {
        return;
    }

    struct NStatSource **link = &manager->sources;
    while (*link != NULL) {
        struct NStatSource *source = *link;
        if (!source->seen) {
            *link = source->next;
            if (source->removed_block != NULL) {
                source->removed_block();
            }
            nstat_source_destroy(source);
        } else {
            if (source->query_requested) {
                source->query_requested = 0;
                nstat_source_deliver(source);
            }
            link = &source->next;
        }
    }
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
    manager->receive_buffer = malloc(NSTAT_RECEIVE_BUFFER_SIZE);
    manager->netstat_fd = nstat_open_control_socket();

    manager->timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0,
        manager->queue);
    if (manager->timer != NULL) {
        dispatch_source_set_timer(manager->timer,
            dispatch_time(DISPATCH_TIME_NOW, 500 * NSEC_PER_MSEC),
            500 * NSEC_PER_MSEC, 100 * NSEC_PER_MSEC);
        dispatch_source_set_event_handler(manager->timer, ^{
            nstat_poll(manager);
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
        manager->all_tcp = 1;
        if (manager->netstat_fd < 0) {
            manager->netstat_fd = nstat_open_control_socket();
        }
        nstat_add_all_sources(manager, NSTAT_PROVIDER_TCP_KERNEL);
        nstat_poll(manager);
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
        manager->all_udp = 1;
        if (manager->netstat_fd < 0) {
            manager->netstat_fd = nstat_open_control_socket();
        }
        nstat_add_all_sources(manager, NSTAT_PROVIDER_UDP_KERNEL);
        nstat_poll(manager);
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
    if (source_ref == NULL || source_ref->manager == NULL) {
        return;
    }
    struct NStatManager *manager = source_ref->manager;
    nstat_src_ref_t srcref = source_ref->srcref;
    dispatch_async(manager->queue, ^{
        struct NStatSource *source = nstat_find_source(manager, srcref);
        if (source != NULL) {
            source->query_requested = 1;
            nstat_poll(manager);
        }
    });
}
