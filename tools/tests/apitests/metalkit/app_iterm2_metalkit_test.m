/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_iterm2_metalkit_test.m - Differential host-vs-EdenOS parity probe for
 *                              APP-ITERM2-METALKIT-1 (MetalKit MTKTextureLoader
 *                              options and texture descriptor wiring).
 *
 * Strictly macOS-clean; compiles identically against stock Apple MacOSX.sdk
 * and EdenOS MetalKit.framework.
 */

#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <MetalKit/MetalKit.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_int(const char *name, long long got, long long expected) {
    g_checks++;
    printf("CHECK %s: %lld\n", name, got);
    if (got != expected) {
        fprintf(stderr, "FAIL %s: got=%lld expected=%lld\n", name, got, expected);
        g_fails++;
    }
}

static void check_str(const char *name, NSString *got, NSString *expected) {
    g_checks++;
    const char *gs = got ? [got UTF8String] : "(null)";
    printf("CHECK %s: %s\n", name, gs);
    if (!got || ![got isEqualToString:expected]) {
        fprintf(stderr, "FAIL %s: got=%s expected=%s\n", name, gs,
                expected ? [expected UTF8String] : "(null)");
        g_fails++;
    }
}

static CGImageRef make_test_cgimage(size_t w, size_t h) {
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    uint8_t *buf = (uint8_t *)calloc(w * h * 4, 1);
    if (!buf) {
        CGColorSpaceRelease(cs);
        return NULL;
    }
    for (size_t i = 0; i < w * h; i++) {
        buf[i * 4 + 0] = 255;
        buf[i * 4 + 1] = 128;
        buf[i * 4 + 2] = 64;
        buf[i * 4 + 3] = 255;
    }
    CGContextRef ctx = CGBitmapContextCreate(
        buf, w, h, 8, w * 4, cs, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGImageRef img = ctx ? CGBitmapContextCreateImage(ctx) : NULL;
    if (ctx) {
        CGContextRelease(ctx);
    }
    CGColorSpaceRelease(cs);
    free(buf);
    return img;
}

static const uint8_t kTestPNG2x2[75] = {
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44,
    0x52, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x02, 0x08, 0x06, 0x00, 0x00, 0x00, 0x72,
    0xb6, 0x0d, 0x24, 0x00, 0x00, 0x00, 0x12, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0xf8,
    0xcf, 0xc0, 0xf0, 0x1f, 0x0c, 0x81, 0x34, 0x18, 0x00, 0x00, 0x49, 0xc8, 0x09, 0xf7, 0xf9,
    0xab, 0xb6, 0x0d, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};

int main(void) {
    @autoreleasepool {
        /* 1. Exact MTKTextureLoader NSString * constants (verified against MacOSX.sdk) */
        check_str("const.error_domain", MTKTextureLoaderErrorDomain,
                  @"MTKTextureLoaderErrorDomain");
        check_str("const.error_key", MTKTextureLoaderErrorKey, @"MTKTextureLoaderErrorKey");
        check_str("const.opt_allocate_mipmaps", MTKTextureLoaderOptionAllocateMipmaps,
                  @"MTKTextureLoaderOptionAllocateMipmaps");
        check_str("const.opt_generate_mipmaps", MTKTextureLoaderOptionGenerateMipmaps,
                  @"MTKTextureLoaderOptionGenerateMipmaps");
        check_str("const.opt_srgb", MTKTextureLoaderOptionSRGB, @"MTKTextureLoaderOptionSRGB");
        check_str("const.opt_texture_usage", MTKTextureLoaderOptionTextureUsage,
                  @"MTKTextureLoaderOptionTextureUsage");
        check_str("const.opt_cpu_cache_mode", MTKTextureLoaderOptionTextureCPUCacheMode,
                  @"MTKTextureLoaderOptionTextureCPUCacheMode");
        check_str("const.opt_storage_mode", MTKTextureLoaderOptionTextureStorageMode,
                  @"MTKTextureLoaderOptionTextureStorageMode");
        check_str("const.opt_cube_layout", MTKTextureLoaderOptionCubeLayout,
                  @"MTKTextureLoaderOptionCubeLayout");
        check_str("const.cube_layout_vertical", MTKTextureLoaderCubeLayoutVertical,
                  @"MTKTextureLoaderCubeLayoutVertical");
        check_str("const.opt_origin", MTKTextureLoaderOptionOrigin,
                  @"MTKTextureLoaderOptionOrigin");
        check_str("const.origin_top_left", MTKTextureLoaderOriginTopLeft,
                  @"MTKTextureLoaderOriginTopLeft");
        check_str("const.origin_bottom_left", MTKTextureLoaderOriginBottomLeft,
                  @"MTKTextureLoaderOriginBottomLeft");
        check_str("const.origin_flipped_vertically", MTKTextureLoaderOriginFlippedVertically,
                  @"MTKTextureLoaderOriginFlippedVertically");
        check_str("const.opt_load_as_array", MTKTextureLoaderOptionLoadAsArray,
                  @"MTKTextureLoaderOptionLoadAsArray");

        /* 2. Class & selector introspection */
        Class loaderCls = [MTKTextureLoader class];
        check_int("class.loader_nonnil", loaderCls != Nil, 1);
        check_int("sel.init_with_device",
                  [loaderCls instancesRespondToSelector:@selector(initWithDevice:)], 1);
        check_int(
            "sel.new_tex_data",
            [loaderCls instancesRespondToSelector:@selector(newTextureWithData:options:error:)], 1);
        check_int(
            "sel.new_tex_cgimage",
            [loaderCls instancesRespondToSelector:@selector(newTextureWithCGImage:options:error:)],
            1);
        check_int(
            "sel.new_tex_url",
            [loaderCls
                instancesRespondToSelector:@selector(newTextureWithContentsOfURL:options:error:)],
            1);
        check_int(
            "sel.new_tex_urls",
            [loaderCls
                instancesRespondToSelector:@selector(newTexturesWithContentsOfURLs:options:error:)],
            1);

        /* 3. Deterministic error-path behavior (works with or without GPU device) */
        id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
        MTKTextureLoader *loader = [[MTKTextureLoader alloc] initWithDevice:dev];
        check_int("loader.nonnil", loader != nil, 1);

        NSError *err = nil;
        NSURL *missingURL = [NSURL fileURLWithPath:@"/nonexistent/hb_iterm2_metalkit.png"];
        id<MTLTexture> missingTex = [loader newTextureWithContentsOfURL:missingURL
                                                                options:nil
                                                                  error:&err];
        check_int("err.missing_url_nil", missingTex == nil, 1);
        check_int("err.missing_url_err_nonnil", err != nil, 1);
        check_str("err.missing_url_domain", err ? [err domain] : nil, MTKTextureLoaderErrorDomain);

        err = nil;
        NSData *badData = [NSData dataWithBytes:"notanimage" length:10];
        id<MTLTexture> badTex = [loader newTextureWithData:badData options:nil error:&err];
        check_int("err.bad_data_nil", badTex == nil, 1);
        check_int("err.bad_data_err_nonnil", err != nil, 1);
        check_str("err.bad_data_domain", err ? [err domain] : nil, MTKTextureLoaderErrorDomain);

        /* 4. Runtime device verification (runs whenever a Metal device is present) */
        if (dev) {
            CGImageRef img = make_test_cgimage(8, 8);
            if (!img) {
                fprintf(stderr, "FAIL runtime.make_cgimage\n");
                g_fails++;
            } else {
                err = nil;
                id<MTLTexture> t1 = [loader
                    newTextureWithCGImage:img
                                  options:@{
                                      MTKTextureLoaderOptionTextureStorageMode :
                                          @(MTLStorageModeShared),
                                      MTKTextureLoaderOptionTextureUsage : @(
                                          MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget),
                                      MTKTextureLoaderOptionTextureCPUCacheMode :
                                          @(MTLCPUCacheModeDefaultCache),
                                      MTKTextureLoaderOptionSRGB : @NO
                                  }
                                    error:&err];
                if (!t1 || err != nil || t1.width != 8 || t1.height != 8 ||
                    t1.storageMode != MTLStorageModeShared ||
                    t1.usage != (MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget) ||
                    t1.cpuCacheMode != MTLCPUCacheModeDefaultCache ||
                    t1.pixelFormat != MTLPixelFormatRGBA8Unorm || t1.mipmapLevelCount != 1) {
                    fprintf(stderr,
                            "FAIL runtime.cgimage_shared tex=%d err=%d w=%lu h=%lu sm=%lu "
                            "usage=%lu cm=%lu fmt=%lu mip=%lu\n",
                            t1 != nil, err != nil, (unsigned long)t1.width,
                            (unsigned long)t1.height, (unsigned long)t1.storageMode,
                            (unsigned long)t1.usage, (unsigned long)t1.cpuCacheMode,
                            (unsigned long)t1.pixelFormat, (unsigned long)t1.mipmapLevelCount);
                    g_fails++;
                }

                err = nil;
                id<MTLTexture> t2 =
                    [loader newTextureWithCGImage:img
                                          options:@{
                                              MTKTextureLoaderOptionTextureStorageMode :
                                                  @(MTLStorageModePrivate),
                                              MTKTextureLoaderOptionTextureUsage :
                                                  @(MTLTextureUsageShaderRead),
                                              MTKTextureLoaderOptionSRGB : @YES
                                          }
                                            error:&err];
                if (!t2 || err != nil || t2.width != 8 || t2.height != 8 ||
                    t2.storageMode != MTLStorageModePrivate ||
                    t2.usage != MTLTextureUsageShaderRead ||
                    t2.pixelFormat != MTLPixelFormatRGBA8Unorm_sRGB) {
                    fprintf(stderr,
                            "FAIL runtime.cgimage_private_srgb tex=%d err=%d sm=%lu usage=%lu "
                            "fmt=%lu\n",
                            t2 != nil, err != nil, (unsigned long)t2.storageMode,
                            (unsigned long)t2.usage, (unsigned long)t2.pixelFormat);
                    g_fails++;
                }

                err = nil;
                id<MTLTexture> t3 =
                    [loader newTextureWithCGImage:img
                                          options:@{
                                              MTKTextureLoaderOptionTextureStorageMode :
                                                  @(MTLStorageModeShared),
                                              MTKTextureLoaderOptionAllocateMipmaps : @YES,
                                              MTKTextureLoaderOptionSRGB : @NO
                                          }
                                            error:&err];
                if (!t3 || err != nil || t3.mipmapLevelCount != 4) {
                    fprintf(stderr, "FAIL runtime.cgimage_mipmaps tex=%d err=%d mip=%lu\n",
                            t3 != nil, err != nil, (unsigned long)t3.mipmapLevelCount);
                    g_fails++;
                }

                err = nil;
                id<MTLTexture> t4 =
                    [loader newTextureWithCGImage:img
                                          options:@{
                                              MTKTextureLoaderOptionTextureCPUCacheMode :
                                                  @(MTLCPUCacheModeWriteCombined),
                                              MTKTextureLoaderOptionOrigin :
                                                  MTKTextureLoaderOriginFlippedVertically,
                                              MTKTextureLoaderOptionSRGB : @NO
                                          }
                                            error:&err];
                if (!t4 || err != nil || t4.width != 8 || t4.height != 8) {
                    fprintf(stderr, "FAIL runtime.cgimage_wc_flip tex=%d err=%d\n", t4 != nil,
                            err != nil);
                    g_fails++;
                }

                CGImageRelease(img);
            }

            /* Data & URL loading with 2x2 PNG */
            NSData *pngData = [NSData dataWithBytes:kTestPNG2x2 length:sizeof(kTestPNG2x2)];
            err = nil;
            id<MTLTexture> tData = [loader
                newTextureWithData:pngData
                           options:@{
                               MTKTextureLoaderOptionTextureStorageMode : @(MTLStorageModePrivate),
                               MTKTextureLoaderOptionTextureUsage :
                                   @(MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite),
                               MTKTextureLoaderOptionSRGB : @NO
                           }
                             error:&err];
            if (!tData || err != nil || tData.width != 2 || tData.height != 2 ||
                tData.storageMode != MTLStorageModePrivate ||
                tData.usage != (MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite)) {
                fprintf(stderr,
                        "FAIL runtime.png_data tex=%d err=%d w=%lu h=%lu sm=%lu usage=%lu\n",
                        tData != nil, err != nil, (unsigned long)tData.width,
                        (unsigned long)tData.height, (unsigned long)tData.storageMode,
                        (unsigned long)tData.usage);
                g_fails++;
            }

            NSString *tmpPath = @"/tmp/hb_app_iterm2_metalkit_test.png";
            if ([pngData writeToFile:tmpPath atomically:YES]) {
                err = nil;
                NSURL *tmpURL = [NSURL fileURLWithPath:tmpPath];
                id<MTLTexture> tURL =
                    [loader newTextureWithContentsOfURL:tmpURL
                                                options:@{
                                                    MTKTextureLoaderOptionTextureStorageMode :
                                                        @(MTLStorageModeShared),
                                                    MTKTextureLoaderOptionTextureUsage :
                                                        @(MTLTextureUsageShaderRead),
                                                    MTKTextureLoaderOptionSRGB : @NO
                                                }
                                                  error:&err];
                unlink([tmpPath UTF8String]);
                if (!tURL || err != nil || tURL.width != 2 || tURL.height != 2 ||
                    tURL.storageMode != MTLStorageModeShared ||
                    tURL.usage != MTLTextureUsageShaderRead) {
                    fprintf(stderr,
                            "FAIL runtime.png_url tex=%d err=%d w=%lu h=%lu sm=%lu usage=%lu\n",
                            tURL != nil, err != nil, (unsigned long)tURL.width,
                            (unsigned long)tURL.height, (unsigned long)tURL.storageMode,
                            (unsigned long)tURL.usage);
                    g_fails++;
                }
            } else {
                fprintf(stderr, "FAIL runtime.write_tmp_png\n");
                g_fails++;
            }
        }

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-ITERM2-METALKIT-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
