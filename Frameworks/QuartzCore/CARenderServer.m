/* SPDX-License-Identifier: MPL-2.0
 * CARenderServer.m -- Minimal QuartzCore CARenderServer client,
 * CARemoteLayerServer, CARemoteLayerClient, and CAContext (CANON Phase 4D).
 *
 * Commits CALayer trees over Mach IPC to SkyLightServer
 * (com.apple.CARenderServer), which composites them into a W8 IOSurface and
 * presents through the SkyLight display path to GOP / virtio-gpu.
 * Display geometry and pixel format are always discovered at runtime.
 */
#import <QuartzCore/CARenderServer.h>
#import <QuartzCore/CARemoteLayerClient.h>
#import <QuartzCore/CARemoteLayerServer.h>
#import <QuartzCore/CAContext.h>
#import <QuartzCore/CALayer.h>
#import <CoreGraphics/CoreGraphics.h>
#import <IOSurface/IOSurface.h>
#import <Foundation/Foundation.h>

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <mach/mach.h>
#include <servers/bootstrap.h>

#include "SkyLightServer/CARenderProto.h"

/* SkyLight display query (linked via SkyLight.framework) */
extern CGRect SLDisplayBounds(unsigned int display);
extern unsigned int SLMainDisplayID(void);

NSString *const kCAContextDisplayId   = @"displayId";
NSString *const kCAContextDisplayName = @"displayName";
NSString *const kCAContextName        = @"name";
NSString *const kCAContextPortNumber  = @"portNumber";
NSString *const kCAContextDisplayable = @"displayable";

/* --- Mach helper to talk to com.apple.CARenderServer --- */

static pthread_mutex_t g_ca_client_lock = PTHREAD_MUTEX_INITIALIZER;
static mach_port_t g_server_port = MACH_PORT_NULL;

static mach_port_t ca_lookup_server_port(void)
{
    pthread_mutex_lock(&g_ca_client_lock);
    if (g_server_port != MACH_PORT_NULL) {
        mach_port_type_t pt = 0;
        if (mach_port_type(mach_task_self(), g_server_port, &pt) == KERN_SUCCESS &&
            (pt & MACH_PORT_TYPE_SEND)) {
            mach_port_t p = g_server_port;
            pthread_mutex_unlock(&g_ca_client_lock);
            return p;
        }
        mach_port_deallocate(mach_task_self(), g_server_port);
        g_server_port = MACH_PORT_NULL;
    }
    mach_port_t p = MACH_PORT_NULL;
    if (bootstrap_look_up(bootstrap_port, CA_RENDER_SERVICE_NAME, &p) == KERN_SUCCESS &&
        p != MACH_PORT_NULL) {
        g_server_port = p;
    }
    pthread_mutex_unlock(&g_ca_client_lock);
    return p;
}

static mach_port_t ca_make_reply_port(void)
{
    mach_port_t p = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &p) != KERN_SUCCESS)
        return MACH_PORT_NULL;
    return p;
}

static void ca_destroy_reply_port(mach_port_t p)
{
    if (p != MACH_PORT_NULL)
        mach_port_mod_refs(mach_task_self(), p, MACH_PORT_RIGHT_RECEIVE, -1);
}

static kern_return_t ca_rpc(mach_port_t server_port,
                            void *req, mach_msg_size_t req_size, int32_t msg_id,
                            int is_complex,
                            void *rep_buf, mach_msg_size_t rep_buf_size)
{
    if (server_port == MACH_PORT_NULL)
        return KERN_INVALID_NAME;
    mach_port_t reply = ca_make_reply_port();
    if (reply == MACH_PORT_NULL)
        return KERN_RESOURCE_SHORTAGE;

    mach_msg_header_t *h = (mach_msg_header_t *)req;
    h->msgh_bits = MACH_MSGH_BITS_SET(
        MACH_MSG_TYPE_COPY_SEND, MACH_MSG_TYPE_MAKE_SEND_ONCE, 0,
        is_complex ? MACH_MSGH_BITS_COMPLEX : 0);
    h->msgh_size = req_size;
    h->msgh_remote_port = server_port;
    h->msgh_local_port = reply;
    h->msgh_reserved = 0;
    h->msgh_id = msg_id;

    kern_return_t kr = mach_msg(h, MACH_SEND_MSG | MACH_SEND_TIMEOUT,
                                req_size, 0, MACH_PORT_NULL, 2000,
                                MACH_PORT_NULL);
    if (kr == KERN_SUCCESS) {
        mach_msg_header_t *rh = (mach_msg_header_t *)rep_buf;
        memset(rep_buf, 0, rep_buf_size);
        kr = mach_msg(rh, MACH_RCV_MSG | MACH_RCV_TIMEOUT,
                      0, rep_buf_size, reply, 2000, MACH_PORT_NULL);
        if (kr == KERN_SUCCESS && rh->msgh_id != msg_id + 100)
            kr = KERN_FAILURE;
    }
    ca_destroy_reply_port(reply);
    return kr;
}

