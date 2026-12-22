/* SPDX-License-Identifier: MPL-2.0 */
/* F56 differential probe: CoreFoundation run loop, mach port, socket,
 * stream, URL and URL-components behavior. Run on the macOS host and in
 * the guest; the two outputs must match line for line. */
#include <CoreFoundation/CoreFoundation.h>
#include "CFPriv.h"
#include "CFStreamPriv.h"
#include <sys/socket.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <fcntl.h>

/* Prototypes from CoreFoundation PrivateHeaders/ForFoundationOnly.h. */
extern Boolean _CFRunLoopFinished(CFRunLoopRef rl, CFStringRef mode);
extern void *__CFURLReservedPtr(CFURLRef url);
extern void __CFURLSetReservedPtr(CFURLRef url, void *ptr);
extern CFStringEncoding _CFURLGetEncoding(CFURLRef url);

static void printString(const char *name, CFStringRef s) {
    if (!s) { printf("%s = (null)\n", name); return; }
    char buf[1024];
    if (!CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8)) {
        printf("%s = (unconvertible)\n", name);
        return;
    }
    printf("%s = %s\n", name, buf);
}

static void printBool(const char *name, Boolean b) {
    printf("%s = %d\n", name, b ? 1 : 0);
}

static void printIndex(const char *name, CFIndex i) {
    printf("%s = %ld\n", name, (long)i);
}

static int socketCallbackCount, socketCallbackBytes;
static void socketCallback(CFSocketRef s, CFSocketCallBackType type, CFDataRef address, const void *data, void *info) {
    socketCallbackCount++;
    if (type == kCFSocketDataCallBack && data)
        socketCallbackBytes += (int)CFDataGetLength((CFDataRef)data);
}

static int machCallbackCount;
static void machCallback(CFMachPortRef port, void *msg, CFIndex size, void *info) {
    machCallbackCount++;
}

static int timerFired;
static void timerCallback(CFRunLoopTimerRef timer, void *info) {
    timerFired++;
}

static void runLoopSection(void) {
    CFRunLoopRef rl = CFRunLoopGetMain();
    printf("runloop.main.nonnull = %d\n", rl != NULL);
    printf("runloop.current.is.main = %d\n", CFRunLoopGetCurrent() == rl);
    printf("runloop.is.waiting = %d\n", CFRunLoopIsWaiting(rl) ? 1 : 0);

    CFStringRef mode = CFSTR("F56Mode");
    CFArrayRef modes0 = CFRunLoopCopyAllModes(rl);
    printf("runloop.allmodes.initial.count = %ld\n", (long)CFArrayGetCount(modes0));
    CFRelease(modes0);

    CFRunLoopTimerContext tctx = {0, NULL, NULL, NULL, NULL};
    CFRunLoopTimerRef timer = CFRunLoopTimerCreate(NULL, CFAbsoluteTimeGetCurrent() + 0.01, 0, 0, 0, timerCallback, &tctx);
    printf("runloop.contains.timer.before = %d\n", CFRunLoopContainsTimer(rl, timer, mode) ? 1 : 0);
    CFRunLoopAddTimer(rl, timer, mode);
    printf("runloop.contains.timer.after = %d\n", CFRunLoopContainsTimer(rl, timer, mode) ? 1 : 0);
    CFArrayRef modes1 = CFRunLoopCopyAllModes(rl);
    printf("runloop.allmodes.with.timer.initial = %ld\n", (long)CFArrayGetCount(modes1));
    CFRelease(modes1);

    CFRunLoopObserverRef obs = CFRunLoopObserverCreate(NULL, kCFRunLoopBeforeTimers | kCFRunLoopBeforeWaiting, true, 0, NULL, NULL);
    printf("runloop.contains.observer.before = %d\n", CFRunLoopContainsObserver(rl, obs, mode) ? 1 : 0);
    CFRunLoopAddObserver(rl, obs, mode);
    printf("runloop.contains.observer.after = %d\n", CFRunLoopContainsObserver(rl, obs, mode) ? 1 : 0);

    timerFired = 0;
    SInt32 runResult = CFRunLoopRunInMode(mode, 1.0, true);
    printf("runloop.run.result = %ld\n", (long)runResult);
    printf("runloop.run.timer.fired = %d\n", timerFired);

    CFRunLoopRemoveTimer(rl, timer, mode);
    CFRunLoopRemoveObserver(rl, obs, mode);
    printf("runloop.contains.timer.removed = %d\n", CFRunLoopContainsTimer(rl, timer, mode) ? 1 : 0);
    CFRelease(timer);
    CFRelease(obs);

    SInt32 emptyResult = CFRunLoopRunInMode(mode, 0.0, true);
    printf("runloop.run.empty.result = %ld\n", (long)emptyResult);
    printf("runloop.finished.in.mode = %d\n", _CFRunLoopFinished(rl, mode) ? 1 : 0);
}

