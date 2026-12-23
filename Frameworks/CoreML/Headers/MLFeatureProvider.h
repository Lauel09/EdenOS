/* SPDX-License-Identifier: MPL-2.0 */
#ifndef COREML_MLFEATUREPROVIDER_H
#define COREML_MLFEATUREPROVIDER_H

#import <Foundation/Foundation.h>
#import "MLFeatureValue.h"

NS_ASSUME_NONNULL_BEGIN

@protocol MLFeatureProvider

@property (readonly, nonatomic) NSSet *featureNames;
- (nullable MLFeatureValue *)featureValueForName:(NSString *)featureName;

@end

NS_ASSUME_NONNULL_END

#endif /* COREML_MLFEATUREPROVIDER_H */