/* --- Cached O2Image class lookup --- */

static Class s_o2_image_class = Nil;
static pthread_once_t s_o2_image_class_once = PTHREAD_ONCE_INIT;

static void ca_init_o2_image_class(void)
{
    s_o2_image_class = NSClassFromString(@"O2Image");
}

static Class ca_get_o2_image_class(void)
{
    pthread_once(&s_o2_image_class_once, ca_init_o2_image_class);
    return s_o2_image_class;
}

/* --- Per-client CGImageRef -> IOSurfaceRef cache --- */

struct ca_cgimage_cache_entry {
    CGImageRef image;      /* retained so pointer reuse cannot alias a freed image */
    IOSurfaceRef surface;  /* retained global BGRA IOSurface holding uploaded pixels */
    uint32_t surface_id;
    uint32_t content_w;
    uint32_t content_h;
    uint64_t last_used_gen;
};

struct ca_cgimage_cache {
    struct ca_cgimage_cache_entry *entries;
    uint32_t count;
    uint32_t capacity;
};

static int ca_cgimage_cache_push_entry(struct ca_cgimage_cache *cache,
                                       const struct ca_cgimage_cache_entry *entry)
{
    if (cache->count == cache->capacity) {
        uint32_t new_cap = (cache->capacity == 0) ? 8u : cache->capacity * 2u;
        if (new_cap < cache->capacity)
            return 0;
        struct ca_cgimage_cache_entry *grown =
            realloc(cache->entries, (size_t)new_cap * sizeof(*grown));
        if (grown == NULL)
            return 0;
        cache->entries = grown;
        cache->capacity = new_cap;
    }
    cache->entries[cache->count++] = *entry;
    return 1;
}

static struct ca_cgimage_cache_entry *ca_cgimage_cache_lookup(
    struct ca_cgimage_cache *cache, CGImageRef img, uint64_t gen)
{
    for (uint32_t i = 0; i < cache->count; i++) {
        if (cache->entries[i].image == img) {
            cache->entries[i].last_used_gen = gen;
            return &cache->entries[i];
        }
    }
    return NULL;
}

static void ca_cgimage_cache_collect_stale(struct ca_cgimage_cache *cache,
                                           uint64_t min_keep_gen,
                                           struct ca_cgimage_cache *out_evicted)
{
    uint32_t i = 0;
    while (i < cache->count) {
        if (cache->entries[i].last_used_gen < min_keep_gen) {
            struct ca_cgimage_cache_entry e = cache->entries[i];
            cache->entries[i] = cache->entries[--cache->count];
            if (out_evicted == NULL || !ca_cgimage_cache_push_entry(out_evicted, &e)) {
                if (e.surface != NULL)
                    CFRelease(e.surface);
                if (e.image != NULL)
                    CGImageRelease(e.image);
            }
        } else {
            i++;
        }
    }
}

static void ca_cgimage_cache_release_all(struct ca_cgimage_cache *cache)
{
    for (uint32_t i = 0; i < cache->count; i++) {
        if (cache->entries[i].surface != NULL)
            CFRelease(cache->entries[i].surface);
        if (cache->entries[i].image != NULL)
            CGImageRelease(cache->entries[i].image);
    }
    free(cache->entries);
    cache->entries = NULL;
    cache->count = 0;
    cache->capacity = 0;
}

/* --- Layer tree serialization --- */

struct ca_serial_buf {
    ca_layer_node_t nodes[CA_MAX_TREE_NODES];
    uint32_t count;
    IOSurfaceRef retained_surfaces[CA_MAX_TREE_NODES]; /* keeps referenced surfaces alive across RPC */
    IOSurfaceRef node_surfaces[CA_MAX_TREE_NODES];     /* parallel to nodes[]; NULL if no IOSurface */
    uint32_t retained_count;
    struct ca_cgimage_cache *cache;
    uint64_t commit_gen;
};

