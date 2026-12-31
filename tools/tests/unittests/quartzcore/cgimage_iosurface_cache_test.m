/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Host unit test for QuartzCore CARenderServer.m per-client CGImage -> IOSurface
 * caching, cached O2Image class lookup, and surface eviction/lifetime invariants.
 *
 * Compiles the real Frameworks/QuartzCore/CARenderServer.m against an in-process
 * Mach fake server and verifies with AddressSanitizer + UndefinedBehaviorSanitizer.
 */

#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <IOSurface/IOSurface.h>
#include <mach/mach.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Minimal QuartzCore CALayer stand-in matching the selectors CARenderServer.m calls.
 * Avoids linking macOS QuartzCore.framework, which also defines CARemoteLayer* / CAContext. */
#import <QuartzCore/CAContext.h>
#import <QuartzCore/CARemoteLayerClient.h>
#import <QuartzCore/CARemoteLayerServer.h>
#import <QuartzCore/CARenderServer.h>

@interface CALayer (TestStub)
- (void)setFrame:(CGRect)frame;
- (void)setContents:(id)contents;
@end

@implementation CALayer

+ (id)layer {
    return [[[self alloc] init] autorelease];
}

- (id)init {
    self = [super init];
    if (self != nil) {
        _bounds = CGRectZero;
        _position = CGPointZero;
        _anchorPoint = CGPointMake(0.5, 0.5);
        _opacity = 1.0f;
        _sublayers = [[NSMutableArray alloc] init];
    }
    return self;
}

- (void)dealloc {
    [_contents release];
    [_sublayers release];
    if (_backgroundColor != NULL)
        CGColorRelease(_backgroundColor);
    [super dealloc];
}

- (CGRect)bounds { return _bounds; }
- (CGRect)frame {
    return CGRectMake(_position.x - _anchorPoint.x * _bounds.size.width,
                      _position.y - _anchorPoint.y * _bounds.size.height,
                      _bounds.size.width, _bounds.size.height);
}
- (void)setFrame:(CGRect)f {
    _bounds.size = f.size;
    _position = CGPointMake(f.origin.x + f.size.width * _anchorPoint.x,
                            f.origin.y + f.size.height * _anchorPoint.y);
}
- (float)opacity { return _opacity; }
- (CGFloat)zPosition { return _zPosition; }
- (CGFloat)cornerRadius { return _cornerRadius; }
- (BOOL)isHidden { return _hidden; }
- (BOOL)masksToBounds { return _masksToBounds; }
- (CGColorRef)backgroundColor { return _backgroundColor; }
- (id)contents { return _contents; }
- (void)setContents:(id)c {
    if (_contents != c) {
        [c retain];
        [_contents release];
        _contents = c;
    }
}
- (NSArray *)sublayers { return _sublayers; }
- (void)addSublayer:(CALayer *)layer {
    if (layer != nil)
        [_sublayers addObject:layer];
}

@end

static atomic_int g_iosurface_create_count;
static atomic_int g_bitmap_ctx_create_count;
static atomic_int g_draw_image_count;
static atomic_int g_o2_lookup_count;
static atomic_int g_o2_dealloc_count;

/* Minimal O2Image test object wrapping a real CGImageRef so retain/release
 * lifetime and deallocation timing are directly observable. */
@interface O2Image : NSObject {
  @public
    CGImageRef _cgImage;
    size_t _w;
    size_t _h;
    int _tag;
}
- (instancetype)initWithWidth:(size_t)w height:(size_t)h tag:(int)tag;
@end

