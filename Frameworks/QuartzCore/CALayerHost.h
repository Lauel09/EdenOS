/* SPDX-License-Identifier: MPL-2.0 */
#pragma once

#import <QuartzCore/CALayer.h>
#include <stdint.h>

@interface CALayerHost : CALayer {
    uint32_t _contextId;
    BOOL _preservesFlip;
    BOOL _inheritsSecurity;
    BOOL _resizesHostedContext;
    BOOL _rendersAsynchronously;
    BOOL _asynchronousOpaque;
    BOOL _transformsToScreenSpace;
    BOOL _sequestered;
}

@property uint32_t contextId;
@property BOOL preservesFlip;
@property BOOL inheritsSecurity;
@property BOOL resizesHostedContext;
@property BOOL rendersAsynchronously;
@property BOOL asynchronousOpaque;
@property BOOL transformsToScreenSpace;
@property BOOL sequestered;

@end