static IOSurfaceRef ca_upload_cgimage_to_iosurface(CGImageRef img,
                                                   uint32_t *out_sid,
                                                   uint32_t *out_w,
                                                   uint32_t *out_h)
{
    if (img == NULL)
        return NULL;
    size_t w = CGImageGetWidth(img);
    size_t h = CGImageGetHeight(img);
    if (w == 0 || h == 0 || w > (size_t)(INT32_MAX / 4) || h > (size_t)INT32_MAX)
        return NULL;
    int32_t iw = (int32_t)w;
    int32_t ih = (int32_t)h;
    int32_t bpe = 4;
    int32_t bpr = (int32_t)(w * 4);
    int32_t pfmt = 0x42475241; /* 'BGRA' */

    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 6,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (dict == NULL)
        return NULL;

    CFNumberRef nw = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &iw);
    CFNumberRef nh = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &ih);
    CFNumberRef nbpe = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpe);
    CFNumberRef nbpr = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpr);
    CFNumberRef npfmt = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pfmt);
    if (nw == NULL || nh == NULL || nbpe == NULL || nbpr == NULL || npfmt == NULL) {
        if (nw != NULL) CFRelease(nw);
        if (nh != NULL) CFRelease(nh);
        if (nbpe != NULL) CFRelease(nbpe);
        if (nbpr != NULL) CFRelease(nbpr);
        if (npfmt != NULL) CFRelease(npfmt);
        CFRelease(dict);
        return NULL;
    }
    CFDictionarySetValue(dict, kIOSurfaceWidth, nw);
    CFDictionarySetValue(dict, kIOSurfaceHeight, nh);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerElement, nbpe);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerRow, nbpr);
    CFDictionarySetValue(dict, kIOSurfacePixelFormat, npfmt);
    CFDictionarySetValue(dict, kIOSurfaceIsGlobal, kCFBooleanTrue);

    IOSurfaceRef surf = IOSurfaceCreate(dict);
    CFRelease(nw); CFRelease(nh); CFRelease(nbpe);
    CFRelease(nbpr); CFRelease(npfmt); CFRelease(dict);

    if (surf == NULL)
        return NULL;

    uint32_t sid = (uint32_t)IOSurfaceGetID(surf);
    if (sid == 0) {
        CFRelease(surf);
        return NULL;
    }

    if (IOSurfaceLock(surf, 0, NULL) != KERN_SUCCESS) {
        CFRelease(surf);
        return NULL;
    }

    int uploaded = 0;
    void *base = IOSurfaceGetBaseAddress(surf);
    size_t actual_bpr = IOSurfaceGetBytesPerRow(surf);
    if (base != NULL) {
        memset(base, 0, actual_bpr * h);
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        if (cs != NULL) {
            CGContextRef ctx = CGBitmapContextCreate(
                base, w, h, 8, actual_bpr, cs,
                kCGBitmapByteOrder32Little | kCGImageAlphaPremultipliedFirst);
            if (ctx != NULL) {
                CGContextDrawImage(ctx, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h), img);
                CGContextRelease(ctx);
                uploaded = 1;
            }
            CGColorSpaceRelease(cs);
        }
    }
    IOSurfaceUnlock(surf, 0, NULL);

    if (!uploaded) {
        CFRelease(surf);
        return NULL;
    }

    if (out_sid != NULL)
        *out_sid = sid;
    if (out_w != NULL)
        *out_w = (uint32_t)w;
    if (out_h != NULL)
        *out_h = (uint32_t)h;
    return surf;
}

static void ca_serialize_layer_rec(CALayer *layer, int32_t parent_idx,
                                   struct ca_serial_buf *sb)
{
    if (layer == nil || sb->count >= CA_MAX_TREE_NODES)
        return;

    uint32_t idx = sb->count++;
    ca_layer_node_t *n = &sb->nodes[idx];
    memset(n, 0, sizeof(*n));
    n->node_id = idx + 1;
    n->parent_index = parent_idx;

    CGRect r = (parent_idx < 0) ? [layer bounds] : [layer frame];
    if (parent_idx < 0) {
        /* Root layer: origin from frame if set, size from bounds */
        CGRect f = [layer frame];
        n->x = (float)f.origin.x;
        n->y = (float)f.origin.y;
        n->w = (float)r.size.width;
        n->h = (float)r.size.height;
    } else {
        n->x = (float)r.origin.x;
        n->y = (float)r.origin.y;
        n->w = (float)r.size.width;
        n->h = (float)r.size.height;
    }
    n->opacity = [layer opacity];
    n->z_position = (float)[layer zPosition];
    n->corner_radius = (float)[layer cornerRadius];

    if ([layer isHidden])
        n->flags |= CA_NODE_HIDDEN;
    if ([layer masksToBounds])
        n->flags |= CA_NODE_MASKS_TO_BOUNDS;

    CGColorRef bg = [layer backgroundColor];
    if (bg != NULL) {
        size_t nc = CGColorGetNumberOfComponents(bg);
        const CGFloat *c = CGColorGetComponents(bg);
        if (c != NULL && nc >= 4) {
            n->bg_r = (float)c[0];
            n->bg_g = (float)c[1];
            n->bg_b = (float)c[2];
            n->bg_a = (float)c[3];
            n->flags |= CA_NODE_HAS_BGCOLOR;
        } else if (c != NULL && nc == 2) {
            n->bg_r = (float)c[0];
            n->bg_g = (float)c[0];
            n->bg_b = (float)c[0];
            n->bg_a = (float)c[1];
            n->flags |= CA_NODE_HAS_BGCOLOR;
        }
    }