@implementation O2Image
- (instancetype)initWithWidth:(size_t)w height:(size_t)h tag:(int)tag {
    self = [super init];
    if (self != nil) {
        _w = w;
        _h = h;
        _tag = tag;
        if (w > 0 && h > 0) {
            CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
            CGContextRef ctx = CGBitmapContextCreate(
                NULL, w, h, 8, w * 4, cs,
                kCGBitmapByteOrder32Little | kCGImageAlphaPremultipliedFirst);
            if (ctx != NULL) {
                CGContextSetRGBFillColor(ctx, (tag & 1) ? 1.0 : 0.2, (tag & 2) ? 1.0 : 0.4, 0.7, 1.0);
                CGContextFillRect(ctx, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h));
                _cgImage = CGBitmapContextCreateImage(ctx);
                CGContextRelease(ctx);
            }
            CGColorSpaceRelease(cs);
        }
    }
    return self;
}

- (void)dealloc {
    atomic_fetch_add(&g_o2_dealloc_count, 1);
    if (_cgImage != NULL) {
        CGImageRelease(_cgImage);
        _cgImage = NULL;
    }
    [super dealloc];
}
@end

static size_t test_CGImageGetWidth(CGImageRef img) {
    id obj = (id)img;
    if ([obj isKindOfClass:[O2Image class]])
        return ((O2Image *)obj)->_w;
    return CGImageGetWidth(img);
}

static size_t test_CGImageGetHeight(CGImageRef img) {
    id obj = (id)img;
    if ([obj isKindOfClass:[O2Image class]])
        return ((O2Image *)obj)->_h;
    return CGImageGetHeight(img);
}

static CGImageRef test_CGImageRetain(CGImageRef img) {
    id obj = (id)img;
    if ([obj isKindOfClass:[O2Image class]])
        return (CGImageRef)[obj retain];
    return CGImageRetain(img);
}

static void test_CGImageRelease(CGImageRef img) {
    id obj = (id)img;
    if ([obj isKindOfClass:[O2Image class]]) {
        [obj release];
        return;
    }
    CGImageRelease(img);
}

static IOSurfaceRef test_IOSurfaceCreate(CFDictionaryRef props) {
    atomic_fetch_add(&g_iosurface_create_count, 1);
    return IOSurfaceCreate(props);
}

static CGContextRef test_CGBitmapContextCreate(void *data, size_t w, size_t h, size_t bpc,
                                               size_t bpr, CGColorSpaceRef cs, uint32_t info) {
    atomic_fetch_add(&g_bitmap_ctx_create_count, 1);
    return CGBitmapContextCreate(data, w, h, bpc, bpr, cs, info);
}

static void test_CGContextDrawImage(CGContextRef ctx, CGRect rect, CGImageRef img) {
    atomic_fetch_add(&g_draw_image_count, 1);
    id obj = (id)img;
    if ([obj isKindOfClass:[O2Image class]]) {
        CGContextDrawImage(ctx, rect, ((O2Image *)obj)->_cgImage);
        return;
    }
    CGContextDrawImage(ctx, rect, img);
}

static Class test_NSClassFromString(NSString *name) {
    if ([name isEqualToString:@"O2Image"])
        atomic_fetch_add(&g_o2_lookup_count, 1);
    return NSClassFromString(name);
}

CGRect SLDisplayBounds(unsigned int display) {
    (void)display;
    return CGRectMake(0, 0, 1280, 800);
}

unsigned int SLMainDisplayID(void) {
    return 1;
}

#define IOSurfaceCreate test_IOSurfaceCreate
#define CGBitmapContextCreate test_CGBitmapContextCreate
#define CGContextDrawImage test_CGContextDrawImage
#define CGImageGetWidth test_CGImageGetWidth
#define CGImageGetHeight test_CGImageGetHeight
#define CGImageRetain test_CGImageRetain
#define CGImageRelease test_CGImageRelease
#define NSClassFromString test_NSClassFromString

#include "../../../../Frameworks/QuartzCore/CARenderServer.m"

#undef IOSurfaceCreate
#undef CGBitmapContextCreate
#undef CGContextDrawImage
#undef CGImageGetWidth
#undef CGImageGetHeight
#undef CGImageRetain
#undef CGImageRelease
#undef NSClassFromString

