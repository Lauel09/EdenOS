/* SPDX-License-Identifier: MPL-2.0 */
/* app_vlc_9_caopengllayer_test.m -- Host macOS & EdenOS parity probe for
 * APP-VLC-9: unmodified VLC 3.0.24 real libcaopengllayer_plugin.dylib
 * OpenGL video output (VLCCAOpenGLLayer / CAOpenGLLayer + CGL/GL2.1).
 *
 * Strictly macOS-clean: builds with stock macOS SDK and dlopen()s libvlc.
 */

#import <AppKit/AppKit.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <OpenGL/OpenGL.h>
#import <OpenGL/gl.h>
#import <QuartzCore/QuartzCore.h>
#include <dlfcn.h>
#include <math.h>
#include <objc/objc-exception.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef GL_RGBA8
#define GL_RGBA8 0x8058
#endif
#ifndef GL_FRAMEBUFFER_BINDING
#define GL_FRAMEBUFFER_BINDING 0x8CA6
#endif

typedef struct libvlc_instance_t libvlc_instance_t;
typedef struct libvlc_media_t libvlc_media_t;
typedef struct libvlc_media_player_t libvlc_media_player_t;

typedef libvlc_instance_t *(*pfn_libvlc_new)(int, const char *const *);
typedef void (*pfn_libvlc_release)(libvlc_instance_t *);
typedef libvlc_media_t *(*pfn_libvlc_media_new_path)(libvlc_instance_t *, const char *);
typedef void (*pfn_libvlc_media_release)(libvlc_media_t *);
typedef libvlc_media_player_t *(*pfn_libvlc_media_player_new_from_media)(libvlc_media_t *);
typedef void (*pfn_libvlc_media_player_release)(libvlc_media_player_t *);
typedef void (*pfn_libvlc_media_player_set_nsobject)(libvlc_media_player_t *, void *);
typedef int (*pfn_libvlc_media_player_play)(libvlc_media_player_t *);
typedef void (*pfn_libvlc_media_player_stop)(libvlc_media_player_t *);
typedef int (*pfn_libvlc_media_player_get_state)(libvlc_media_player_t *);

static int g_checks = 0;
static int g_fails = 0;

static void check_bool(const char *name, int cond) {
    g_checks++;
    if (!cond) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", name, cond ? 1 : 0);
    fflush(stdout);
}

typedef struct {
    int width;
    int height;
    uint8_t *rgba; /* width * height * 4 */
    double luma_std;
    double chroma_std;
} FrameSample;

static void compute_frame_stats(FrameSample *f) {
    if (!f || !f->rgba || f->width <= 0 || f->height <= 0) {
        return;
    }
    size_t count = (size_t)f->width * (size_t)f->height;
    double sum_y = 0.0, sum_y2 = 0.0;
    double sum_c = 0.0, sum_c2 = 0.0;
    for (size_t i = 0; i < count; i++) {
        double r = f->rgba[i * 4 + 0];
        double g = f->rgba[i * 4 + 1];
        double b = f->rgba[i * 4 + 2];
        double y = 0.299 * r + 0.587 * g + 0.114 * b;
        double c = fabs(r - g) + fabs(g - b) + fabs(b - r);
        sum_y += y;
        sum_y2 += y * y;
        sum_c += c;
        sum_c2 += c * c;
    }
    double mean_y = sum_y / (double)count;
    double var_y = (sum_y2 / (double)count) - (mean_y * mean_y);
    double mean_c = sum_c / (double)count;
    double var_c = (sum_c2 / (double)count) - (mean_c * mean_c);
    f->luma_std = var_y > 0.0 ? sqrt(var_y) : 0.0;
    f->chroma_std = var_c > 0.0 ? sqrt(var_c) : 0.0;
}

