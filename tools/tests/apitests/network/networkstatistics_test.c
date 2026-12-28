// SPDX-License-Identifier: MPL-2.0
// Contributor name: EdenOS Contributors
// Contributor email: contributors@edenos.dev
// Year: 2026
// networkstatistics_test.c
// Host + EdenOS behavior test for NStat TCP flow descriptions used by WhiteGate.

#include <CoreFoundation/CoreFoundation.h>
#include <NetworkStatistics/NetworkStatistics.h>
#include <arpa/inet.h>
#include <dispatch/dispatch.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static long long number_value(CFDictionaryRef d, CFStringRef key) {
    CFNumberRef n = (CFNumberRef)CFDictionaryGetValue(d, key);
    long long v = -1;
    if (n && CFGetTypeID(n) == CFNumberGetTypeID()) {
        CFNumberGetValue(n, kCFNumberSInt64Type, &v);
    }
    return v;
}

static int address_port(CFDictionaryRef d, CFStringRef key) {
    CFDataRef data = (CFDataRef)CFDictionaryGetValue(d, key);
    if (!data || CFGetTypeID(data) != CFDataGetTypeID())
        return -1;
    const unsigned char *p = CFDataGetBytePtr(data);
    CFIndex n = CFDataGetLength(data);
    if (n >= (CFIndex)sizeof(struct sockaddr_in) && p[1] == AF_INET) {
        const struct sockaddr_in *sin = (const struct sockaddr_in *)p;
        return ntohs(sin->sin_port);
    }
    if (n >= (CFIndex)sizeof(struct sockaddr_in6) && p[1] == AF_INET6) {
        const struct sockaddr_in6 *sin6 = (const struct sockaddr_in6 *)p;
        return ntohs(sin6->sin6_port);
    }
    return -1;
}

static int string_equals(CFDictionaryRef d, CFStringRef key, const char *expected) {
    CFStringRef s = (CFStringRef)CFDictionaryGetValue(d, key);
    char buf[64] = "";
    if (!s || CFGetTypeID(s) != CFStringGetTypeID())
        return 0;
    CFStringGetCString(s, buf, (CFIndex)sizeof(buf), kCFStringEncodingUTF8);
    return strcmp(buf, expected) == 0;
}

int main(void) {
    int listener = socket(AF_INET, SOCK_STREAM, 0);
    int client = socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0 || client < 0) {
        perror("socket");
        return 1;
    }
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_len = sizeof(addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(listener, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        perror("bind");
        return 1;
    }
    socklen_t addrlen = sizeof(addr);
    if (getsockname(listener, (struct sockaddr *)&addr, &addrlen) != 0) {
        perror("getsockname");
        return 1;
    }
    if (listen(listener, 1) != 0) {
        perror("listen");
        return 1;
    }
    if (connect(client, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        perror("connect");
        return 1;
    }
    int accepted = accept(listener, NULL, NULL);
    if (accepted < 0) {
        perror("accept");
        return 1;
    }
    struct sockaddr_in clientAddr;
    socklen_t clientLen = sizeof(clientAddr);
    if (getsockname(client, (struct sockaddr *)&clientAddr, &clientLen) != 0) {
        perror("getsockname client");
        return 1;
    }
    int serverPort = ntohs(addr.sin_port);
    int clientPort = ntohs(clientAddr.sin_port);

    dispatch_queue_t queue = dispatch_queue_create("eden.nstat.test", NULL);
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    dispatch_semaphore_t updated = dispatch_semaphore_create(0);
    const long long payload_size = 128 * 1024;
    __block int matched = 0;
    __block int saw_tcp = 0;
    __block int client_ready = 0;
    __block int server_ready = 0;
    __block long long client_tx = -1;
    __block long long server_rx = -1;
    __block NStatSourceRef client_source = NULL;
    __block NStatSourceRef server_source = NULL;
    NStatManagerRef manager =
        NStatManagerCreate(kCFAllocatorDefault, queue, ^(NStatSourceRef source) {
            NStatSourceSetDescriptionBlock(source, ^(CFDictionaryRef desc) {
                if (!string_equals(desc, CFSTR("provider"), "TCP"))
                    return;
                saw_tcp = 1;
                long long pid = number_value(desc, CFSTR("processID"));
                int localPort = address_port(desc, CFSTR("localAddress"));
                int remotePort = address_port(desc, CFSTR("remoteAddress"));
                if (pid != (long long)getpid())
                    return;
                long long rx = number_value(desc, CFSTR("rxBytes"));
                long long tx = number_value(desc, CFSTR("txBytes"));
                if (localPort == clientPort && remotePort == serverPort) {
                    client_source = source;
                    client_tx = tx;
                    client_ready = 1;
                    printf("CLIENT rx=%lld tx=%lld\n", rx, tx);
                } else if (localPort == serverPort && remotePort == clientPort) {
                    server_source = source;
                    server_rx = rx;
                    server_ready = 1;
                    printf("SERVER rx=%lld tx=%lld\n", rx, tx);
                } else {
                    return;
                }
                matched = 1;
                if (client_ready && server_ready)
                    dispatch_semaphore_signal(done);
                if (client_tx >= payload_size && server_rx >= payload_size)
                    dispatch_semaphore_signal(updated);
            });
            NStatSourceSetRemovedBlock(source, ^{
                                       });
            NStatSourceQueryDescription(source);
        });
    if (!manager) {
        printf("FAIL: NStatManagerCreate returned NULL\n");
        return 1;
    }
    NStatManagerAddAllTCP(manager);
    long waited = dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));
    if (waited != 0 || !matched || client_source == NULL || server_source == NULL) {
        printf("FAIL: no matching TCP description (matched=%d saw_tcp=%d)\n", matched, saw_tcp);
        return 1;
    }
    char chunk[4096];
    char received_chunk[4096];
    memset(chunk, 0x5A, sizeof(chunk));
    long long sent_total = 0;
    while (sent_total < payload_size) {
        size_t chunk_size = sizeof(chunk);
        if ((long long)chunk_size > payload_size - sent_total)
            chunk_size = (size_t)(payload_size - sent_total);
        ssize_t sent = send(client, chunk, chunk_size, 0);
        if (sent <= 0) {
            perror("send");
            return 1;
        }
        ssize_t received_total = 0;
        while (received_total < sent) {
            ssize_t got =
                recv(accepted, received_chunk + received_total, (size_t)(sent - received_total), 0);
            if (got <= 0) {
                perror("recv");
                return 1;
            }
            received_total += got;
        }
        sent_total += sent;
    }
    int counters_ok = 0;
    for (int attempt = 0; attempt < 40 && !counters_ok; attempt++) {
        NStatSourceQueryDescription(client_source);
        NStatSourceQueryDescription(server_source);
        if (dispatch_semaphore_wait(updated,
                                    dispatch_time(DISPATCH_TIME_NOW, 200 * NSEC_PER_MSEC)) == 0)
            counters_ok = (client_tx >= payload_size && server_rx >= payload_size);
    }
    close(accepted);
    close(client);
    close(listener);
    printf("COUNTERS client_tx=%lld server_rx=%lld expected>=%lld\n", client_tx, server_rx,
           payload_size);
    if (!counters_ok) {
        printf("FAIL: rx/tx byte counters did not report known-size transfer\n");
        return 1;
    }
    printf("PASS: NStat described loopback TCP flow for pid %lld ports %d/%d bytes=%lld\n",
           (long long)getpid(), serverPort, clientPort, payload_size);
    return 0;
}