/* Fake Mach CARenderServer thread */
static mach_port_t g_fake_server_port = MACH_PORT_NULL;
static atomic_int g_fake_stop;
static atomic_uint g_next_ctx_id = 100;
static atomic_uint g_commit_seq;
static pthread_mutex_t g_capture_lock = PTHREAD_MUTEX_INITIALIZER;
static uint32_t g_last_node_count;
static ca_layer_node_t g_last_nodes[CA_MAX_TREE_NODES];

static void *fake_server_main(void *arg) {
    (void)arg;
    uint8_t buf[4096] __attribute__((aligned(8)));
    while (!atomic_load(&g_fake_stop)) {
        memset(buf, 0, sizeof(buf));
        mach_msg_header_t *h = (mach_msg_header_t *)buf;
        kern_return_t kr = mach_msg(h, MACH_RCV_MSG | MACH_RCV_TIMEOUT, 0, sizeof(buf),
                                    g_fake_server_port, 50, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS || h->msgh_remote_port == MACH_PORT_NULL)
            continue;

        if (h->msgh_id == CA_MSG_CREATE_CONTEXT) {
            ca_msg_create_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = CA_MSG_CREATE_CONTEXT + 100;
            rep.status = 0;
            rep.context_id = atomic_fetch_add(&g_next_ctx_id, 1);
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL, 0, MACH_PORT_NULL);
        } else if (h->msgh_id == CA_MSG_COMMIT_TREE) {
            ca_msg_commit_req_t *req = (ca_msg_commit_req_t *)buf;
            uint32_t n = req->node_count;
            if (n > CA_MAX_TREE_NODES)
                n = CA_MAX_TREE_NODES;
            pthread_mutex_lock(&g_capture_lock);
            g_last_node_count = n;
            if (req->nodes_ool.address != NULL && req->nodes_ool.size >= n * sizeof(ca_layer_node_t)) {
                memcpy(g_last_nodes, req->nodes_ool.address, n * sizeof(ca_layer_node_t));
            }
            pthread_mutex_unlock(&g_capture_lock);
            if (req->body.msgh_descriptor_count >= 2 && req->surface_ports_ool.address != NULL &&
                req->surface_ports_ool.count > 0) {
                mach_port_t *ports = (mach_port_t *)req->surface_ports_ool.address;
                for (mach_msg_size_t i = 0; i < req->surface_ports_ool.count; i++) {
                    if (ports[i] != MACH_PORT_NULL)
                        mach_port_deallocate(mach_task_self(), ports[i]);
                }
                vm_deallocate(mach_task_self(), (vm_address_t)req->surface_ports_ool.address,
                              (vm_size_t)req->surface_ports_ool.count * sizeof(mach_port_t));
            }
            if (req->nodes_ool.address != NULL && req->nodes_ool.size > 0) {
                vm_deallocate(mach_task_self(), (vm_address_t)req->nodes_ool.address,
                              req->nodes_ool.size);
            }
            ca_msg_commit_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = CA_MSG_COMMIT_TREE + 100;
            rep.status = 0;
            rep.commit_seq = atomic_fetch_add(&g_commit_seq, 1) + 1;
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL, 0, MACH_PORT_NULL);
        } else if (h->msgh_id == CA_MSG_DESTROY_CONTEXT) {
            ca_msg_destroy_rep_t rep;
            memset(&rep, 0, sizeof(rep));
            rep.header.msgh_bits = MACH_MSGH_BITS(MACH_MSG_TYPE_MOVE_SEND_ONCE, 0);
            rep.header.msgh_size = sizeof(rep);
            rep.header.msgh_remote_port = h->msgh_remote_port;
            rep.header.msgh_id = CA_MSG_DESTROY_CONTEXT + 100;
            rep.status = 0;
            mach_msg(&rep.header, MACH_SEND_MSG, sizeof(rep), 0, MACH_PORT_NULL, 0, MACH_PORT_NULL);
        }
    }
    return NULL;
}

