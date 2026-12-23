/* SPDX-License-Identifier: MPL-2.0 */
#ifndef COREML_MLFEATURETYPE_H
#define COREML_MLFEATURETYPE_H

#import <Foundation/Foundation.h>

typedef NS_ENUM(NSInteger, MLFeatureType) {
    MLFeatureTypeInvalid = 0,
    MLFeatureTypeInt64 = 1,
    MLFeatureTypeDouble = 2,
    MLFeatureTypeString = 3,
    MLFeatureTypeImage = 4,
    MLFeatureTypeMultiArray = 5,
    MLFeatureTypeDictionary = 6,
    MLFeatureTypeSequence = 7,
    MLFeatureTypeState = 8,
};

#endif /* COREML_MLFEATURETYPE_H */
