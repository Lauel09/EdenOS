/* SPDX-License-Identifier: MPL-2.0 */
#ifndef COREML_MLPREDICTIONOPTIONS_H
#define COREML_MLPREDICTIONOPTIONS_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@interface MLPredictionOptions : NSObject

@property (readwrite, nonatomic) BOOL usesCPUOnly;
@property (readwrite, copy, nonatomic) NSDictionary *outputBackings;

@end

NS_ASSUME_NONNULL_END

#endif /* COREML_MLPREDICTIONOPTIONS_H */