    id contents = [layer contents];
    if (contents != nil) {
        Class o2ImgCls = ca_get_o2_image_class();
        if (o2ImgCls != Nil && [contents isKindOfClass:o2ImgCls]) {
            CGImageRef img = (CGImageRef)contents;
            struct ca_cgimage_cache_entry *hit =
                (sb->cache != NULL) ? ca_cgimage_cache_lookup(sb->cache, img, sb->commit_gen) : NULL;
            if (hit != NULL) {
                n->iosurface_id = hit->surface_id;
                n->content_w = hit->content_w;
                n->content_h = hit->content_h;
                n->flags |= CA_NODE_HAS_IOSURFACE;
                sb->node_surfaces[idx] = hit->surface;
                if (hit->surface != NULL && sb->retained_count < CA_MAX_TREE_NODES)
                    sb->retained_surfaces[sb->retained_count++] =
                        (IOSurfaceRef)CFRetain(hit->surface);
            } else {
                uint32_t sid = 0, cw = 0, ch = 0;
                IOSurfaceRef surf = ca_upload_cgimage_to_iosurface(img, &sid, &cw, &ch);
                if (surf != NULL) {
                    if (sb->cache != NULL) {
                        struct ca_cgimage_cache_entry e = {
                            .image = img,
                            .surface = surf,
                            .surface_id = sid,
                            .content_w = cw,
                            .content_h = ch,
                            .last_used_gen = sb->commit_gen,
                        };
                        if (ca_cgimage_cache_push_entry(sb->cache, &e)) {
                            CGImageRetain(img);
                            CFRetain(surf);
                        }
                    }
                    if (sb->retained_count < CA_MAX_TREE_NODES) {
                        sb->retained_surfaces[sb->retained_count++] = surf;
                        sb->node_surfaces[idx] = surf;
                    } else {
                        CFRelease(surf);
                    }
                    n->iosurface_id = sid;
                    n->content_w = cw;
                    n->content_h = ch;
                    n->flags |= CA_NODE_HAS_IOSURFACE;
                }
            }
        } else if (CFGetTypeID((CFTypeRef)contents) == IOSurfaceGetTypeID()) {
            IOSurfaceRef surf = (IOSurfaceRef)contents;
            n->iosurface_id = (uint32_t)IOSurfaceGetID(surf);
            n->content_w = (uint32_t)IOSurfaceGetWidth(surf);
            n->content_h = (uint32_t)IOSurfaceGetHeight(surf);
            if (n->iosurface_id != 0) {
                n->flags |= CA_NODE_HAS_IOSURFACE;
                sb->node_surfaces[idx] = surf;
                if (sb->retained_count < CA_MAX_TREE_NODES)
                    sb->retained_surfaces[sb->retained_count++] =
                        (IOSurfaceRef)CFRetain(surf);
            }
        }
    }

    NSArray *subs = [layer sublayers];
    for (CALayer *child in subs) {
        ca_serialize_layer_rec(child, (int32_t)idx, sb);
    }
}

/* --- Active client registry for CATransaction commit/flush --- */

#define CA_MAX_LOCAL_CLIENTS 64
struct ca_registered_client {
    int used;
    void *owner;        /* weak pointer to CARemoteLayerClient or CAContext */
    mach_port_t port;
    uint32_t context_id;
    CALayer *(*get_layer)(void *owner);
    uint64_t client_gen;
    uint64_t commit_gen;
    struct ca_cgimage_cache image_cache;
};

static struct ca_registered_client g_clients[CA_MAX_LOCAL_CLIENTS];
static uint64_t g_next_client_gen = 1;

static void ca_register_client(void *owner, mach_port_t port, uint32_t ctx_id,
                               CALayer *(*get_layer)(void *))
{
    pthread_mutex_lock(&g_ca_client_lock);
    for (int i = 0; i < CA_MAX_LOCAL_CLIENTS; i++) {
        if (!g_clients[i].used) {
            g_clients[i].used = 1;
            g_clients[i].owner = owner;
            g_clients[i].port = port;
            g_clients[i].context_id = ctx_id;
            g_clients[i].get_layer = get_layer;
            g_clients[i].client_gen = g_next_client_gen++;
            g_clients[i].commit_gen = 0;
            memset(&g_clients[i].image_cache, 0, sizeof(g_clients[i].image_cache));
            break;
        }
    }
    pthread_mutex_unlock(&g_ca_client_lock);
}

static void ca_unregister_client(void *owner)
{
    struct ca_cgimage_cache evicted = { 0 };
    pthread_mutex_lock(&g_ca_client_lock);
    for (int i = 0; i < CA_MAX_LOCAL_CLIENTS; i++) {
        if (g_clients[i].used && g_clients[i].owner == owner) {
            evicted = g_clients[i].image_cache;
            memset(&g_clients[i].image_cache, 0, sizeof(g_clients[i].image_cache));
            g_clients[i].used = 0;
            g_clients[i].owner = NULL;
            g_clients[i].client_gen = 0;
            g_clients[i].commit_gen = 0;
            break;
        }
    }
    pthread_mutex_unlock(&g_ca_client_lock);
    ca_cgimage_cache_release_all(&evicted);
}

