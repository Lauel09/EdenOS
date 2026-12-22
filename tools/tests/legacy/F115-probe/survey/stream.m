// SPDX-License-Identifier: MPL-2.0
// CF-only survey: CFSocket and CFStream over a socketpair / bound pair / memory.
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>

static int dataCBs;
static char dataBuf[64];
static CFIndex dataLen;

static void sockCB(CFSocketRef s, CFSocketCallBackType type, CFDataRef addr, const void *data, void *info) {
    dataCBs++;
    if (type == kCFSocketDataCallBack && data) {
        CFIndex n = CFDataGetLength((CFDataRef)data);
        if (n > 0 && n < (CFIndex)sizeof(dataBuf)) {
            memcpy(dataBuf, CFDataGetBytePtr((CFDataRef)data), n);
            dataLen = n;
        } else {
            dataLen = n; // EOF: 0 or negative error
        }
    }
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    int sv[2];
    int rc = socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
    printf("socketpair=%d\n", rc);
    CFSocketContext ctx = { 0, NULL, NULL, NULL, NULL };
    CFSocketRef cs = CFSocketCreateWithNative(NULL, sv[0], kCFSocketDataCallBack, sockCB, &ctx);
    printf("cfnative=%d sameNative=%d valid=%d\n", cs != NULL, cs ? CFSocketGetNative(cs) == sv[0] : -1,
           cs ? CFSocketIsValid(cs) : -1);
    CFOptionFlags flags = CFSocketGetSocketFlags(cs);
    printf("flags autoReenable=%d closeOnInvalidate=%d\n",
           (flags & kCFSocketAutomaticallyReenableDataCallBack) != 0,
           (flags & kCFSocketCloseOnInvalidate) != 0);
    CFSocketSetSocketFlags(cs, flags | kCFSocketAutomaticallyReenableDataCallBack);
    CFRunLoopSourceRef rls = CFSocketCreateRunLoopSource(NULL, cs, 0);
    CFRunLoopAddSource(CFRunLoopGetCurrent(), rls, kCFRunLoopDefaultMode);
    const char *msg = "ping";
    ssize_t wr = write(sv[1], msg, 4);
    printf("write=%ld\n", (long)wr);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, false);
    printf("cb data cbs=%d len=%ld buf=[%.*s]\n", dataCBs, (long)dataLen, (int)(dataLen > 0 ? dataLen : 0), dataBuf);
    CFSocketSendData(cs, NULL, (CFDataRef)CFDataCreate(NULL, (const UInt8 *)"pong", 4), 0.1);
    char rbuf[8] = {0};
    ssize_t rd = read(sv[1], rbuf, 4);
    printf("peer read=%ld [%s]\n", (long)rd, rbuf);
    close(sv[1]); // peer close -> EOF callback
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, false);
    printf("eof cbs=%d len=%ld\n", dataCBs, (long)dataLen);
    CFSocketInvalidate(cs);
    printf("afterInvalidate valid=%d\n", CFSocketIsValid(cs));
    CFRunLoopRemoveSource(CFRunLoopGetCurrent(), rls, kCFRunLoopDefaultMode);
    CFRelease(rls);
    CFRelease(cs);

    // CFStream pair over a fresh socketpair
    int sv2[2];
    socketpair(AF_UNIX, SOCK_STREAM, 0, sv2);
    CFReadStreamRef rs = NULL; CFWriteStreamRef ws = NULL;
    CFStreamCreatePairWithSocket(NULL, sv2[0], &rs, &ws);
    printf("streampair rs=%d ws=%d\n", rs != NULL, ws != NULL);
    Boolean noClose = false;
    CFReadStreamSetProperty(rs, kCFStreamPropertyShouldCloseNativeSocket, kCFBooleanFalse);
    CFWriteStreamSetProperty(ws, kCFStreamPropertyShouldCloseNativeSocket, kCFBooleanFalse);
    CFReadStreamOpen(rs);
    CFWriteStreamOpen(ws);
    printf("open rs=%d ws=%d status=%ld/%ld\n", CFReadStreamGetStatus(rs) == kCFStreamStatusOpen,
           CFWriteStreamGetStatus(ws) == kCFStreamStatusOpen,
           (long)CFReadStreamGetStatus(rs), (long)CFWriteStreamGetStatus(ws));
    UInt8 out5[] = "hello";
    CFIndex w5 = CFWriteStreamWrite(ws, out5, 5);
    char inbuf[8] = {0};
    ssize_t prd = read(sv2[1], inbuf, 5);
    printf("stream write=%ld peer=%ld [%s]\n", (long)w5, (long)prd, inbuf);
    ssize_t pwr = write(sv2[1], "world", 5);
    UInt8 rbuf2[8] = {0};
    CFIndex r5 = CFReadStreamRead(rs, rbuf2, 5);
    printf("stream peerwrite=%ld read=%ld [%.*s]\n", (long)pwr, (long)r5, (int)(r5 > 0 ? r5 : 0), rbuf2);
    CFReadStreamClose(rs); CFWriteStreamClose(ws);
    printf("closed rs=%d ws=%d\n", CFReadStreamGetStatus(rs) == kCFStreamStatusClosed,
           CFWriteStreamGetStatus(ws) == kCFStreamStatusClosed);
    CFRelease(rs); CFRelease(ws);
    close(sv2[0]); close(sv2[1]);

    // bound pair
    CFReadStreamRef brs = NULL; CFWriteStreamRef bws = NULL;
    CFStreamCreateBoundPair(NULL, &brs, &bws, 16);
    printf("bound rs=%d ws=%d\n", brs != NULL, bws != NULL);
    if (brs && bws) {
        CFReadStreamOpen(brs); CFWriteStreamOpen(bws);
        UInt8 b5[] = "abcde";
        CFIndex bw = CFWriteStreamWrite(bws, b5, 5);
        UInt8 bbuf[8] = {0};
        CFIndex br = CFReadStreamRead(brs, bbuf, 5);
        printf("bound write=%ld read=%ld [%.*s]\n", (long)bw, (long)br, (int)(br > 0 ? br : 0), bbuf);
        CFWriteStreamClose(bws);
        CFIndex br2 = CFReadStreamRead(brs, bbuf, 5);
        printf("bound afterClose=%ld\n", (long)br2);
        CFReadStreamClose(brs);
        CFRelease(brs); CFRelease(bws);
    }

    // memory read stream
    const UInt8 mem[] = "memdata";
    CFReadStreamRef mrs = CFReadStreamCreateWithBytesNoCopy(NULL, mem, 7, kCFAllocatorNull);
    CFReadStreamOpen(mrs);
    UInt8 mbuf[16] = {0};
    CFIndex mr = CFReadStreamRead(mrs, mbuf, 16);
    printf("mem read=%ld [%.*s] eof=%d\n", (long)mr, (int)(mr > 0 ? mr : 0), mbuf,
           CFReadStreamGetStatus(mrs) == kCFStreamStatusAtEnd);
    CFReadStreamClose(mrs);
    CFRelease(mrs);

    // write stream to allocated buffer
    CFWriteStreamRef aws = CFWriteStreamCreateWithAllocatedBuffers(NULL, NULL);
    CFWriteStreamOpen(aws);
    CFIndex aw = CFWriteStreamWrite(aws, (const UInt8 *)"buf", 3);
    CFDataRef awd = CFWriteStreamCopyProperty(aws, kCFStreamPropertyDataWritten);
    printf("allocwrite=%ld propLen=%ld\n", (long)aw, awd ? (long)CFDataGetLength(awd) : -1L);
    if (awd) CFRelease(awd);
    CFWriteStreamClose(aws);
    CFRelease(aws);
    return 0;
}