static double frame_diff_ratio(const FrameSample *a, const FrameSample *b) {
    if (!a || !b || !a->rgba || !b->rgba) {
        return 0.0;
    }
    if (a->width != b->width || a->height != b->height || a->width <= 0 || a->height <= 0) {
        return 0.0;
    }
    size_t count = (size_t)a->width * (size_t)a->height;
    size_t diff_px = 0;
    for (size_t i = 0; i < count; i++) {
        int dr = abs((int)a->rgba[i * 4 + 0] - (int)b->rgba[i * 4 + 0]);
        int dg = abs((int)a->rgba[i * 4 + 1] - (int)b->rgba[i * 4 + 1]);
        int db = abs((int)a->rgba[i * 4 + 2] - (int)b->rgba[i * 4 + 2]);
        if (dr + dg + db > 18) {
            diff_px++;
        }
    }
    return (double)diff_px / (double)count;
}

static int read_cgimage_rgba(CGImageRef img, FrameSample *out) {
    if (!img || !out) {
        return 0;
    }
    size_t w = CGImageGetWidth(img);
    size_t h = CGImageGetHeight(img);
    if (w < 16 || h < 16 || w > 4096 || h > 4096) {
        return 0;
    }
    uint8_t *buf = (uint8_t *)calloc(w * h, 4);
    if (!buf) {
        return 0;
    }
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    if (!cs) {
        free(buf);
        return 0;
    }
    CGContextRef cg = CGBitmapContextCreate(
        buf, w, h, 8, w * 4, cs, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (!cg) {
        free(buf);
        return 0;
    }
    CGContextDrawImage(cg, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h), img);
    CGContextRelease(cg);

    out->width = (int)w;
    out->height = (int)h;
    out->rgba = buf;
    compute_frame_stats(out);
    return 1;
}

/* Minimal container conforming to VLC's VLCOpenGLVideoViewEmbedding protocol. */
@interface VLCProbeContainer : NSView
@property (nonatomic, strong) CAOpenGLLayer *attachedLayer;
@property (nonatomic, strong) NSView *attachedView;
@property (nonatomic, assign) BOOL layerWasAttached;
@property (nonatomic, assign) BOOL layerWasRemoved;
- (void)addVoutLayer:(CALayer *)aLayer;
- (void)removeVoutLayer:(CALayer *)aLayer;
- (void)addVoutSubview:(NSView *)aView;
- (void)removeVoutSubview:(NSView *)aView;
@end

@implementation VLCProbeContainer

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        [self setWantsLayer:YES];
    }
    return self;
}

- (void)addVoutLayer:(CALayer *)aLayer {
    if (!aLayer) {
        return;
    }
    if (CGRectIsEmpty(aLayer.bounds)) {
        aLayer.bounds = CGRectMake(0, 0, 320, 240);
    }
    if ([aLayer isKindOfClass:[CAOpenGLLayer class]]) {
        self.attachedLayer = (CAOpenGLLayer *)aLayer;
        self.layerWasAttached = YES;
    }
    if (self.layer) {
        [self.layer addSublayer:aLayer];
    }
}

- (void)removeVoutLayer:(CALayer *)aLayer {
    if (aLayer) {
        [aLayer removeFromSuperlayer];
    }
    self.layerWasRemoved = YES;
    if (aLayer == self.attachedLayer) {
        self.attachedLayer = nil;
    }
}

- (void)addVoutSubview:(NSView *)aView {
    if (!aView) {
        return;
    }
    [aView setFrame:self.bounds];
    [self addSubview:aView];
    [aView setWantsLayer:YES];
    self.attachedView = aView;
    CALayer *l = [aView layer];
    if (l) {
        if (CGRectIsEmpty(l.bounds)) {
            l.bounds = CGRectMake(0, 0, 320, 240);
        }
        if ([l isKindOfClass:[CAOpenGLLayer class]]) {
            self.attachedLayer = (CAOpenGLLayer *)l;
            self.layerWasAttached = YES;
        }
    }
}

- (void)removeVoutSubview:(NSView *)aView {
    if (aView) {
        [aView removeFromSuperview];
    }
    self.layerWasRemoved = YES;
    if (aView == self.attachedView) {
        self.attachedView = nil;
        self.attachedLayer = nil;
    }
}