static void ca_commit_client_slot(int slot_idx)
{
    pthread_mutex_lock(&g_ca_client_lock);
    struct ca_registered_client *c = &g_clients[slot_idx];
    if (!c->used || c->port == MACH_PORT_NULL || c->context_id == 0) {
        pthread_mutex_unlock(&g_ca_client_lock);
        return;
    }

    mach_port_t port = c->port;
    uint32_t context_id = c->context_id;
    uint64_t client_gen = c->client_gen;
    uint64_t commit_gen = ++c->commit_gen;
    CALayer *root = c->get_layer ? c->get_layer(c->owner) : nil;

    struct ca_serial_buf *sb = calloc(1, sizeof(*sb));
    if (sb == NULL) {
        pthread_mutex_unlock(&g_ca_client_lock);
        return;
    }
    sb->cache = &c->image_cache;
    sb->commit_gen = commit_gen;
    if (root != nil)
        ca_serialize_layer_rec(root, -1, sb);
    sb->cache = NULL;
    pthread_mutex_unlock(&g_ca_client_lock);

    mach_port_t surf_ports[CA_MAX_TREE_NODES];
    uint32_t surf_port_count = 0;
    for (uint32_t i = 0; i < sb->count; i++) {
        sb->nodes[i].surface_port_index = UINT32_MAX;
        if ((sb->nodes[i].flags & CA_NODE_HAS_IOSURFACE) && sb->node_surfaces[i] != NULL) {
            mach_port_t sp = IOSurfaceCreateMachPort(sb->node_surfaces[i]);
            if (sp != MACH_PORT_NULL) {
                sb->nodes[i].surface_port_index = surf_port_count;
                surf_ports[surf_port_count++] = sp;
            }
        }
    }

    size_t bytes = (size_t)sb->count * sizeof(ca_layer_node_t);
    vm_address_t ool_addr = 0;
    vm_size_t ool_alloc_sz = 0;
    if (bytes > 0) {
        ool_alloc_sz = round_page(bytes);
        if (vm_allocate(mach_task_self(), &ool_addr, ool_alloc_sz,
                        VM_FLAGS_ANYWHERE) == KERN_SUCCESS) {
            memcpy((void *)ool_addr, sb->nodes, bytes);
        } else {
            sb->count = 0;
            bytes = 0;
            ool_alloc_sz = 0;
        }
    }

    size_t ports_bytes = (size_t)surf_port_count * sizeof(mach_port_t);
    vm_address_t ports_ool_addr = 0;
    vm_size_t ports_ool_alloc_sz = 0;
    if (surf_port_count > 0 && sb->count > 0) {
        ports_ool_alloc_sz = round_page(ports_bytes);
        if (vm_allocate(mach_task_self(), &ports_ool_addr, ports_ool_alloc_sz,
                        VM_FLAGS_ANYWHERE) == KERN_SUCCESS) {
            memcpy((void *)ports_ool_addr, surf_ports, ports_bytes);
        } else {
            ports_ool_alloc_sz = 0;
        }
    }

    ca_msg_commit_req_t req;
    memset(&req, 0, sizeof(req));
    req.body.msgh_descriptor_count = 2;
    req.nodes_ool.address = (void *)ool_addr;
    req.nodes_ool.size = (mach_msg_size_t)bytes;
    req.nodes_ool.deallocate = FALSE;
    req.nodes_ool.copy = MACH_MSG_VIRTUAL_COPY;
    req.nodes_ool.type = MACH_MSG_OOL_DESCRIPTOR;
    req.surface_ports_ool.address = (void *)ports_ool_addr;
    req.surface_ports_ool.count = (ports_ool_addr != 0) ? surf_port_count : 0;
    req.surface_ports_ool.deallocate = FALSE;
    req.surface_ports_ool.copy = MACH_MSG_VIRTUAL_COPY;
    req.surface_ports_ool.disposition = MACH_MSG_TYPE_COPY_SEND;
    req.surface_ports_ool.type = MACH_MSG_OOL_PORTS_DESCRIPTOR;
    req.context_id = context_id;
    req.node_count = sb->count;
    req.present_now = 1;
    req.surface_port_count = req.surface_ports_ool.count;

    struct {
        ca_msg_commit_rep_t rep;
        mach_msg_trailer_t trailer;
    } rbuf;

    ca_rpc(port, &req, sizeof(req), CA_MSG_COMMIT_TREE, 1,
           &rbuf, sizeof(rbuf));

    if (ports_ool_addr != 0)
        vm_deallocate(mach_task_self(), ports_ool_addr, ports_ool_alloc_sz);
    if (ool_addr != 0)
        vm_deallocate(mach_task_self(), ool_addr, ool_alloc_sz);
    for (uint32_t i = 0; i < surf_port_count; i++)
        mach_port_deallocate(mach_task_self(), surf_ports[i]);

    /* Evict cache entries not referenced by this commit after the RPC completes. */
    struct ca_cgimage_cache evicted = { 0 };
    pthread_mutex_lock(&g_ca_client_lock);
    if (c->used && c->client_gen == client_gen && c->commit_gen == commit_gen)
        ca_cgimage_cache_collect_stale(&c->image_cache, commit_gen, &evicted);
    pthread_mutex_unlock(&g_ca_client_lock);

    ca_cgimage_cache_release_all(&evicted);
    for (uint32_t i = 0; i < sb->retained_count; i++)
        CFRelease(sb->retained_surfaces[i]);
    free(sb);
}

