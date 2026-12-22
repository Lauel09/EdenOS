/* SPDX-License-Identifier: MPL-2.0 */
/*
 * metal_compat_test.m - Differential host-vs-EdenOS parity probe for
 *                       APP-FF-METAL (16 Metal.framework symbols).
 *
 * Strictly macOS-clean; compiles identically against stock Apple MacOSX.sdk
 * and EdenOS Metal.framework.
 */

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <dispatch/dispatch.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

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

int main(void) {
    @autoreleasepool {
        /* 1. String constants (4) */
        check_str("const.counter_set_timestamp", MTLCommonCounterSetTimestamp, @"timestamp");
        check_str("const.counter_timestamp", MTLCommonCounterTimestamp, @"GPUTimestamp");
        check_str("const.device_removal_requested", MTLDeviceRemovalRequestedNotification,
                  @"MTLDeviceRemovalRequested");
        check_str("const.device_was_removed", MTLDeviceWasRemovedNotification,
                  @"MTLDeviceWasRemoved");

        /* 2. MTLCopyAllDevicesWithObserver + MTLRemoveDeviceObserver */
        id<NSObject> observer = nil;
        NSArray<id<MTLDevice>> *obsDevs = MTLCopyAllDevicesWithObserver(
            &observer, ^(id<MTLDevice> d, MTLDeviceNotificationName n) {
                (void)d;
                (void)n;
            });
        check_int("fn.copy_all_devices_with_observer.array_nonnil", obsDevs != nil, 1);
        check_int("fn.copy_all_devices_with_observer.observer_nonnil", observer != nil, 1);
        if (observer) {
            MTLRemoveDeviceObserver(observer);
        }

        /* 3. MTLStencilDescriptor & MTLDepthStencilDescriptor wiring */
        MTLStencilDescriptor *sd = [[MTLStencilDescriptor alloc] init];
        check_int("stencil.default.compare", (long long)sd.stencilCompareFunction,
                  MTLCompareFunctionAlways);
        check_int("stencil.default.fail", (long long)sd.stencilFailureOperation,
                  MTLStencilOperationKeep);
        check_int("stencil.default.depth_fail", (long long)sd.depthFailureOperation,
                  MTLStencilOperationKeep);
        check_int("stencil.default.pass", (long long)sd.depthStencilPassOperation,
                  MTLStencilOperationKeep);
        check_int("stencil.default.read_mask", (long long)sd.readMask, 0xFFFFFFFFLL);
        check_int("stencil.default.write_mask", (long long)sd.writeMask, 0xFFFFFFFFLL);

        sd.stencilCompareFunction = MTLCompareFunctionEqual;
        sd.stencilFailureOperation = MTLStencilOperationReplace;
        sd.readMask = 0x0F;
        MTLStencilDescriptor *sdCopy = [sd copy];
        check_int("stencil.copy.equal", [sd isEqual:sdCopy], 1);
        check_int("stencil.copy.hash_eq", [sd hash] == [sdCopy hash], 1);
        sdCopy.writeMask = 0xAA;
        check_int("stencil.mod.not_equal", [sd isEqual:sdCopy], 0);

        MTLDepthStencilDescriptor *dsd = [[MTLDepthStencilDescriptor alloc] init];
        check_int("depth_stencil.front_nonnil", dsd.frontFaceStencil != nil, 1);
        check_int("depth_stencil.back_nonnil", dsd.backFaceStencil != nil, 1);
        check_int("depth_stencil.front_ne_back", dsd.frontFaceStencil != dsd.backFaceStencil, 1);
        dsd.frontFaceStencil = sd;
        check_int("depth_stencil.front_copied_eq", [dsd.frontFaceStencil isEqual:sd], 1);
        dsd.frontFaceStencil = nil; /* null_resettable */
        check_int("depth_stencil.front_reset_nonnil", dsd.frontFaceStencil != nil, 1);
        check_int("depth_stencil.front_reset_mask", (long long)dsd.frontFaceStencil.readMask,
                  0xFFFFFFFFLL);

        /* 4. MTLCaptureDescriptor & MTLCaptureManager */
        MTLCaptureDescriptor *capDesc = [[MTLCaptureDescriptor alloc] init];
        check_int("capture_desc.default.obj_nil", capDesc.captureObject == nil, 1);
        check_int("capture_desc.default.dest", (long long)capDesc.destination,
                  MTLCaptureDestinationDeveloperTools);
        check_int("capture_desc.default.url_nil", capDesc.outputURL == nil, 1);
        capDesc.destination = MTLCaptureDestinationGPUTraceDocument;
        capDesc.outputURL = [NSURL fileURLWithPath:@"/tmp/capture.gputrace"];
        MTLCaptureDescriptor *capCopy = [capDesc copy];
        check_int("capture_desc.copy.equal", [capDesc isEqual:capCopy], 1);
        check_int("capture_desc.copy.hash_eq", [capDesc hash] == [capCopy hash], 1);
        capCopy.destination = MTLCaptureDestinationDeveloperTools;
        check_int("capture_desc.mod.not_equal", [capDesc isEqual:capCopy], 0);

        MTLCaptureManager *capMgr = [MTLCaptureManager sharedCaptureManager];
        check_int("capture_mgr.shared_nonnil", capMgr != nil, 1);
        check_int("capture_mgr.singleton", capMgr == [MTLCaptureManager sharedCaptureManager], 1);
        check_int("capture_mgr.is_capturing", capMgr.isCapturing, 0);
        check_int("capture_mgr.supports_dev",
                  [capMgr supportsDestination:MTLCaptureDestinationDeveloperTools], 0);
        check_int("capture_mgr.supports_doc",
                  [capMgr supportsDestination:MTLCaptureDestinationGPUTraceDocument], 0);
        NSError *capErr = nil;
        BOOL capStarted = [capMgr startCaptureWithDescriptor:capDesc error:&capErr];
        check_int("capture_mgr.start_unsupported", capStarted, 0);
        check_int("capture_mgr.start_err_nonnil", capErr != nil, 1);

        /* 5. MTLFunctionConstantValues */
        MTLFunctionConstantValues *fcv = [[MTLFunctionConstantValues alloc] init];
        check_int("func_const.nonnil", fcv != nil, 1);
        uint32_t c0 = 42;
        float arr[2] = {1.5f, 2.5f};
        BOOL flag = YES;
        [fcv setConstantValue:&c0 type:MTLDataTypeUInt atIndex:0];
        [fcv setConstantValues:arr type:MTLDataTypeFloat withRange:NSMakeRange(1, 2)];
        [fcv setConstantValue:&flag type:MTLDataTypeBool withName:@"use_fast_path"];
        MTLFunctionConstantValues *fcvCopy = [fcv copy];
        check_int("func_const.copy.equal", [fcv isEqual:fcvCopy], 1);
        check_int("func_const.copy.hash_eq", [fcv hash] == [fcvCopy hash], 1);
        uint32_t c1 = 99;
        [fcvCopy setConstantValue:&c1 type:MTLDataTypeUInt atIndex:0];
        check_int("func_const.mod.not_equal", [fcv isEqual:fcvCopy], 0);
        [fcv reset];
        [fcvCopy reset];
        check_int("func_const.reset.equal", [fcv isEqual:fcvCopy], 1);

        /* 6. MTLSharedEventListener */
        Class selCls = [MTLSharedEventListener class];
        check_int("shared_event_listener.class_nonnil", selCls != Nil, 1);
        check_int("shared_event_listener.responds_init_q",
                  [selCls instancesRespondToSelector:@selector(initWithDispatchQueue:)], 1);
        dispatch_queue_t q = dispatch_queue_create("org.edenos.metal.test", DISPATCH_QUEUE_SERIAL);
        MTLSharedEventListener *selQ = [[MTLSharedEventListener alloc] initWithDispatchQueue:q];

        /* 7. MTLArgumentDescriptor */
        MTLArgumentDescriptor *argDesc = [MTLArgumentDescriptor argumentDescriptor];
        check_int("arg_desc.default.data_type", (long long)argDesc.dataType, MTLDataTypeNone);
        check_int("arg_desc.default.index", (long long)argDesc.index, 0);
        check_int("arg_desc.default.array_len", (long long)argDesc.arrayLength, 0);
        check_int("arg_desc.default.access", (long long)argDesc.access, MTLBindingAccessReadOnly);
        check_int("arg_desc.default.tex_type", (long long)argDesc.textureType, MTLTextureType2D);
        check_int("arg_desc.default.const_align", (long long)argDesc.constantBlockAlignment, 0);
        argDesc.dataType = MTLDataTypePointer;
        argDesc.index = 2;
        argDesc.access = MTLBindingAccessReadWrite;
        MTLArgumentDescriptor *argCopy = [argDesc copy];
        check_int("arg_desc.copy.equal", [argDesc isEqual:argCopy], 1);
        check_int("arg_desc.copy.hash_eq", [argDesc hash] == [argCopy hash], 1);
        argCopy.index = 5;
        check_int("arg_desc.mod.not_equal", [argDesc isEqual:argCopy], 0);

        /* 8. MTLBlitPassDescriptor */
        MTLBlitPassDescriptor *blitPass = [MTLBlitPassDescriptor blitPassDescriptor];
        check_int("blit_pass.nonnil", blitPass != nil, 1);
        check_int("blit_pass.sba_nonnil", blitPass.sampleBufferAttachments != nil, 1);
        check_int("blit_pass.sba0.start_dont_sample",
                  blitPass.sampleBufferAttachments[0].startOfEncoderSampleIndex ==
                      MTLCounterDontSample,
                  1);
        check_int(
            "blit_pass.sba0.end_dont_sample",
            blitPass.sampleBufferAttachments[0].endOfEncoderSampleIndex == MTLCounterDontSample, 1);
        MTLBlitPassDescriptor *blitCopy = [blitPass copy];
        check_int("blit_pass.copy.equal", [blitPass isEqual:blitCopy], 1);
        check_int("blit_pass.copy.hash_eq", [blitPass hash] == [blitCopy hash], 1);
        blitCopy.sampleBufferAttachments[0].startOfEncoderSampleIndex = 1;
        check_int("blit_pass.mod.not_equal", [blitPass isEqual:blitCopy], 0);

        /* 9. MTLComputePassDescriptor */
        MTLComputePassDescriptor *compPass = [MTLComputePassDescriptor computePassDescriptor];
        check_int("comp_pass.nonnil", compPass != nil, 1);
        check_int("comp_pass.default.dispatch_type", (long long)compPass.dispatchType,
                  MTLDispatchTypeSerial);
        check_int("comp_pass.sba_nonnil", compPass.sampleBufferAttachments != nil, 1);
        check_int("comp_pass.sba0.start_dont_sample",
                  compPass.sampleBufferAttachments[0].startOfEncoderSampleIndex ==
                      MTLCounterDontSample,
                  1);
        MTLComputePassDescriptor *compPassCopy = [compPass copy];
        check_int("comp_pass.copy.equal", [compPass isEqual:compPassCopy], 1);
        check_int("comp_pass.copy.hash_eq", [compPass hash] == [compPassCopy hash], 1);
        compPassCopy.dispatchType = MTLDispatchTypeConcurrent;
        check_int("comp_pass.mod.not_equal", [compPass isEqual:compPassCopy], 0);

        /* 10. MTLComputePipelineDescriptor */
        MTLComputePipelineDescriptor *cpd = [[MTLComputePipelineDescriptor alloc] init];
        check_int("comp_pipe.default.label_nil", cpd.label == nil, 1);
        check_int("comp_pipe.default.fn_nil", cpd.computeFunction == nil, 1);
        check_int("comp_pipe.default.tgs_mult", cpd.threadGroupSizeIsMultipleOfThreadExecutionWidth,
                  0);
        check_int("comp_pipe.default.max_threads", (long long)cpd.maxTotalThreadsPerThreadgroup, 0);
        cpd.label = @"eden.compute.test";
        cpd.threadGroupSizeIsMultipleOfThreadExecutionWidth = YES;
        cpd.maxTotalThreadsPerThreadgroup = 256;
        MTLComputePipelineDescriptor *cpdCopy = [cpd copy];
        check_int("comp_pipe.copy.equal", [cpd isEqual:cpdCopy], 1);
        check_int("comp_pipe.copy.hash_eq", [cpd hash] == [cpdCopy hash], 1);
        cpdCopy.label = @"other";
        check_int("comp_pipe.mod.not_equal", [cpd isEqual:cpdCopy], 0);
        [cpd reset];
        check_int("comp_pipe.reset.label_nil", cpd.label == nil, 1);
        check_int("comp_pipe.reset.fn_nil", cpd.computeFunction == nil, 1);

        /* 11. MTLCounterSampleBufferDescriptor */
        MTLCounterSampleBufferDescriptor *csbd = [[MTLCounterSampleBufferDescriptor alloc] init];
        check_int("csb_desc.default.counter_set_nil", csbd.counterSet == nil, 1);
        check_int("csb_desc.default.label_nil", csbd.label == nil, 1);
        check_int("csb_desc.default.storage_mode", (long long)csbd.storageMode,
                  MTLStorageModeShared);
        check_int("csb_desc.default.sample_count", (long long)csbd.sampleCount, 0);
        csbd.label = @"ts-samples";
        csbd.sampleCount = 4;
        MTLCounterSampleBufferDescriptor *csbdCopy = [csbd copy];
        check_int("csb_desc.copy.equal", [csbd isEqual:csbdCopy], 1);
        check_int("csb_desc.copy.hash_eq", [csbd hash] == [csbdCopy hash], 1);
        csbdCopy.sampleCount = 8;
        check_int("csb_desc.mod.not_equal", [csbd isEqual:csbdCopy], 0);

        /* 12. MTLIndirectCommandBufferDescriptor */
        MTLIndirectCommandBufferDescriptor *icbd =
            [[MTLIndirectCommandBufferDescriptor alloc] init];
        check_int("icb_desc.default.types", (long long)icbd.commandTypes, 0);
        check_int("icb_desc.default.inherit_pipe", icbd.inheritPipelineState, 0);
        check_int("icb_desc.default.inherit_bufs", icbd.inheritBuffers, 0);
        check_int("icb_desc.default.max_v", (long long)icbd.maxVertexBufferBindCount, 0);
        check_int("icb_desc.default.max_f", (long long)icbd.maxFragmentBufferBindCount, 0);
        check_int("icb_desc.default.max_k", (long long)icbd.maxKernelBufferBindCount, 0);
        icbd.commandTypes = MTLIndirectCommandTypeDraw | MTLIndirectCommandTypeDrawIndexed;
        icbd.inheritBuffers = YES;
        icbd.maxVertexBufferBindCount = 4;
        MTLIndirectCommandBufferDescriptor *icbdCopy = [icbd copy];
        check_int("icb_desc.copy.equal", [icbd isEqual:icbdCopy], 1);
        check_int("icb_desc.copy.hash_eq", [icbd hash] == [icbdCopy hash], 1);
        icbdCopy.maxVertexBufferBindCount = 8;
        check_int("icb_desc.mod.not_equal", [icbd isEqual:icbdCopy], 0);

        /* 13. Runtime device wiring verification (runs whenever a Metal device is present) */
        id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
        if (dev) {
            id<MTLArgumentEncoder> argEnc = [dev newArgumentEncoderWithArguments:@[ argDesc ]];
            if (!argEnc || argEnc.encodedLength == 0) {
                fprintf(stderr, "FAIL runtime.arg_encoder\n");
                g_fails++;
            }

            id<MTLIndirectCommandBuffer> icb =
                [dev newIndirectCommandBufferWithDescriptor:icbd
                                            maxCommandCount:4
                                                    options:MTLResourceStorageModeShared];
            if (!icb || icb.size != 4) {
                fprintf(stderr, "FAIL runtime.indirect_cmd_buf\n");
                g_fails++;
            }

            id<MTLSharedEvent> ev = [dev newSharedEvent];
            if (!ev || !selQ) {
                fprintf(stderr, "FAIL runtime.shared_event ev=%d sel=%d\n", ev != nil, selQ != nil);
                g_fails++;
            } else {
                dispatch_semaphore_t sem = dispatch_semaphore_create(0);
                __block uint64_t notifiedVal = 0;
                [ev notifyListener:selQ
                           atValue:5
                             block:^(id<MTLSharedEvent> e, uint64_t val) {
                                 (void)e;
                                 notifiedVal = val;
                                 dispatch_semaphore_signal(sem);
                             }];
                ev.signaledValue = 5;
                long waitRc = dispatch_semaphore_wait(
                    sem, dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC));
                if (waitRc != 0 || notifiedVal != 5) {
                    fprintf(stderr, "FAIL runtime.shared_event_notify rc=%ld val=%llu\n", waitRc,
                            (unsigned long long)notifiedVal);
                    g_fails++;
                }
            }

            id<MTLCommandQueue> cq = [dev newCommandQueue];
            id<MTLCommandBuffer> cb = cq ? [cq commandBuffer] : nil;
            if (cb) {
                id<MTLBlitCommandEncoder> be = [cb blitCommandEncoderWithDescriptor:blitPass];
                if (!be) {
                    fprintf(stderr, "FAIL runtime.blit_pass_encoder\n");
                    g_fails++;
                } else {
                    [be endEncoding];
                }
                id<MTLComputeCommandEncoder> ce = [cb computeCommandEncoderWithDescriptor:compPass];
                if (!ce) {
                    fprintf(stderr, "FAIL runtime.compute_pass_encoder\n");
                    g_fails++;
                } else {
                    [ce endEncoding];
                }
                [cb commit];
                [cb waitUntilCompleted];
            }
        }

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-FF-METAL-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