static void machPortSection(void) {
    CFMachPortRef mp = CFMachPortCreate(NULL, machCallback, NULL, NULL);
    printf("machport.created = %d\n", mp != NULL);
    if (!mp) return;
    printf("machport.valid = %d\n", CFMachPortIsValid(mp) ? 1 : 0);
    mach_port_t port = CFMachPortGetPort(mp);
    printf("machport.port.nonnull = %d\n", port != MACH_PORT_NULL);
    printf("machport.get.invalid.callback = %d\n", CFMachPortGetInvalidationCallBack(mp) == NULL);
    CFRunLoopSourceRef src = CFMachPortCreateRunLoopSource(NULL, mp, 0);
    printf("machport.source.created = %d\n", src != NULL);
    if (src && port != MACH_PORT_NULL) {
        CFRunLoopAddSource(CFRunLoopGetMain(), src, kCFRunLoopDefaultMode);
        typedef struct { mach_msg_header_t header; } simple_msg;
        simple_msg msg;
        memset(&msg, 0, sizeof(msg));
        msg.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, 0);
        msg.header.msgh_size = sizeof(msg);
        msg.header.msgh_remote_port = port;
        msg.header.msgh_local_port = MACH_PORT_NULL;
        msg.header.msgh_id = 1234;
        mach_msg_return_t mr = mach_msg(&msg.header, MACH_SEND_MSG, sizeof(msg), 0, MACH_PORT_NULL, 0, MACH_PORT_NULL);
        printf("machport.send = %d\n", mr == MACH_MSG_SUCCESS ? 1 : 0);
        machCallbackCount = 0;
        SInt32 r = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 2.0, true);
        printf("machport.run.result = %ld\n", (long)r);
        printf("machport.callback.count = %d\n", machCallbackCount);
        CFRunLoopRemoveSource(CFRunLoopGetMain(), src, kCFRunLoopDefaultMode);
    }
    if (src) CFRelease(src);
    CFMachPortInvalidate(mp);
    printf("machport.valid.after.invalidate = %d\n", CFMachPortIsValid(mp) ? 1 : 0);
    printf("machport.port.after.invalidate = %d\n", CFMachPortGetPort(mp) == MACH_PORT_NULL);
    CFMachPortInvalidate(mp);
    printf("machport.double.invalidate.ok = 1\n");
    CFRelease(mp);
}

