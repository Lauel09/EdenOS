/*
 * MTLTexture.h - Metal texture descriptor and texture protocol
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#pragma once

#import <Metal/MTLResource.h>
#import <Metal/MTLPixelFormat.h>
#import <Metal/MTLTypes.h>

typedef NS_ENUM(NSUInteger, MTLTextureType) {
    MTLTextureType1D                 = 0,
    MTLTextureType1DArray            = 1,
    MTLTextureType2D                 = 2,
    MTLTextureType2DArray            = 3,
    MTLTextureType2DMultisample      = 4,
    MTLTextureTypeCube               = 5,
    MTLTextureTypeCubeArray          = 6,
    MTLTextureType3D                 = 7,
};

typedef NS_OPTIONS(NSUInteger, MTLTextureUsage) {
    MTLTextureUsageUnknown         = 0x0000,
    MTLTextureUsageShaderRead      = 0x0001,
    MTLTextureUsageShaderWrite     = 0x0002,
    MTLTextureUsageRenderTarget    = 0x0004,
    MTLTextureUsagePixelFormatView = 0x0010,
};

@interface MTLTextureDescriptor : NSObject <NSCopying>
@property (nonatomic) MTLTextureType  textureType;
@property (nonatomic) MTLPixelFormat  pixelFormat;
@property (nonatomic) NSUInteger      width;
@property (nonatomic) NSUInteger      height;
@property (nonatomic) NSUInteger      depth;
@property (nonatomic) NSUInteger      mipmapLevelCount;
@property (nonatomic) NSUInteger      sampleCount;
@property (nonatomic) NSUInteger      arrayLength;
@property (nonatomic) MTLResourceOptions resourceOptions;
@property (nonatomic) MTLCPUCacheMode cpuCacheMode;
@property (nonatomic) MTLStorageMode  storageMode;
@property (nonatomic) MTLTextureUsage usage;

+ (MTLTextureDescriptor *)texture2DDescriptorWithPixelFormat:(MTLPixelFormat)pixelFormat
                                                       width:(NSUInteger)width
                                                      height:(NSUInteger)height
                                                   mipmapped:(BOOL)mipmapped;
@end

@protocol MTLTexture <MTLResource>
@property (readonly) MTLTextureType textureType;
@property (readonly) MTLPixelFormat pixelFormat;
@property (readonly) NSUInteger width;
@property (readonly) NSUInteger height;
@property (readonly) NSUInteger depth;
@property (readonly) NSUInteger mipmapLevelCount;
@property (readonly) NSUInteger sampleCount;
@property (readonly) NSUInteger arrayLength;
@property (readonly) MTLTextureUsage usage;

- (void)getBytes:(void *)pixelBytes
     bytesPerRow:(NSUInteger)bytesPerRow
   bytesPerImage:(NSUInteger)bytesPerImage
      fromRegion:(MTLRegion)region
     mipmapLevel:(NSUInteger)level
           slice:(NSUInteger)slice;

- (void)getBytes:(void *)pixelBytes
     bytesPerRow:(NSUInteger)bytesPerRow
      fromRegion:(MTLRegion)region
     mipmapLevel:(NSUInteger)level;

- (void)replaceRegion:(MTLRegion)region
          mipmapLevel:(NSUInteger)level
                slice:(NSUInteger)slice
            withBytes:(const void *)pixelBytes
          bytesPerRow:(NSUInteger)bytesPerRow
        bytesPerImage:(NSUInteger)bytesPerImage;

- (void)replaceRegion:(MTLRegion)region
          mipmapLevel:(NSUInteger)level
            withBytes:(const void *)pixelBytes
          bytesPerRow:(NSUInteger)bytesPerRow;
@end
