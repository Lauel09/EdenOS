/* SPDX-License-Identifier: MPL-2.0 */
#ifndef COREML_MLMODELCONFIGURATION_H
#define COREML_MLMODELCONFIGURATION_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, MLComputeUnits) {
    MLComputeUnitsCPUOnly = 0,
    MLComputeUnitsCPUAndGPU = 1,
    MLComputeUnitsAll = 2,
    MLComputeUnitsCPUAndNeuralEngine = 3,
};

@interface MLModelConfiguration : NSObject <NSCopying, NSSecureCoding>

@property (readwrite, copy, nullable) NSString *modelDisplayName;
@property (readwrite) MLComputeUnits computeUnits;
@property (readwrite) BOOL allowLowPrecisionAccumulationOnGPU;
@property (readwrite, nonatomic, nullable) NSDictionary *parameters;

@end

NS_ASSUME_NONNULL_END

#endif /* COREML_MLMODELCONFIGURATION_H */