static void socketSection(void) {
    int fds[2];
    int rc = socketpair(AF_UNIX, SOCK_STREAM, 0, fds);
    printf("socket.socketpair = %d\n", rc);
    if (rc != 0) return;
    CFSocketContext ctx = {0, NULL, NULL, NULL, NULL};
    CFSocketRef s = CFSocketCreateWithNative(NULL, fds[0], kCFSocketDataCallBack, socketCallback, &ctx);
    printf("socket.created = %d\n", s != NULL);
    if (!s) { close(fds[0]); close(fds[1]); return; }
    printf("socket.native.matches = %d\n", CFSocketGetNative(s) == fds[0]);
    printf("socket.valid = %d\n", CFSocketIsValid(s) ? 1 : 0);
    CFOptionFlags flags = CFSocketGetSocketFlags(s);
    printf("socket.flags.close.on.invalidate = %d\n", (flags & kCFSocketCloseOnInvalidate) ? 1 : 0);
    CFSocketSetSocketFlags(s, flags & ~(CFOptionFlags)kCFSocketCloseOnInvalidate);
    printf("socket.flags.after.clear = %d\n", (CFSocketGetSocketFlags(s) & kCFSocketCloseOnInvalidate) ? 1 : 0);

    CFDataRef data = CFDataCreate(NULL, (const UInt8 *)"abc", 3);
    CFSocketError err = CFSocketSendData(s, NULL, data, 1.0);
    printf("socket.send.err = %ld\n", (long)err);
    CFRelease(data);
    char buf[16];
    ssize_t n = read(fds[1], buf, sizeof(buf));
    printf("socket.send.peer.read = %ld\n", (long)n);

    CFRunLoopSourceRef src = CFSocketCreateRunLoopSource(NULL, s, 0);
    printf("socket.source.created = %d\n", src != NULL);
    if (src) {
        CFRunLoopAddSource(CFRunLoopGetMain(), src, kCFRunLoopDefaultMode);
        ssize_t w = write(fds[1], "xyz", 3);
        printf("socket.peer.write = %ld\n", (long)w);
        socketCallbackCount = 0;
        socketCallbackBytes = 0;
        SInt32 r = CFRunLoopRunInMode(kCFRunLoopDefaultMode, 2.0, true);
        printf("socket.run.result = %ld\n", (long)r);
        printf("socket.callback.count = %d\n", socketCallbackCount);
        printf("socket.callback.bytes = %d\n", socketCallbackBytes);
        CFRunLoopRemoveSource(CFRunLoopGetMain(), src, kCFRunLoopDefaultMode);
        CFRelease(src);
    }
    CFSocketInvalidate(s);
    printf("socket.valid.after.invalidate = %d\n", CFSocketIsValid(s) ? 1 : 0);
    CFRelease(s);
    close(fds[1]);
}

static void streamSection(void) {
    char path[] = "/tmp/f56streamXXXXXX";
    int fd = mkstemp(path);
    unlink(path);
    printf("stream.tmpfd = %d\n", fd >= 0);
    if (fd < 0) return;
    write(fd, "hello", 5);
    lseek(fd, 0, SEEK_SET);

    CFReadStreamRef rs = _CFReadStreamCreateFromFileDescriptor(NULL, fd);
    printf("stream.read.created = %d\n", rs != NULL);
    if (rs) {
        printf("stream.read.info.nonnull = %d\n", _CFStreamGetInfoPointer((struct _CFStream *)rs) != NULL);
        Boolean opened = CFReadStreamOpen(rs);
        printf("stream.read.open = %d\n", opened);
        CFStreamStatus st = CFReadStreamGetStatus(rs);
        printf("stream.read.status.open = %d\n", (int)st);
        UInt8 buf[16];
        CFIndex got = CFReadStreamRead(rs, buf, sizeof(buf));
        printf("stream.read.bytes = %ld\n", (long)got);
        printf("stream.read.data = %.*s\n", (int)got, (char *)buf);
        CFIndex got2 = CFReadStreamRead(rs, buf, sizeof(buf));
        printf("stream.read.eof.bytes = %ld\n", (long)got2);
        printf("stream.read.eof.status = %d\n", (int)CFReadStreamGetStatus(rs));
        CFReadStreamClose(rs);
        printf("stream.read.status.closed = %d\n", (int)CFReadStreamGetStatus(rs));
        CFRelease(rs);
    }

    int wfd = open("/dev/null", O_WRONLY);
    CFWriteStreamRef ws = _CFWriteStreamCreateFromFileDescriptor(NULL, wfd);
    printf("stream.write.created = %d\n", ws != NULL);
    if (ws) {
        printf("stream.write.open = %d\n", CFWriteStreamOpen(ws));
        CFIndex wrote = CFWriteStreamWrite(ws, (const UInt8 *)"ok", 2);
        printf("stream.write.bytes = %ld\n", (long)wrote);
        CFWriteStreamClose(ws);
        CFRelease(ws);
    }
}

