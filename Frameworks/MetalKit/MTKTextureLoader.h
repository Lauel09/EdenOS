/*
 * MTKTextureLoader.h - MetalKit texture loader
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#pragma once

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>

typedef NSString *MTKTextureLoaderOption;
extern MTKTextureLoaderOption const MTKTextureLoaderOptionAllocateMipmaps;
extern MTKTextureLoaderOption const MTKTextureLoaderOptionGenerateMipmaps;
extern MTKTextureLoaderOption const MTKTextureLoaderOptionSRGB;

@interface MTKTextureLoader : NSObject
@property (nonatomic, readonly) id<MTLDevice> device;

- (instancetype)initWithDevice:(id<MTLDevice>)device;
- (nullable id<MTLTexture>)newTextureWithData:(NSData *)data
                                      options:(nullable NSDictionary *)options
                                        error:(NSError * _Nullable * _Nullable)error;
@end