void _CACommitAllClients(void)
{
    for (int i = 0; i < CA_MAX_LOCAL_CLIENTS; i++) {
        ca_commit_client_slot(i);
    }
}

/* --- Server context create/destroy helpers --- */

static uint32_t ca_server_create_context(mach_port_t port, uint32_t display_id, float level)
{
    if (port == MACH_PORT_NULL)
        return 0;
    ca_msg_create_req_t req;
    memset(&req, 0, sizeof(req));
    req.client_pid = (uint32_t)getpid();
    req.display_id = display_id;
    req.level = level;

    struct {
        ca_msg_create_rep_t rep;
        mach_msg_trailer_t trailer;
    } rbuf;

    if (ca_rpc(port, &req, sizeof(req), CA_MSG_CREATE_CONTEXT, 0,
               &rbuf, sizeof(rbuf)) == KERN_SUCCESS && rbuf.rep.status == 0) {
        return rbuf.rep.context_id;
    }
    return 0;
}

static void ca_server_destroy_context(mach_port_t port, uint32_t ctx_id)
{
    if (port == MACH_PORT_NULL || ctx_id == 0)
        return;
    ca_msg_destroy_req_t req;
    memset(&req, 0, sizeof(req));
    req.context_id = ctx_id;

    struct {
        ca_msg_destroy_rep_t rep;
        mach_msg_trailer_t trailer;
    } rbuf;

    ca_rpc(port, &req, sizeof(req), CA_MSG_DESTROY_CONTEXT, 0,
           &rbuf, sizeof(rbuf));
}

/* --- Public C API: CARenderServer* --- */

bool CARenderServerIsRunning(void)
{
    return ca_lookup_server_port() != MACH_PORT_NULL;
}

mach_port_t CARenderServerGetServerPort(void)
{
    return ca_lookup_server_port();
}

mach_port_t CARenderServerGetPort(void)
{
    return ca_lookup_server_port();
}

static bool ca_query_display_properties(mach_port_t port, uint32_t displayId,
                                        uint32_t action, float reqScale,
                                        ca_msg_disp_props_rep_t *outRep)
{
    if (outRep == NULL)
        return false;
    if (port == MACH_PORT_NULL)
        port = ca_lookup_server_port();
    if (port == MACH_PORT_NULL)
        return false;

    ca_msg_disp_props_req_t req;
    memset(&req, 0, sizeof(req));
    req.display_id = displayId ? displayId : SLMainDisplayID();
    req.action = action;
    req.requested_scale = reqScale;

    struct {
        ca_msg_disp_props_rep_t rep;
        mach_msg_trailer_t trailer;
    } rbuf;

    kern_return_t kr = ca_rpc(port, &req, sizeof(req), CA_MSG_DISPLAY_PROPERTIES, 0,
                              &rbuf, sizeof(rbuf));
    if (kr == KERN_SUCCESS && rbuf.rep.status == 0) {
        *outRep = rbuf.rep;
        return true;
    }
    return false;
}

CGRect CARenderServerGetDisplayLogicalBounds(mach_port_t port, uint32_t displayId)
{
    ca_msg_disp_props_rep_t rep;
    if (ca_query_display_properties(port, displayId, CA_DISP_PROP_GET, 0.0f, &rep) &&
        rep.logical_width > 0 && rep.logical_height > 0) {
        return CGRectMake(0.0, 0.0, (CGFloat)rep.logical_width, (CGFloat)rep.logical_height);
    }
    if (displayId == 0)
        displayId = SLMainDisplayID();
    CGRect b = SLDisplayBounds(displayId);
    if (b.size.width > 0.0 && b.size.height > 0.0)
        return b;
    return CGRectMake(0.0, 0.0, (CGFloat)CA_DEFAULT_DISP_WIDTH, (CGFloat)CA_DEFAULT_DISP_HEIGHT);
}

float CARenderServerGetDisplayBackingScaleFactor(mach_port_t port, uint32_t displayId)
{
    ca_msg_disp_props_rep_t rep;
    if (ca_query_display_properties(port, displayId, CA_DISP_PROP_GET, 0.0f, &rep) &&
        rep.backing_scale >= 1.0f) {
        return rep.backing_scale;
    }
    return 1.0f;
}

