/* SPDX-License-Identifier: MPL-2.0
 * tools/tests/dock-polish/DockProbeApp.m -- Minimal unpinned GUI test app
 * for HB-P7-dock-polish-gate.sh (transient tile, running dot, Quit SIGTERM,
 * and Keep in Dock / Remove from Dock persistence).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOSurface/IOSurface.h>
#include "SkyLight/SkyLight.h"
#include "CARenderProto.h"

static volatile sig_atomic_t g_quit = 0;
static void on_term(int sig) { (void)sig; g_quit = 1; }

static IOSurfaceRef make_surface(int w, int h)
{
    int bpe = 4, bpr = w * bpe, pf = (int)0x42475241;
    CFMutableDictionaryRef props = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 5, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFNumberRef nW = CFNumberCreate(NULL, kCFNumberIntType, &w);
    CFNumberRef nH = CFNumberCreate(NULL, kCFNumberIntType, &h);
    CFNumberRef nBPE = CFNumberCreate(NULL, kCFNumberIntType, &bpe);
    CFNumberRef nBPR = CFNumberCreate(NULL, kCFNumberIntType, &bpr);
    CFNumberRef nPF = CFNumberCreate(NULL, kCFNumberIntType, &pf);
    CFDictionarySetValue(props, kIOSurfaceWidth, nW);
    CFDictionarySetValue(props, kIOSurfaceHeight, nH);
    CFDictionarySetValue(props, kIOSurfaceBytesPerElement, nBPE);
    CFDictionarySetValue(props, kIOSurfaceBytesPerRow, nBPR);
    CFDictionarySetValue(props, kIOSurfacePixelFormat, nPF);
    IOSurfaceRef s = IOSurfaceCreate(props);
    CFRelease(nW); CFRelease(nH); CFRelease(nBPE); CFRelease(nBPR); CFRelease(nPF);
    CFRelease(props);
    return s;
}

static void sls_send_simple(mach_port_t srv, mach_msg_header_t *hdr, mach_msg_size_t sz)
{
    mach_port_t reply = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) != KERN_SUCCESS) return;
    hdr->msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
    hdr->msgh_size = sz;
    hdr->msgh_remote_port = srv;
    hdr->msgh_local_port = reply;
    if (mach_msg(hdr, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sz, 0, MACH_PORT_NULL, 1000, MACH_PORT_NULL) == KERN_SUCCESS) {
        union { ca_msg_win_rep_t rep; unsigned char raw[128]; } rbuf;
        (void)mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply, 1000, MACH_PORT_NULL);
    }
    mach_port_destroy(mach_task_self(), reply);
}

int main(void)
{
    setvbuf(stderr, NULL, _IONBF, 0);
    signal(SIGTERM, on_term);
    signal(SIGINT, on_term);
    signal(SIGPIPE, SIG_IGN);

    mach_port_t srv = MACH_PORT_NULL;
    for (int i = 0; i < 20 && !g_quit; i++) {
        if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &srv) == KERN_SUCCESS && srv != MACH_PORT_NULL)
            break;
        usleep(100000);
    }
    if (srv == MACH_PORT_NULL) return 1;

    CGSConnectionID cid = SLSMainConnectionID();
    int W = 260, H = 160;
    CGRect r = CGRectMake(0, 0, W, H);
    CGSRegionRef rgn = NULL;
    CGSWindowID wid = 0;
    if (cid == 0 || SLSNewRegionWithRect(&r, &rgn) != kSLSErrorSuccess || !rgn) return 1;
    if (SLSNewWindow(cid, 2, 120.0f, 120.0f, rgn, &wid) != kSLSErrorSuccess || wid == 0) {
        SLSReleaseRegion(rgn);
        return 1;
    }
    SLSReleaseRegion(rgn);

    IOSurfaceRef surf = make_surface(W, H);
    if (!surf) return 1;
    if (IOSurfaceLock(surf, 0, NULL) == KERN_SUCCESS) {
        uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
        size_t bpr = IOSurfaceGetBytesPerRow(surf);
        for (int y = 0; y < H; y++) {
            uint32_t *row = (uint32_t *)(base + (size_t)y * bpr);
            for (int x = 0; x < W; x++)
                row[x] = 0xFF2A6CD8u;
        }
        IOSurfaceUnlock(surf, 0, NULL);
    }

    /* Bind surface */
    mach_port_t sport = IOSurfaceCreateMachPort(surf);
    if (sport != MACH_PORT_NULL) {
        mach_port_t reply = MACH_PORT_NULL;
        if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &reply) == KERN_SUCCESS) {
            ca_msg_win_set_surface_req_t req;
            memset(&req, 0, sizeof(req));
            req.header.msgh_bits = MACH_MSGH_BITS_COMPLEX |
                MACH_MSGH_BITS(MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE);
            req.header.msgh_size = sizeof(req);
            req.header.msgh_remote_port = srv;
            req.header.msgh_local_port = reply;
            req.header.msgh_id = CA_MSG_WIN_SET_SURFACE;
            req.body.msgh_descriptor_count = 1;
            req.surface_port.name = sport;
            req.surface_port.disposition = MACH_MSG_TYPE_COPY_SEND;
            req.surface_port.type = MACH_MSG_PORT_DESCRIPTOR;
            req.wid = wid;
            if (mach_msg(&req.header, MACH_SEND_MSG | MACH_SEND_TIMEOUT, sizeof(req), 0, MACH_PORT_NULL, 1000, MACH_PORT_NULL) == KERN_SUCCESS) {
                union { ca_msg_win_rep_t rep; unsigned char raw[128]; } rbuf;
                (void)mach_msg(&rbuf.rep.header, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(rbuf), reply, 1000, MACH_PORT_NULL);
            }
            mach_port_destroy(mach_task_self(), reply);
        }
        mach_port_deallocate(mach_task_self(), sport);
    }

    /* Set title "DockProbeApp" */
    ca_msg_win_set_title_req_t treq;
    memset(&treq, 0, sizeof(treq));
    treq.header.msgh_id = CA_MSG_WIN_SET_TITLE;
    treq.wid = wid;
    treq.titled = 1;
    strncpy(treq.title, "DockProbeApp", sizeof(treq.title) - 1);
    sls_send_simple(srv, &treq.header, sizeof(treq));

    SLSOrderWindow(cid, wid, kCGSOrderAbove, 0);

    ca_msg_win_flush_req_t freq;
    memset(&freq, 0, sizeof(freq));
    freq.header.msgh_id = CA_MSG_WIN_FLUSH;
    freq.wid = wid;
    freq.dirty_w = W;
    freq.dirty_h = H;
    sls_send_simple(srv, &freq.header, sizeof(freq));

    fprintf(stderr, "DOCKPROBEAPP: ready pid=%d wid=%u\n", (int)getpid(), wid);
    while (!g_quit)
        usleep(50000);

    fprintf(stderr, "DOCKPROBEAPP: exiting cleanly on SIGTERM\n");
    SLSOrderWindow(cid, wid, kCGSOrderOut, 0);
    CFRelease(surf);
    return 0;
}