@end

typedef struct {
    CGLPixelFormatObj pf;
    CGLContextObj ctx;
    GLuint fbo;
    GLuint colorRbo;
    int w;
    int h;
} HostFBOSampler;

static void fbo_sampler_destroy(HostFBOSampler *s, CAOpenGLLayer *layer) {
    if (!s) {
        return;
    }
    if (s->ctx) {
        CGLContextObj prev = CGLGetCurrentContext();
        if (CGLSetCurrentContext(s->ctx) == kCGLNoError) {
            if (s->colorRbo) {
                glDeleteRenderbuffers(1, &s->colorRbo);
            }
            if (s->fbo) {
                glDeleteFramebuffers(1, &s->fbo);
            }
            CGLSetCurrentContext(prev == s->ctx ? NULL : prev);
        }
        if (layer) {
            [layer releaseCGLContext:s->ctx];
        } else {
            CGLReleaseContext(s->ctx);
        }
        s->ctx = NULL;
    }
    if (s->pf) {
        if (layer) {
            [layer releaseCGLPixelFormat:s->pf];
        } else {
            CGLReleasePixelFormat(s->pf);
        }
        s->pf = NULL;
    }
    s->fbo = 0;
    s->colorRbo = 0;
    s->w = 0;
    s->h = 0;
}

static int sample_layer_frame(CAOpenGLLayer *layer, HostFBOSampler *sampler, FrameSample *out) {
    if (!layer || !out) {
        return 0;
    }
    memset(out, 0, sizeof(*out));

    if (CGRectIsEmpty(layer.bounds)) {
        layer.bounds = CGRectMake(0, 0, 320, 240);
    }

    /* Trigger CAOpenGLLayer display first. On EdenOS this runs the real
     * QuartzCore CAOpenGLLayer FBO + glReadPixels -> layer.contents path. */
    [layer display];

    id contents = [layer contents];
    if (contents != nil && CFGetTypeID((__bridge CFTypeRef)contents) == CGImageGetTypeID()) {
        CGImageRef img = (__bridge CGImageRef)contents;
        if (read_cgimage_rgba(img, out)) {
            return 1;
        }
    }

    /* Host macOS Core Animation composites CAOpenGLLayer directly without
     * exposing a CGImageRef in layer.contents; sample via the layer's own
     * copyCGLPixelFormat / copyCGLContext / canDrawInCGLContext / drawInCGLContext
     * into an offscreen FBO. */
    if (!sampler) {
        return 0;
    }
    if (!sampler->pf) {
        sampler->pf = [layer copyCGLPixelFormatForDisplayMask:0];
        if (!sampler->pf) {
            return 0;
        }
    }
    if (!sampler->ctx) {
        sampler->ctx = [layer copyCGLContextForPixelFormat:sampler->pf];
        if (!sampler->ctx) {
            return 0;
        }
    }

    int w = (int)lround(layer.bounds.size.width > 0 ? layer.bounds.size.width : 320.0);
    int h = (int)lround(layer.bounds.size.height > 0 ? layer.bounds.size.height : 240.0);
    if (w < 16)
        w = 320;
    if (h < 16)
        h = 240;

    CGLContextObj prevCtx = CGLGetCurrentContext();
    if (CGLSetCurrentContext(sampler->ctx) != kCGLNoError) {
        return 0;
    }

    if (sampler->fbo == 0 || sampler->w != w || sampler->h != h) {
        if (sampler->colorRbo) {
            glDeleteRenderbuffers(1, &sampler->colorRbo);
            sampler->colorRbo = 0;
        }
        if (sampler->fbo) {
            glDeleteFramebuffers(1, &sampler->fbo);
            sampler->fbo = 0;
        }
        glGenFramebuffers(1, &sampler->fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, sampler->fbo);
        glGenRenderbuffers(1, &sampler->colorRbo);
        glBindRenderbuffer(GL_RENDERBUFFER, sampler->colorRbo);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
                                  sampler->colorRbo);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            CGLSetCurrentContext(prevCtx);
            return 0;
        }
        sampler->w = w;
        sampler->h = h;
    }

    int got = 0;
    CFTimeInterval now = CACurrentMediaTime();
    if ([layer canDrawInCGLContext:sampler->ctx
                       pixelFormat:sampler->pf
                      forLayerTime:now
                       displayTime:NULL]) {
        GLint prevFbo = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, sampler->fbo);
        glViewport(0, 0, w, h);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        [layer drawInCGLContext:sampler->ctx
                    pixelFormat:sampler->pf
                   forLayerTime:now
                    displayTime:NULL];
        glFlush();
        glBindFramebuffer(GL_FRAMEBUFFER, sampler->fbo);

        uint8_t *buf = (uint8_t *)calloc((size_t)w * (size_t)h, 4);
        if (buf) {
            GLint prevAlign = 4;
            glGetIntegerv(GL_PACK_ALIGNMENT, &prevAlign);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, buf);
            glPixelStorei(GL_PACK_ALIGNMENT, prevAlign);
            out->width = w;
            out->height = h;
            out->rgba = buf;
            compute_frame_stats(out);
            got = 1;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
    }

    CGLSetCurrentContext(prevCtx);
    return got;
}

