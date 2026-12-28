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
    __block int matched = 0;
    __block int saw_tcp = 0;
    NStatManagerRef manager =
        NStatManagerCreate(kCFAllocatorDefault, queue, ^(NStatSourceRef source) {
            NStatSourceSetDescriptionBlock(source, ^(CFDictionaryRef desc) {
                if (!string_equals(desc, CFSTR("provider"), "TCP"))
                    return;
                saw_tcp = 1;
                long long pid = number_value(desc, CFSTR("processID"));
                int localPort = address_port(desc, CFSTR("localAddress"));
                int remotePort = address_port(desc, CFSTR("remoteAddress"));
                int isPair = (localPort == serverPort && remotePort == clientPort) ||
                             (localPort == clientPort && remotePort == serverPort);
                if (pid == (long long)getpid() && isPair) {
                    matched = 1;
                    printf("DESC pid=%lld proto=TCP local=%d remote=%d\n", pid, localPort,
                           remotePort);
                    dispatch_semaphore_signal(done);
                }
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
    close(accepted);
    close(client);
    close(listener);
    if (waited != 0 || !matched) {
        printf("FAIL: no matching TCP description (matched=%d saw_tcp=%d)\n", matched, saw_tcp);
        return 1;
    }
    printf("PASS: NStat described loopback TCP flow for pid %lld ports %d/%d\n",
           (long long)getpid(), serverPort, clientPort);
    return 0;
}