bool CARenderServerSetDisplayBackingScaleFactor(mach_port_t port, uint32_t displayId,
                                                float scaleFactor)
{
    ca_msg_disp_props_rep_t rep;
    return ca_query_display_properties(port, displayId, CA_DISP_PROP_SET_SCALE,
                                       scaleFactor, &rep);
}

bool CARenderServerGetDisplayPixelSize(mach_port_t port, uint32_t displayId,
                                       uint32_t *outWidth, uint32_t *outHeight)
{
    ca_msg_disp_props_rep_t rep;
    if (ca_query_display_properties(port, displayId, CA_DISP_PROP_GET, 0.0f, &rep) &&
        rep.pixel_width > 0 && rep.pixel_height > 0) {
        if (outWidth != NULL) *outWidth = rep.pixel_width;
        if (outHeight != NULL) *outHeight = rep.pixel_height;
        return true;
    }
    return false;
}

bool CARenderServerRenderLayer(mach_port_t port, uint32_t clientId,
                               uint64_t layerId, IOSurfaceRef surface,
                               int32_t ox, int32_t oy)
{
    (void)layerId;
    if (surface == NULL)
        return false;
    if (port == MACH_PORT_NULL)
        port = ca_lookup_server_port();
    if (port == MACH_PORT_NULL)
        return false;

    mach_port_t surf_port = IOSurfaceCreateMachPort(surface);
    if (surf_port == MACH_PORT_NULL)
        return false;

    ca_msg_render_port_req_t req;
    memset(&req, 0, sizeof(req));
    req.body.msgh_descriptor_count = 1;
    req.surface_port.name = surf_port;
    req.surface_port.disposition = MACH_MSG_TYPE_COPY_SEND;
    req.surface_port.type = MACH_MSG_PORT_DESCRIPTOR;
    req.context_id = clientId;
    req.offset_x = ox;
    req.offset_y = oy;

    struct {
        ca_msg_render_rep_t rep;
        mach_msg_trailer_t trailer;
    } rbuf;

    kern_return_t kr = ca_rpc(port, &req, sizeof(req), CA_MSG_RENDER_TO_SURF_PORT, 1,
                              &rbuf, sizeof(rbuf));
    mach_port_deallocate(mach_task_self(), surf_port);
    return (kr == KERN_SUCCESS && rbuf.rep.status == 0);
}

bool CARenderServerRenderDisplay(mach_port_t port, CFStringRef displayName,
                                 IOSurfaceRef surface, int32_t ox, int32_t oy)
{
    (void)displayName;
    return CARenderServerRenderLayer(port, 0, 0, surface, ox, oy);
}

uint32_t CARenderServerGetFrameCounter(mach_port_t port)
{
    if (port == MACH_PORT_NULL)
        port = ca_lookup_server_port();
    if (port == MACH_PORT_NULL)
        return 0;

    ca_msg_dispinfo_req_t req;
    memset(&req, 0, sizeof(req));
    req.display_id = SLMainDisplayID();

    struct {
        ca_msg_dispinfo_rep_t rep;
        mach_msg_trailer_t trailer;
    } rbuf;

    if (ca_rpc(port, &req, sizeof(req), CA_MSG_GET_DISPLAY_INFO, 0,
               &rbuf, sizeof(rbuf)) == KERN_SUCCESS && rbuf.rep.status == 0) {
        return rbuf.rep.present_seq;
    }
    return 0;
}

bool CARenderServerPresentIOSurface(mach_port_t port, uint32_t displayId,
                                    IOSurfaceRef surface,
                                    uint32_t *outPresentSeq,
                                    uint32_t *outFrameCRC)
{
    if (surface == NULL)
        return false;
    if (port == MACH_PORT_NULL)
        port = ca_lookup_server_port();
    if (port == MACH_PORT_NULL)
        return false;

    uint32_t did = displayId ? displayId : SLMainDisplayID();
    struct {
        ca_msg_present_rep_t rep;
        mach_msg_trailer_t trailer;
    } rbuf;

    mach_port_t surf_port = IOSurfaceCreateMachPort(surface);
    if (surf_port == MACH_PORT_NULL)
        return false;

    ca_msg_present_port_req_t preq;
    memset(&preq, 0, sizeof(preq));
    preq.body.msgh_descriptor_count = 1;
    preq.surface_port.name = surf_port;
    preq.surface_port.disposition = MACH_MSG_TYPE_COPY_SEND;
    preq.surface_port.type = MACH_MSG_PORT_DESCRIPTOR;
    preq.display_id = did;
    kern_return_t pkr = ca_rpc(port, &preq, sizeof(preq),
                               CA_MSG_PRESENT_SURF_PORT, 1,
                               &rbuf, sizeof(rbuf));
    mach_port_deallocate(mach_task_self(), surf_port);
    if (pkr == KERN_SUCCESS && rbuf.rep.status == 0) {
        if (outPresentSeq != NULL)
            *outPresentSeq = rbuf.rep.present_seq;
        if (outFrameCRC != NULL)
            *outFrameCRC = rbuf.rep.frame_crc;
        return true;
    }
    return false;
}

