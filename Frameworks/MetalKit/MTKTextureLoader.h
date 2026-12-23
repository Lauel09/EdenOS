/*
 * MTKTextureLoader.h - MetalKit texture loader
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#pragma once

#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>

typedef NSString *MTKTextureLoaderError;
extern MTKTextureLoaderError const MTKTextureLoaderErrorDomain;
extern MTKTextureLoaderError const MTKTextureLoaderErrorKey;

typedef NSString *MTKTextureLoaderOption;
extern MTKTextureLoaderOption const MTKTextureLoaderOptionAllocateMipmaps;
extern MTKTextureLoaderOption const MTKTextureLoaderOptionGenerateMipmaps;
extern MTKTextureLoaderOption const MTKTextureLoaderOptionSRGB;
extern MTKTextureLoaderOption const MTKTextureLoaderOptionTextureUsage;
extern MTKTextureLoaderOption const MTKTextureLoaderOptionTextureCPUCacheMode;
extern MTKTextureLoaderOption const MTKTextureLoaderOptionTextureStorageMode;
extern MTKTextureLoaderOption const MTKTextureLoaderOptionCubeLayout;
extern MTKTextureLoaderOption const MTKTextureLoaderOptionOrigin;
extern MTKTextureLoaderOption const MTKTextureLoaderOptionLoadAsArray;

typedef NSString *MTKTextureLoaderCubeLayout;
extern MTKTextureLoaderCubeLayout const MTKTextureLoaderCubeLayoutVertical;

typedef NSString *MTKTextureLoaderOrigin;
extern MTKTextureLoaderOrigin const MTKTextureLoaderOriginTopLeft;
extern MTKTextureLoaderOrigin const MTKTextureLoaderOriginBottomLeft;
extern MTKTextureLoaderOrigin const MTKTextureLoaderOriginFlippedVertically;

typedef void (^MTKTextureLoaderCallback)(id<MTLTexture> texture, NSError *error);
typedef void (^MTKTextureLoaderArrayCallback)(NSArray *textures, NSError *error);

@interface MTKTextureLoader : NSObject
@property (nonatomic, readonly) id<MTLDevice> device;

- (instancetype)initWithDevice:(id<MTLDevice>)device;

- (id<MTLTexture>)newTextureWithContentsOfURL:(NSURL *)URL
                                      options:(NSDictionary *)options
                                        error:(NSError **)error;

- (NSArray *)newTexturesWithContentsOfURLs:(NSArray *)URLs
                                   options:(NSDictionary *)options
                                     error:(NSError **)error;

- (id<MTLTexture>)newTextureWithData:(NSData *)data
                             options:(NSDictionary *)options
                               error:(NSError **)error;

- (id<MTLTexture>)newTextureWithCGImage:(CGImageRef)cgImage
                                options:(NSDictionary *)options
                                  error:(NSError **)error;

- (void)newTextureWithContentsOfURL:(NSURL *)URL
                            options:(NSDictionary *)options
                  completionHandler:(MTKTextureLoaderCallback)completionHandler;

- (void)newTextureWithData:(NSData *)data
                   options:(NSDictionary *)options
         completionHandler:(MTKTextureLoaderCallback)completionHandler;

- (void)newTextureWithCGImage:(CGImageRef)cgImage
                      options:(NSDictionary *)options
            completionHandler:(MTKTextureLoaderCallback)completionHandler;
@end