typedef struct {
    pfn_libvlc_media_player_stop fn_stop;
    libvlc_media_player_t *mp;
    volatile int done;
} StopArgs;

static void *stop_thread_main(void *arg) {
    StopArgs *a = (StopArgs *)arg;
    if (a && a->fn_stop && a->mp) {
        a->fn_stop(a->mp);
    }
    if (a) {
        __sync_synchronize();
        a->done = 1;
    }
    return NULL;
}

static void pump_runloop(double seconds) {
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, seconds, false);
}

static void uncaught_exception_handler(NSException *e) {
    fprintf(stderr, "UNCAUGHT NSException: name=%s reason=%s\n", [[e name] UTF8String],
            [[e reason] UTF8String]);
    fflush(stderr);
}

static void objc_uncaught_handler(id e) {
    if ([e isKindOfClass:[NSException class]]) {
        NSException *ex = (NSException *)e;
        fprintf(stderr, "OBJC-UNCAUGHT NSException: name=%s reason=%s\n", [[ex name] UTF8String],
                [[ex reason] UTF8String]);
    } else {
        fprintf(stderr, "OBJC-UNCAUGHT id=%p class=%s\n", (__bridge void *)e,
                object_getClassName(e));
    }
    fflush(stderr);
}

int main(int argc, char **argv) {
    @autoreleasepool {
        objc_setUncaughtExceptionHandler(&objc_uncaught_handler);
        NSSetUncaughtExceptionHandler(&uncaught_exception_handler);
        const char *libvlc_path = "/Applications/VLC.app/Contents/MacOS/lib/libvlc.5.dylib";
        const char *media_path = NULL;
        int verbose = 0;

        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--libvlc") == 0 && i + 1 < argc) {
                libvlc_path = argv[++i];
            } else if (strcmp(argv[i], "--media") == 0 && i + 1 < argc) {
                media_path = argv[++i];
            } else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--verbose") == 0) {
                verbose = 1;
            }
        }

        if (!media_path || !media_path[0]) {
            fprintf(stderr, "Usage: %s [--libvlc <path>] --media <mp4>\n", argv[0]);
            return 2;
        }

        /* Ensure plugin path is discoverable next to libvlc.5.dylib. */
        NSString *libPathStr = [NSString stringWithUTF8String:libvlc_path];
        NSString *libDir = [libPathStr stringByDeletingLastPathComponent];
        NSString *macosDir = [libDir stringByDeletingLastPathComponent];
        NSString *pluginsDir = [macosDir stringByAppendingPathComponent:@"plugins"];
        if ([[NSFileManager defaultManager] fileExistsAtPath:pluginsDir]) {
            setenv("VLC_PLUGIN_PATH", [pluginsDir UTF8String], 1);
        }

        void *handle = dlopen(libvlc_path, RTLD_NOW | RTLD_LOCAL);
        if (!handle) {
            fprintf(stderr, "dlopen(%s) failed: %s\n", libvlc_path, dlerror());
            return 3;
        }

        pfn_libvlc_new fn_new = (pfn_libvlc_new)dlsym(handle, "libvlc_new");
        pfn_libvlc_release fn_release = (pfn_libvlc_release)dlsym(handle, "libvlc_release");
        pfn_libvlc_media_new_path fn_media_new =
            (pfn_libvlc_media_new_path)dlsym(handle, "libvlc_media_new_path");
        pfn_libvlc_media_release fn_media_release =
            (pfn_libvlc_media_release)dlsym(handle, "libvlc_media_release");
        pfn_libvlc_media_player_new_from_media fn_mp_new =
            (pfn_libvlc_media_player_new_from_media)dlsym(handle,
                                                          "libvlc_media_player_new_from_media");
        pfn_libvlc_media_player_release fn_mp_release =
            (pfn_libvlc_media_player_release)dlsym(handle, "libvlc_media_player_release");
        pfn_libvlc_media_player_set_nsobject fn_mp_set_nsobject =
            (pfn_libvlc_media_player_set_nsobject)dlsym(handle, "libvlc_media_player_set_nsobject");
        pfn_libvlc_media_player_play fn_mp_play =
            (pfn_libvlc_media_player_play)dlsym(handle, "libvlc_media_player_play");
        pfn_libvlc_media_player_stop fn_mp_stop =
            (pfn_libvlc_media_player_stop)dlsym(handle, "libvlc_media_player_stop");
        pfn_libvlc_media_player_get_state fn_mp_state =
            (pfn_libvlc_media_player_get_state)dlsym(handle, "libvlc_media_player_get_state");

        if (!fn_new || !fn_release || !fn_media_new || !fn_media_release || !fn_mp_new ||
            !fn_mp_release || !fn_mp_set_nsobject || !fn_mp_play || !fn_mp_stop || !fn_mp_state) {
            fprintf(stderr, "Missing required libvlc symbols in %s\n", libvlc_path);
            dlclose(handle);
            return 4;
        }

        const char *vlc_args[10];
        int vlc_argc = 0;
        vlc_args[vlc_argc++] = "--no-interact";
        vlc_args[vlc_argc++] = "--vout=caopengllayer";
        vlc_args[vlc_argc++] = "--aout=auhal";
        vlc_args[vlc_argc++] = "--video-filter=";
        vlc_args[vlc_argc++] = "--no-video-title-show";
        vlc_args[vlc_argc++] = "--no-osd";
        if (verbose) {
            vlc_args[vlc_argc++] = "-vv";
        }

        libvlc_instance_t *inst = fn_new(vlc_argc, vlc_args);
        if (!inst) {
            fprintf(stderr, "libvlc_new failed\n");
            dlclose(handle);
            return 5;
        }

        libvlc_media_t *media = fn_media_new(inst, media_path);
        if (!media) {
            fprintf(stderr, "libvlc_media_new_path(%s) failed\n", media_path);
            fn_release(inst);
            dlclose(handle);
            return 6;
        }

        libvlc_media_player_t *mp = fn_mp_new(media);
        fn_media_release(media);
        if (!mp) {
            fprintf(stderr, "libvlc_media_player_new_from_media failed\n");
            fn_release(inst);
            dlclose(handle);
            return 7;
        }

        VLCProbeContainer *container =
            [[VLCProbeContainer alloc] initWithFrame:NSMakeRect(0, 0, 320, 240)];
        fn_mp_set_nsobject(mp, (__bridge void *)container);

        int play_rc = fn_mp_play(mp);
        if (play_rc != 0) {
            fprintf(stderr, "libvlc_media_player_play failed: %d\n", play_rc);
        }

        HostFBOSampler sampler;
        memset(&sampler, 0, sizeof(sampler));

        FrameSample samples[32];
        memset(samples, 0, sizeof(samples));
        int sample_count = 0;

        /* Pump run loop for up to 4.0s (or until media ends after >= 6 samples). */
        CFTimeInterval t0 = CACurrentMediaTime();
        CFTimeInterval last_sample_t = 0.0;
        while (CACurrentMediaTime() - t0 < 4.5) {
            pump_runloop(0.02);

            if (container.attachedLayer != nil) {
                CFTimeInterval now = CACurrentMediaTime();
                if (now - last_sample_t >= 0.12 && sample_count < 32) {
                    FrameSample s;
                    if (sample_layer_frame(container.attachedLayer, &sampler, &s)) {
                        /* Record every rendered frame that has valid pixels. */
                        if (s.luma_std > 1.0 || s.chroma_std > 1.0) {
                            samples[sample_count++] = s;
                            last_sample_t = now;
                            if (verbose) {
                                fprintf(stderr, "sample[%d]: %dx%d luma_std=%.2f chroma_std=%.2f\n",
                                        sample_count - 1, s.width, s.height, s.luma_std,
                                        s.chroma_std);
                            }
                        } else {
                            free(s.rgba);
                        }
                    }
                }
            }

            int st = fn_mp_state(mp);
            if ((st == 6 /* Ended */ || st == 7 /* Error */) &&
                (sample_count >= 3 || CACurrentMediaTime() - t0 > 2.5)) {
                break;
            }
            if (sample_count >= 8 && CACurrentMediaTime() - t0 > 1.5) {
                break;
            }
        }

        int nonblank_count = 0;
        double max_diff = 0.0;
        for (int i = 0; i < sample_count; i++) {
            if (samples[i].luma_std > 5.0 || samples[i].chroma_std > 5.0) {
                nonblank_count++;
            }
        }
        for (int i = 0; i < sample_count; i++) {
            for (int j = i + 1; j < sample_count; j++) {
                double d = frame_diff_ratio(&samples[i], &samples[j]);
                if (d > max_diff) {
                    max_diff = d;
                }
            }
        }

        if (verbose) {
            fprintf(stderr, "summary: attached=%d samples=%d nonblank=%d max_diff=%.6f\n",
                    container.layerWasAttached ? 1 : 0, sample_count, nonblank_count, max_diff);
        }

        /* Release our sampler GL resources before VLC tears down the layer. */
        fbo_sampler_destroy(&sampler, container.attachedLayer);

        /* Stop on a worker thread while pumping the main runloop so VLC's
         * dispatch_sync(dispatch_get_main_queue(), ...) in Close() cannot deadlock. */
        StopArgs stop_args = {fn_mp_stop, mp, 0};
        pthread_t stop_thr;
        int thr_ok = (pthread_create(&stop_thr, NULL, stop_thread_main, &stop_args) == 0);
        if (thr_ok) {
            CFTimeInterval st0 = CACurrentMediaTime();
            while (!stop_args.done && CACurrentMediaTime() - st0 < 5.0) {
                pump_runloop(0.02);
            }
            pthread_join(stop_thr, NULL);
        } else {
            fn_mp_stop(mp);
        }
        pump_runloop(0.05);

        fn_mp_release(mp);
        fn_release(inst);
        pump_runloop(0.05);

        for (int i = 0; i < sample_count; i++) {
            free(samples[i].rgba);
        }

        check_bool("vlc_caopengl_layer_attached", container.layerWasAttached ? 1 : 0);
        check_bool("vlc_caopengl_frames_rendered_ge_3", sample_count >= 3 ? 1 : 0);
        check_bool("vlc_caopengl_frames_nonblank", nonblank_count >= 3 ? 1 : 0);
        check_bool("vlc_caopengl_frames_advancing_ge_0002", max_diff >= 0.002 ? 1 : 0);
        check_bool("vlc_caopengl_clean_teardown",
                   (container.layerWasRemoved && stop_args.done) ? 1 : 0);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-VLC-9-CAOPENGLLAYER-PROBE-DONE\n");
        fflush(stdout);

        return (g_fails == 0) ? 0 : 1;
    }
}
