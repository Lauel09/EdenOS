/* SPDX-License-Identifier: MPL-2.0 */
/* Differential parity probe for APP-VSCODIUM-COREML-1 (CoreML.framework). */

#import <CoreML/CoreML.h>
#import <Foundation/Foundation.h>
#include <dispatch/dispatch.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    } else {
        printf("CHECK %s: PASS\n", name);
    }
}

int main(void) {
    @autoreleasepool {
        /* 1. Exported error domain & enum ABI values */
        check("const_error_domain", [MLModelErrorDomain isEqualToString:@"com.apple.CoreML"]);
        check("enum_feature_type", MLFeatureTypeInvalid == 0 && MLFeatureTypeInt64 == 1 &&
                                       MLFeatureTypeDouble == 2 && MLFeatureTypeString == 3 &&
                                       MLFeatureTypeImage == 4 && MLFeatureTypeMultiArray == 5 &&
                                       MLFeatureTypeDictionary == 6 && MLFeatureTypeSequence == 7);
        check("enum_multiarray_dtype", MLMultiArrayDataTypeDouble == (0x10000 | 64) &&
                                           MLMultiArrayDataTypeFloat64 == (0x10000 | 64) &&
                                           MLMultiArrayDataTypeFloat32 == (0x10000 | 32) &&
                                           MLMultiArrayDataTypeFloat16 == (0x10000 | 16) &&
                                           MLMultiArrayDataTypeInt32 == (0x20000 | 32));
        check("enum_compute_units", MLComputeUnitsCPUOnly == 0 && MLComputeUnitsCPUAndGPU == 1 &&
                                        MLComputeUnitsAll == 2 &&
                                        MLComputeUnitsCPUAndNeuralEngine == 3);
        check("enum_model_error", MLModelErrorGeneric == 0 && MLModelErrorFeatureType == 1 &&
                                      MLModelErrorIO == 3 && MLModelErrorCustomLayer == 4 &&
                                      MLModelErrorCustomModel == 5 && MLModelErrorUpdate == 6 &&
                                      MLModelErrorParameters == 7);

        /* 2. MLMultiArray creation, row-major strides, Float32/Float64/Int32/Float16 */
        NSError *err = nil;
        MLMultiArray *f32 = [[MLMultiArray alloc] initWithShape:@[ @2, @3, @4 ]
                                                       dataType:MLMultiArrayDataTypeFloat32
                                                          error:&err];
        check("ma_f32_init", f32 != nil && err == nil && f32.count == 24 &&
                                 f32.dataPointer != NULL &&
                                 f32.dataType == MLMultiArrayDataTypeFloat32 &&
                                 [f32.shape isEqualToArray:@[ @2, @3, @4 ]] &&
                                 [f32.strides isEqualToArray:@[ @12, @4, @1 ]]);

        f32[@[ @1, @2, @3 ]] = @3.5f;
        f32[0] = @(-1.25f);
        check("ma_f32_subscripts", fabsf(f32[23].floatValue - 3.5f) < 1e-6f &&
                                       fabsf(f32[@[ @0, @0, @0 ]].floatValue - (-1.25f)) < 1e-6f);

        err = nil;
        MLMultiArray *i32 = [[MLMultiArray alloc] initWithShape:@[ @2, @2 ]
                                                       dataType:MLMultiArrayDataTypeInt32
                                                          error:&err];
        i32[@[ @0, @1 ]] = @42;
        i32[2] = @(-99);
        check("ma_i32_subscripts", i32 != nil && err == nil && i32[1].intValue == 42 &&
                                       i32[@[ @1, @0 ]].intValue == -99);

        err = nil;
        MLMultiArray *f64 = [[MLMultiArray alloc] initWithShape:@[ @3 ]
                                                       dataType:MLMultiArrayDataTypeDouble
                                                          error:&err];
        f64[1] = @3.14159265358979;
        check("ma_f64_subscripts", f64 != nil && err == nil &&
                                       fabs(f64[@[ @1 ]].doubleValue - 3.14159265358979) < 1e-12);

        err = nil;
        MLMultiArray *f16 = [[MLMultiArray alloc] initWithShape:@[ @4 ]
                                                       dataType:MLMultiArrayDataTypeFloat16
                                                          error:&err];
        f16[0] = @1.5;
        f16[1] = @(-2.25);
        f16[2] = @0.0;
        f16[3] = @65504.0;
        check("ma_f16_subscripts",
              f16 != nil && err == nil && fabs(f16[0].doubleValue - 1.5) < 1e-3 &&
                  fabs(f16[1].doubleValue - (-2.25)) < 1e-3 && f16[2].doubleValue == 0.0 &&
                  fabs(f16[3].doubleValue - 65504.0) < 1.0);

        /* External dataPointer + custom strides + deallocator */
        __block int deallocCalled = 0;
        int32_t *extBuf = (int32_t *)calloc(8, sizeof(int32_t));
        extBuf[0] = 10;
        extBuf[4] = 20;
        extBuf[5] = 30;
        @autoreleasepool {
            err = nil;
            MLMultiArray *ext = [[MLMultiArray alloc] initWithDataPointer:extBuf
                                                                    shape:@[ @2, @2 ]
                                                                 dataType:MLMultiArrayDataTypeInt32
                                                                  strides:@[ @4, @1 ]
                                                              deallocator:^(void *bytes) {
                                                                  deallocCalled++;
                                                                  free(bytes);
                                                              }
                                                                    error:&err];
            check("ma_ext_init_read", ext != nil && err == nil && ext.dataPointer == extBuf &&
                                          ext[@[ @0, @0 ]].intValue == 10 &&
                                          ext[@[ @1, @0 ]].intValue == 20 &&
                                          ext[@[ @1, @1 ]].intValue == 30 && ext[3].intValue == 30);
            ext[@[ @0, @1 ]] = @77;
            check("ma_ext_write_through", extBuf[1] == 77);
        }
        check("ma_ext_deallocator_called", deallocCalled == 1);

        /* Invalid shape and mismatched strides error handling */
        err = nil;
        MLMultiArray *badShape = [[MLMultiArray alloc] initWithShape:@[ @(-1) ]
                                                            dataType:MLMultiArrayDataTypeFloat32
                                                               error:&err];
        check("ma_bad_shape_error",
              badShape == nil && err != nil && [err.domain isEqualToString:MLModelErrorDomain]);

        err = nil;
        float tmpBuf[4] = {0};
        MLMultiArray *badStrides =
            [[MLMultiArray alloc] initWithDataPointer:tmpBuf
                                                shape:@[ @2, @2 ]
                                             dataType:MLMultiArrayDataTypeFloat32
                                              strides:@[ @1 ]
                                          deallocator:nil
                                                error:&err];
        check("ma_bad_strides_error",
              badStrides == nil && err != nil && [err.domain isEqualToString:MLModelErrorDomain]);

        err = nil;
        MLMultiArray *zeroDim = [[MLMultiArray alloc] initWithShape:@[ @2, @0, @3 ]
                                                           dataType:MLMultiArrayDataTypeFloat32
                                                              error:&err];
        check("ma_zero_dim_strides", zeroDim != nil && err == nil && zeroDim.count == 0 &&
                                         [zeroDim.strides isEqualToArray:@[ @0, @3, @1 ]]);

        /* 3. MLFeatureValue factory methods, accessors, and equality */
        MLFeatureValue *fvInt = [MLFeatureValue featureValueWithInt64:42];
        MLFeatureValue *fvDbl = [MLFeatureValue featureValueWithDouble:42.0];
        MLFeatureValue *fvDbl2 = [MLFeatureValue featureValueWithDouble:42.5];
        MLFeatureValue *fvStr = [MLFeatureValue featureValueWithString:@"eden"];
        MLFeatureValue *fvMA = [MLFeatureValue featureValueWithMultiArray:i32];

        check("fv_int64", fvInt.type == MLFeatureTypeInt64 && !fvInt.undefined &&
                              fvInt.int64Value == 42 && fvInt.doubleValue == 0.0 &&
                              fvInt.stringValue == nil && fvInt.multiArrayValue == nil);
        check("fv_double", fvDbl.type == MLFeatureTypeDouble && !fvDbl.undefined &&
                               fvDbl.doubleValue == 42.0 && fvDbl.int64Value == 0);
        check("fv_string", fvStr.type == MLFeatureTypeString && !fvStr.undefined &&
                               [fvStr.stringValue isEqualToString:@"eden"]);
        check("fv_multiarray", fvMA.type == MLFeatureTypeMultiArray && !fvMA.undefined &&
                                   fvMA.multiArrayValue == i32);

        err = nil;
        MLFeatureValue *fvDict = [MLFeatureValue featureValueWithDictionary:@{
            @"cat" : @0.9,
            @"dog" : @0.1
        }
                                                                      error:&err];
        check("fv_dictionary", fvDict != nil && err == nil &&
                                   fvDict.type == MLFeatureTypeDictionary && !fvDict.undefined &&
                                   [fvDict.dictionaryValue[@"cat"] doubleValue] == 0.9);

        err = nil;
        MLFeatureValue *fvBadDict = [MLFeatureValue featureValueWithDictionary:@{
            @[ @1 ] : @1.0
        }
                                                                         error:&err];
        check("fv_bad_dict_key", fvBadDict == nil && err != nil &&
                                     [err.domain isEqualToString:MLModelErrorDomain] &&
                                     err.code == MLModelErrorFeatureType);

        MLFeatureValue *fvUndef = [MLFeatureValue undefinedFeatureValueWithType:MLFeatureTypeInt64];
        MLFeatureValue *fvUndef2 =
            [MLFeatureValue undefinedFeatureValueWithType:MLFeatureTypeDouble];
        check("fv_undefined", fvUndef.type == MLFeatureTypeInt64 && fvUndef.undefined &&
                                  fvUndef.int64Value == 0 &&
                                  [fvUndef isEqualToFeatureValue:fvUndef2] &&
                                  ![fvInt isEqualToFeatureValue:fvUndef]);

        check("fv_equality_mixed_numeric",
              [fvInt isEqualToFeatureValue:fvDbl] && [fvDbl isEqualToFeatureValue:fvInt] &&
                  ![fvInt isEqualToFeatureValue:fvDbl2] && ![fvInt isEqualToFeatureValue:fvStr]);

        /* 4. MLModelConfiguration defaults, properties, NSCopying */
        MLModelConfiguration *cfg = [[MLModelConfiguration alloc] init];
        check("cfg_defaults", cfg != nil && cfg.computeUnits == MLComputeUnitsAll &&
                                  !cfg.allowLowPrecisionAccumulationOnGPU &&
                                  cfg.modelDisplayName == nil && cfg.parameters == nil);
        cfg.computeUnits = MLComputeUnitsCPUOnly;
        cfg.allowLowPrecisionAccumulationOnGPU = YES;
        cfg.modelDisplayName = @"test-model";
        MLModelConfiguration *cfgCopy = [cfg copy];
        check("cfg_copy", cfgCopy != nil && cfgCopy != cfg &&
                              cfgCopy.computeUnits == MLComputeUnitsCPUOnly &&
                              cfgCopy.allowLowPrecisionAccumulationOnGPU &&
                              [cfgCopy.modelDisplayName isEqualToString:@"test-model"] &&
                              [cfg isEqual:cfgCopy]);

        /* 5. MLPredictionOptions defaults and properties */
        MLPredictionOptions *opts = [[MLPredictionOptions alloc] init];
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        BOOL defaultCPU = opts.usesCPUOnly;
        opts.usesCPUOnly = YES;
        BOOL updatedCPU = opts.usesCPUOnly;
#pragma clang diagnostic pop
        check("opts_defaults_and_props", opts != nil && !defaultCPU && updatedCPU &&
                                             opts.outputBackings != nil &&
                                             opts.outputBackings.count == 0);
        opts.outputBackings = @{@"out" : i32};
        check("opts_output_backings", opts.outputBackings[@"out"] == i32);

        /* 6. MLModel sync/async missing path errors (zero crashes, zero network) */
        NSURL *missingCompiled = [NSURL fileURLWithPath:@"/nonexistent/eden_test.mlmodelc"];
        err = nil;
        MLModel *m1 = [MLModel modelWithContentsOfURL:missingCompiled error:&err];
        check("model_load_missing_error",
              m1 == nil && err != nil && [err.domain isEqualToString:MLModelErrorDomain]);

        err = nil;
        MLModel *m2 = [MLModel modelWithContentsOfURL:missingCompiled configuration:cfg error:&err];
        check("model_load_cfg_missing_error",
              m2 == nil && err != nil && [err.domain isEqualToString:MLModelErrorDomain]);

        NSURL *missingSrc = [NSURL fileURLWithPath:@"/nonexistent/eden_test.mlmodel"];
        err = nil;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        NSURL *compiled = [MLModel compileModelAtURL:missingSrc error:&err];
#pragma clang diagnostic pop
        check("model_compile_missing_error", compiled == nil && err != nil &&
                                                 [err.domain isEqualToString:MLModelErrorDomain] &&
                                                 err.code == MLModelErrorIO);

        dispatch_semaphore_t sem = dispatch_semaphore_create(0);
        __block BOOL asyncNil = NO;
        __block BOOL asyncDomainOk = NO;
        [MLModel loadContentsOfURL:missingCompiled
                     configuration:cfg
                 completionHandler:^(MLModel *model, NSError *loadErr) {
                     asyncNil = (model == nil);
                     asyncDomainOk =
                         (loadErr != nil && [loadErr.domain isEqualToString:MLModelErrorDomain]);
                     dispatch_semaphore_signal(sem);
                 }];
        long waited =
            dispatch_semaphore_wait(sem, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));
        check("model_async_load_missing_error", waited == 0 && asyncNil && asyncDomainOk);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("HB-APP-VSCODIUM-COREML-PROBE-DONE\n");
    }
    return g_fails == 0 ? 0 : 1;
}