/* --- CARemoteLayerServer --- */

@implementation CARemoteLayerServer

+ (CARemoteLayerServer *)sharedServer
{
    static CARemoteLayerServer *s_shared = nil;
    if (s_shared == nil) {
        s_shared = [[CARemoteLayerServer alloc] init];
    }
    return s_shared;
}

- (id)init
{
    self = [super init];
    if (self != nil) {
        _serverPort = ca_lookup_server_port();
    }
    return self;
}

- (mach_port_t)serverPort
{
    if (_serverPort == MACH_PORT_NULL)
        _serverPort = ca_lookup_server_port();
    return _serverPort;
}

@end

/* --- CARemoteLayerClient --- */

static CALayer *remote_client_get_layer(void *owner)
{
    return [(CARemoteLayerClient *)owner layer];
}

@implementation CARemoteLayerClient

- (instancetype)initWithServerPort:(mach_port_t)port
{
    self = [super init];
    if (self != nil) {
        _serverPort = (port != MACH_PORT_NULL) ? port : ca_lookup_server_port();
        _clientId = ca_server_create_context(_serverPort, SLMainDisplayID(), 0.0f);
        if (_clientId == 0) {
            static uint32_t s_local_cid = 0x80000001u;
            fprintf(stderr, "[EDEN-UNIMPL] CARemoteLayerClient: server port %u unreachable; "
                    "using local clientId\n", _serverPort);
            _clientId = s_local_cid++;
        } else {
            ca_register_client(self, _serverPort, _clientId, remote_client_get_layer);
        }
    }
    return self;
}

- (uint32_t)clientId
{
    return _clientId;
}

- (CALayer *)layer
{
    return _layer;
}

- (void)setLayer:(CALayer *)layer
{
    if (_layer != layer) {
        [layer retain];
        [_layer release];
        _layer = layer;
    }
}

- (void)invalidate
{
    if (!_invalidated) {
        _invalidated = YES;
        ca_unregister_client(self);
        if (_serverPort != MACH_PORT_NULL && _clientId != 0)
            ca_server_destroy_context(_serverPort, _clientId);
        [_layer release];
        _layer = nil;
    }
}

- (void)dealloc
{
    [self invalidate];
    [super dealloc];
}

@end

/* --- CAContext --- */

static CALayer *ca_context_get_layer(void *owner)
{
    return [(CAContext *)owner layer];
}

@implementation CAContext

+ (CAContext *)remoteContext
{
    return [self remoteContextWithOptions:nil];
}

+ (CAContext *)remoteContextWithOptions:(NSDictionary *)options
{
    CAContext *ctx = [[[self alloc] init] autorelease];
    if (ctx != nil) {
        ctx->_local = NO;
        ctx->_serverPort = ca_lookup_server_port();
        uint32_t dispId = SLMainDisplayID();
        id didObj = [options objectForKey:kCAContextDisplayId];
        if (didObj != nil && [didObj respondsToSelector:@selector(unsignedIntValue)])
            dispId = [didObj unsignedIntValue];
        ctx->_contextId = ca_server_create_context(ctx->_serverPort, dispId, 0.0f);
        if (ctx->_contextId != 0) {
            ca_register_client(ctx, ctx->_serverPort, ctx->_contextId, ca_context_get_layer);
        } else {
            static uint32_t s_local_ctx = 0x90000001u;
            fprintf(stderr, "[EDEN-UNIMPL] CAContext remoteContextWithOptions: "
                    "CARenderServer unreachable; using local contextId\n");
            ctx->_contextId = s_local_ctx++;
        }
    }
    return ctx;
}

+ (CAContext *)localContext
{
    return [self localContextWithOptions:nil];
}

+ (CAContext *)localContextWithOptions:(NSDictionary *)options
{
    (void)options;
    CAContext *ctx = [[[self alloc] init] autorelease];
    if (ctx != nil) {
        static uint32_t s_local_ctx = 0xa0000001u;
        ctx->_local = YES;
        ctx->_contextId = s_local_ctx++;
    }
    return ctx;
}

- (uint32_t)contextId { return _contextId; }
- (CALayer *)layer { return _layer; }
- (void)setLayer:(CALayer *)layer
{
    if (_layer != layer) {
        [layer retain];
        [_layer release];
        _layer = layer;
    }
}
- (float)level { return _level; }
- (void)setLevel:(float)level { _level = level; }

- (void)invalidate
{
    if (!_invalidated) {
        _invalidated = YES;
        ca_unregister_client(self);
        if (!_local && _serverPort != MACH_PORT_NULL && _contextId != 0)
            ca_server_destroy_context(_serverPort, _contextId);
        [_layer release];
        _layer = nil;
    }
}

- (void)dealloc
{
    [self invalidate];
    [super dealloc];
}

@end