static int g_checks = 0;
static int g_fails = 0;

static void check(int cond, const char *name) {
    g_checks++;
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", name);
        g_fails++;
    }
}

struct stress_ctx {
    O2Image *img1;
    O2Image *img2;
    atomic_int *stop;
};

static void *stress_committer(void *arg) {
    struct stress_ctx *sc = (struct stress_ctx *)arg;
    for (int i = 0; i < 40; i++) {
        _CACommitAllClients();
    }
    (void)sc;
    return NULL;
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    kern_return_t kr = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE,
                                          &g_fake_server_port);
    check(kr == KERN_SUCCESS && g_fake_server_port != MACH_PORT_NULL, "alloc fake server port");
    kr = mach_port_insert_right(mach_task_self(), g_fake_server_port, g_fake_server_port,
                                MACH_MSG_TYPE_MAKE_SEND);
    check(kr == KERN_SUCCESS, "insert send right");

    pthread_t srv_thread;
    atomic_store(&g_fake_stop, 0);
    check(pthread_create(&srv_thread, NULL, fake_server_main, NULL) == 0, "start fake server");

    CARemoteLayerClient *client =
        [[CARemoteLayerClient alloc] initWithServerPort:g_fake_server_port];
    check(client != nil && [client clientId] >= 100 && [client clientId] < 0x80000000u,
          "client registered with fake server");

    CALayer *root = [CALayer layer];
    root.frame = CGRectMake(0, 0, 100, 100);
    client.layer = root;

    /* 1. First commit uploads imgA once. */
    O2Image *imgA = [[O2Image alloc] initWithWidth:16 height:16 tag:1];
    root.contents = imgA;
    _CACommitAllClients();

    check(atomic_load(&g_iosurface_create_count) == 1, "commit 1: IOSurfaceCreate == 1");
    check(atomic_load(&g_bitmap_ctx_create_count) == 1, "commit 1: CGBitmapContextCreate == 1");
    check(atomic_load(&g_draw_image_count) == 1, "commit 1: CGContextDrawImage == 1");
    check(atomic_load(&g_o2_lookup_count) == 1, "commit 1: O2Image class lookup == 1");

    pthread_mutex_lock(&g_capture_lock);
    check(g_last_node_count == 1, "commit 1: node_count == 1");
    uint32_t sidA = g_last_nodes[0].iosurface_id;
    check((g_last_nodes[0].flags & CA_NODE_HAS_IOSURFACE) != 0 && sidA != 0,
          "commit 1: HAS_IOSURFACE and nonzero sidA");
    check(g_last_nodes[0].content_w == 16 && g_last_nodes[0].content_h == 16,
          "commit 1: dimensions 16x16");
    pthread_mutex_unlock(&g_capture_lock);

    pthread_mutex_lock(&g_ca_client_lock);
    check(g_clients[0].image_cache.count == 1, "commit 1: cache count == 1");
    pthread_mutex_unlock(&g_ca_client_lock);

    /* 2. Second commit with same imgA hits cache (zero new uploads). */
    _CACommitAllClients();
    check(atomic_load(&g_iosurface_create_count) == 1, "commit 2: zero new IOSurfaceCreate");
    check(atomic_load(&g_bitmap_ctx_create_count) == 1, "commit 2: zero new CGBitmapContextCreate");
    check(atomic_load(&g_draw_image_count) == 1, "commit 2: zero new CGContextDrawImage");
    check(atomic_load(&g_o2_lookup_count) == 1, "commit 2: O2Image lookup still cached");
    pthread_mutex_lock(&g_capture_lock);
    check(g_last_nodes[0].iosurface_id == sidA, "commit 2: reused exact sidA");
    pthread_mutex_unlock(&g_capture_lock);

    /* 3. Two layers sharing imgA reuse sidA with zero extra uploads. */
    CALayer *child = [CALayer layer];
    child.frame = CGRectMake(10, 10, 16, 16);
    child.contents = imgA;
    [root addSublayer:child];
    _CACommitAllClients();

    check(atomic_load(&g_iosurface_create_count) == 1, "commit 3: shared image uploads once");
    check(atomic_load(&g_o2_lookup_count) == 1, "commit 3: O2Image lookup still == 1");
    pthread_mutex_lock(&g_capture_lock);
    check(g_last_node_count == 2 && g_last_nodes[0].iosurface_id == sidA &&
              g_last_nodes[1].iosurface_id == sidA,
          "commit 3: both nodes reuse sidA");
    pthread_mutex_unlock(&g_capture_lock);

    /* Release caller's ref to imgA; cache must keep imgA alive until swapped out. */
    int dealloc_before = atomic_load(&g_o2_dealloc_count);
    [imgA release];
    imgA = nil;
    check(atomic_load(&g_o2_dealloc_count) == dealloc_before,
          "cache retains CGImageRef key while referenced");

    /* 4. Swap to imgB -> uploads new IOSurface and evicts imgA after RPC. */
    O2Image *imgB = [[O2Image alloc] initWithWidth:32 height:24 tag:2];
    root.contents = imgB;
    child.contents = nil;
    _CACommitAllClients();

    check(atomic_load(&g_iosurface_create_count) == 2, "commit 4: IOSurfaceCreate == 2");
    check(atomic_load(&g_bitmap_ctx_create_count) == 2, "commit 4: CGBitmapContextCreate == 2");
    check(atomic_load(&g_draw_image_count) == 2, "commit 4: CGContextDrawImage == 2");
    pthread_mutex_lock(&g_capture_lock);
    uint32_t sidB = g_last_nodes[0].iosurface_id;
    check((g_last_nodes[0].flags & CA_NODE_HAS_IOSURFACE) != 0 && sidB != 0 && sidB != sidA,
          "commit 4: new nonzero sidB != sidA");
    check(g_last_nodes[0].content_w == 32 && g_last_nodes[0].content_h == 24,
          "commit 4: dimensions 32x24");
    check((g_last_nodes[1].flags & CA_NODE_HAS_IOSURFACE) == 0,
          "commit 4: cleared child has no surface");
    pthread_mutex_unlock(&g_capture_lock);

    pthread_mutex_lock(&g_ca_client_lock);
    check(g_clients[0].image_cache.count == 1, "commit 4: cache evicted imgA (count == 1)");
    pthread_mutex_unlock(&g_ca_client_lock);
    check(atomic_load(&g_o2_dealloc_count) == dealloc_before + 1,
          "commit 4: evicted imgA was released");

    /* 5. Clearing contents evicts imgB. */
    root.contents = nil;
    _CACommitAllClients();
    pthread_mutex_lock(&g_ca_client_lock);
    check(g_clients[0].image_cache.count == 0, "commit 5: cache empty after clearing contents");
    pthread_mutex_unlock(&g_ca_client_lock);

    /* 6. Zero-sized O2Image does not upload or enter cache. */
    O2Image *imgZero = [[O2Image alloc] initWithWidth:0 height:16 tag:3];
    root.contents = imgZero;
    _CACommitAllClients();
    check(atomic_load(&g_iosurface_create_count) == 2, "commit 6: zero-sized image skipped");
    pthread_mutex_lock(&g_ca_client_lock);
    check(g_clients[0].image_cache.count == 0, "commit 6: zero-sized image not cached");
    pthread_mutex_unlock(&g_ca_client_lock);
    [imgZero release];

    /* 7. Direct IOSurfaceRef still bypasses upload and cache. */
    int32_t iw = 8, ih = 8, bpe = 4, bpr = 32, pfmt = 0x42475241;
    CFNumberRef nw = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &iw);
    CFNumberRef nh = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &ih);
    CFNumberRef nbpe = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpe);
    CFNumberRef nbpr = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpr);
    CFNumberRef npfmt = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pfmt);
    const void *keys[] = { kIOSurfaceWidth, kIOSurfaceHeight, kIOSurfaceBytesPerElement,
                           kIOSurfaceBytesPerRow, kIOSurfacePixelFormat };
    const void *vals[] = { nw, nh, nbpe, nbpr, npfmt };
    CFDictionaryRef props = CFDictionaryCreate(kCFAllocatorDefault, keys, vals, 5,
                                               &kCFTypeDictionaryKeyCallBacks,
                                               &kCFTypeDictionaryValueCallBacks);
    IOSurfaceRef directSurf = IOSurfaceCreate(props);
    CFRelease(nw); CFRelease(nh); CFRelease(nbpe); CFRelease(nbpr); CFRelease(npfmt);
    CFRelease(props);
    check(directSurf != NULL, "create direct IOSurface");
    if (directSurf != NULL) {
        root.contents = (id)directSurf;
        _CACommitAllClients();
        check(atomic_load(&g_iosurface_create_count) == 2,
              "commit 7: direct IOSurface not re-uploaded");
        pthread_mutex_lock(&g_capture_lock);
        check(g_last_nodes[0].iosurface_id == (uint32_t)IOSurfaceGetID(directSurf) &&
                  g_last_nodes[0].content_w == 8 && g_last_nodes[0].content_h == 8,
              "commit 7: direct IOSurface ID and dims forwarded");
        pthread_mutex_unlock(&g_capture_lock);
        pthread_mutex_lock(&g_ca_client_lock);
        check(g_clients[0].image_cache.count == 0,
              "commit 7: direct IOSurface not inserted in cache");
        pthread_mutex_unlock(&g_ca_client_lock);
        root.contents = nil;
        CFRelease(directSurf);
    }

    /* 8. Concurrent commits + invalidate release cached entries cleanly. */
    O2Image *imgC = [[O2Image alloc] initWithWidth:20 height:12 tag:4];
    root.contents = imgC;
    _CACommitAllClients();
    check(atomic_load(&g_iosurface_create_count) == 3, "commit 8: uploaded imgC");
    int dealloc_before_inv = atomic_load(&g_o2_dealloc_count);
    [imgC release];
    imgC = nil;
    check(atomic_load(&g_o2_dealloc_count) == dealloc_before_inv,
          "commit 8: cache retains imgC before invalidate");

    pthread_t t1, t2;
    struct stress_ctx sc = { 0 };
    pthread_create(&t1, NULL, stress_committer, &sc);
    pthread_create(&t2, NULL, stress_committer, &sc);
    pthread_join(t1, NULL);
    pthread_join(t2, NULL);
    check(atomic_load(&g_iosurface_create_count) == 3,
          "concurrent commits: zero redundant uploads");

    /* Drop layer's ref before invalidate so invalidate's cache release drops the last ref. */
    root.contents = nil;
    check(atomic_load(&g_o2_dealloc_count) == dealloc_before_inv,
          "commit 8: cache still retains imgC until invalidate");

    [client invalidate];
    [client release];
    pthread_mutex_lock(&g_ca_client_lock);
    check(!g_clients[0].used && g_clients[0].image_cache.count == 0,
          "invalidate: cleared slot and cache");
    pthread_mutex_unlock(&g_ca_client_lock);
    check(atomic_load(&g_o2_dealloc_count) == dealloc_before_inv + 1,
          "invalidate: released cached imgC");

    [imgB release];
    imgB = nil;

    atomic_store(&g_fake_stop, 1);
    pthread_join(srv_thread, NULL);
    mach_port_mod_refs(mach_task_self(), g_fake_server_port, MACH_PORT_RIGHT_SEND, -1);
    mach_port_mod_refs(mach_task_self(), g_fake_server_port, MACH_PORT_RIGHT_RECEIVE, -1);

    [pool release];
    printf("cgimage_iosurface_cache_test: %d checks / %d failures\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