static void urlSection(void) {
    CFURLRef base = CFURLCreateWithString(NULL, CFSTR("https://example.com/a/b/"), NULL);
    CFURLRef rel = CFURLCreateWithString(NULL, CFSTR("../c/d?q=1#f"), base);
    CFURLRef abs = rel ? CFURLCopyAbsoluteURL(rel) : NULL;
    printString("url.absolute", abs ? CFURLGetString(abs) : NULL);
    if (abs) {
        printString("url.scheme", CFURLCopyScheme(abs));
        printString("url.netloc", CFURLCopyNetLocation(abs));
        printString("url.path", CFURLCopyPath(abs));
        printString("url.query", CFURLCopyQueryString(abs, NULL));
        printString("url.fragment", CFURLCopyFragment(abs, NULL));
        printIndex("url.port", CFURLGetPortNumber(abs));
        printBool("url.has.directory.path", CFURLHasDirectoryPath(abs));
        UInt8 bytes[256];
        CFIndex n = CFURLGetBytes(abs, bytes, sizeof(bytes));
        printf("url.getbytes.len = %ld\n", (long)n);
        CFRange r = CFURLGetByteRangeForComponent(abs, kCFURLComponentPath, NULL);
        printf("url.path.range = %ld,%ld\n", (long)r.location, (long)r.length);
        CFStringRef str = CFStringCreateWithBytes(NULL, bytes, n, kCFStringEncodingUTF8, false);
        printString("url.getbytes.string", str);
        if (str) CFRelease(str);
    }
    if (rel) CFRelease(rel);
    if (abs) CFRelease(abs);
    if (base) CFRelease(base);

    CFURLRef f = CFURLCreateWithFileSystemPath(NULL, CFSTR("/tmp/f56/dir/file.txt"), kCFURLPOSIXPathStyle, false);
    printString("url.file.string", f ? CFURLGetString(f) : NULL);
    printString("url.file.path", f ? CFURLCopyFileSystemPath(f, kCFURLPOSIXPathStyle) : NULL);
    printBool("url.file.has.directory", f ? CFURLHasDirectoryPath(f) : false);
    if (f) {
        CFURLRef app = CFURLCreateCopyAppendingPathComponent(NULL, f, CFSTR("more"), true);
        printString("url.file.appended", app ? CFURLGetString(app) : NULL);
        if (app) CFRelease(app);
        CFURLRef del = CFURLCreateCopyDeletingLastPathComponent(NULL, f);
        printString("url.file.deleted.last", del ? CFURLGetString(del) : NULL);
        if (del) CFRelease(del);
        CFURLRef ext = CFURLCreateCopyAppendingPathExtension(NULL, f, CFSTR("dat"));
        printString("url.file.appended.ext", ext ? CFURLGetString(ext) : NULL);
        if (ext) CFRelease(ext);
        UInt8 fsr[1024];
        Boolean ok = CFURLGetFileSystemRepresentation(f, true, fsr, sizeof(fsr));
        printf("url.file.rep = %d:%s\n", ok ? 1 : 0, ok ? (char *)fsr : "");
        CFRelease(f);
    }

    CFStringRef esc = CFURLCreateStringByAddingPercentEscapes(NULL, CFSTR("a b/c?d"), NULL, CFSTR(" /?"), kCFStringEncodingUTF8);
    printString("url.escape", esc);
    if (esc) CFRelease(esc);
    CFStringRef unesc = CFURLCreateStringByReplacingPercentEscapes(NULL, CFSTR("a%20b%2Fc"), CFSTR(""));
    printString("url.unescape", unesc);
    if (unesc) CFRelease(unesc);

    CFURLRef comp = CFURLCreateWithString(NULL, CFSTR("http://user:pw@example.com:8080/p1/p2?q=1#frag"), NULL);
    if (comp) {
        CFURLComponentsRFC1808 c1808;
        memset(&c1808, 0, sizeof(c1808));
        Boolean ok = _CFURLCopyComponents(comp, kCFURLComponentDecompositionRFC1808, &c1808);
        printf("url.components.rfc1808.ok = %d\n", ok ? 1 : 0);
        if (ok) {
            printString("url.components.scheme", c1808.scheme);
            printString("url.components.user", c1808.user);
            printString("url.components.password", c1808.password);
            printString("url.components.host", c1808.host);
            printIndex("url.components.port", c1808.port);
            printf("url.components.path.count = %ld\n", (long)(c1808.pathComponents ? CFArrayGetCount(c1808.pathComponents) : -1));
            if (c1808.pathComponents) {
                for (CFIndex i = 0; i < CFArrayGetCount(c1808.pathComponents); i++) {
                    CFStringRef p = CFArrayGetValueAtIndex(c1808.pathComponents, i);
                    char nm[64];
                    snprintf(nm, sizeof(nm), "url.components.path.%ld", (long)i);
                    printString(nm, p);
                }
            }
            printString("url.components.query", c1808.query);
            printString("url.components.fragment", c1808.fragment);
            CFURLRef rebuilt = _CFURLCreateFromComponents(NULL, kCFURLComponentDecompositionRFC1808, &c1808);
            printString("url.components.rebuilt", rebuilt ? CFURLGetString(rebuilt) : NULL);
            if (rebuilt) CFRelease(rebuilt);
            CFRelease(c1808.scheme); CFRelease(c1808.user); CFRelease(c1808.password);
            CFRelease(c1808.host); CFRelease(c1808.pathComponents);
            CFRelease(c1808.query); CFRelease(c1808.fragment);
        }

        CFPropertyListRef pl = _CFURLCopyPropertyListRepresentation(comp);
        printf("url.plist.nonnull = %d\n", pl != NULL);
        if (pl) {
            CFDataRef xml = CFPropertyListCreateData(NULL, pl, kCFPropertyListXMLFormat_v1_0, 0, NULL);
            printf("url.plist.xml.bytes = %ld\n", (long)(xml ? CFDataGetLength(xml) : -1));
            if (xml) {
                fwrite(CFDataGetBytePtr(xml), 1, CFDataGetLength(xml), stdout);
                printf("url.plist.xml.end = 1\n");
                CFRelease(xml);
            }
            CFURLRef plURL = _CFURLCreateFromPropertyListRepresentation(NULL, pl);
            printString("url.plist.roundtrip", plURL ? CFURLGetString(plURL) : NULL);
            if (plURL) CFRelease(plURL);
            CFRelease(pl);
        }

        printf("url.encoding = %lu\n", (unsigned long)_CFURLGetEncoding(comp));
        printf("url.reserved.initial.null = %d\n", __CFURLReservedPtr(comp) == NULL);
        int marker = 42;
        __CFURLSetReservedPtr(comp, &marker);
        printf("url.reserved.roundtrip = %d\n", __CFURLReservedPtr(comp) == &marker);
        __CFURLSetReservedPtr(comp, NULL);
        printf("url.reserved.cleared = %d\n", __CFURLReservedPtr(comp) == NULL);
        CFRelease(comp);
    }
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    urlSection();
    runLoopSection();
    machPortSection();
    socketSection();
    streamSection();
    printf("F56-PROBE-DONE\n");
    return 0;
}
