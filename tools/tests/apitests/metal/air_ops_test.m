/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Compiles the shared Metal shader corpus with the platform Metal stack and
 * builds a compute pipeline for every entry point. */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <stdio.h>

static NSString *const kCorpusHeader = @"#include <metal_stdlib>\n"
                                       @"using namespace metal;\n";

static NSArray<NSString *> *corpusKernels(void) {
    return @[
        @"kernel void buf_copy(device const float4 *in [[buffer(0)]],\n                     device float4 *out [[buffer(1)]],\n                     uint gid [[thread_position_in_grid]]) {\n    out[gid] = in[gid];\n}",
        @"kernel void buf_fma(device const float4 *a [[buffer(0)]],\n                    device const float4 *b [[buffer(1)]],\n                    device float4 *out [[buffer(2)]],\n                    constant uint &n [[buffer(3)]],\n                    uint gid [[thread_position_in_grid]]) {\n    if (gid < n)\n        out[gid] = a[gid] * 2.5f + b[gid] + float4(float(gid));\n}",
        @"kernel void buf_math(device const float4 *in [[buffer(0)]],\n                     device float4 *out [[buffer(1)]],\n                     uint gid [[thread_position_in_grid]]) {\n    float4 x = in[gid];\n    float4 y = sin(x) + cos(x) + tan(x) + exp(x) + log(x) + pow(x, x) + sqrt(x) +\n               floor(x) + ceil(x) + round(x) + trunc(x) + fract(x) + atan(x) +\n               abs(x) + sign(x) + min(x, x + 1.0f) + max(x, x - 1.0f) +\n               clamp(x, 0.0f, 1.0f) + mix(x, x + 1.0f, 0.5f) + step(x, x) +\n               smoothstep(0.0f, 1.0f, x);\n    out[gid] = y + float4(length(x), dot(x, x), x.x * x.y, float(gid));\n}",
        @"kernel void tex_sample(texture2d<float> tx [[texture(0)]],\n                       sampler smp [[sampler(0)]],\n                       device float4 *out [[buffer(0)]],\n                       uint gid [[thread_position_in_grid]]) {\n    out[gid] = tx.sample(smp, float2(0.25, 0.75)) +\n               float4(tx.get_width(), tx.get_height(), 0.0f, 0.0f) +\n               float4(float(gid));\n}",
    ];
}

static NSString *kernelName(NSString *source) {
    NSRange marker = [source rangeOfString:@"kernel void "];
    if (marker.location == NSNotFound)
        return @"unknown";
    NSUInteger start = marker.location + marker.length;
    NSRange paren = [source rangeOfString:@"("
                                  options:0
                                    range:NSMakeRange(start, source.length - start)];
    if (paren.location == NSNotFound)
        return @"unknown";
    NSString *name = [[source substringWithRange:NSMakeRange(start, paren.location - start)]
        stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    return name.length != 0 ? name : @"unknown";
}

int main(void) {
    @autoreleasepool {
        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        if (device == nil) {
            fprintf(stderr, "FAIL: no Metal device\n");
            return 1;
        }
        NSArray<NSString *> *kernels = corpusKernels();
        NSUInteger compiled = 0;
        NSUInteger failed = 0;
        for (NSString *kernel in kernels) {
            NSString *name = kernelName(kernel);
            NSString *source = [kCorpusHeader stringByAppendingString:kernel];
            NSError *error = nil;
            id<MTLLibrary> library = [device newLibraryWithSource:source options:nil error:&error];
            if (library == nil) {
                printf("KERNEL_FAIL %s compile: %s\n", [name UTF8String],
                       error != nil ? [[error localizedDescription] UTF8String] : "(nil)");
                failed++;
                continue;
            }
            if (![[library functionNames] containsObject:name]) {
                printf("KERNEL_FAIL %s missing_entry_point\n", [name UTF8String]);
                failed++;
                continue;
            }
            id<MTLFunction> function = [library newFunctionWithName:name];
            NSError *psoError = nil;
            id<MTLComputePipelineState> pipeline =
                [device newComputePipelineStateWithFunction:function error:&psoError];
            if (pipeline == nil) {
                printf("KERNEL_FAIL %s pipeline: %s\n", [name UTF8String],
                       psoError != nil ? [[psoError localizedDescription] UTF8String] : "(nil)");
                failed++;
                continue;
            }
            printf("KERNEL %s\n", [name UTF8String]);
            compiled++;
        }
        printf("AIR_OPS functions=%lu pipelines=%lu fails=%lu\n", (unsigned long)kernels.count,
               (unsigned long)compiled, (unsigned long)failed);
        if (failed != 0 || kernels.count == 0)
            return 3;
    }
    return 0;
}
