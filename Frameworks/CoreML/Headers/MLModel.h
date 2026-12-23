/* SPDX-License-Identifier: MPL-2.0 */
#ifndef COREML_MLMODEL_H
#define COREML_MLMODEL_H

#import <Foundation/Foundation.h>
#import "MLFeatureProvider.h"
#import "MLModelConfiguration.h"
#import "MLPredictionOptions.h"

NS_ASSUME_NONNULL_BEGIN

@interface MLModel : NSObject

@property (readonly, nonatomic) MLModelConfiguration *configuration;

+ (nullable instancetype)modelWithContentsOfURL:(NSURL *)url
                                          error:(NSError **)error;

+ (nullable instancetype)modelWithContentsOfURL:(NSURL *)url
                                  configuration:(MLModelConfiguration *)configuration
                                          error:(NSError **)error;

+ (void)loadContentsOfURL:(NSURL *)url
            configuration:(MLModelConfiguration *)configuration
        completionHandler:(void (^)(MLModel * _Nullable model, NSError * _Nullable error))handler;

+ (nullable NSURL *)compileModelAtURL:(NSURL *)modelURL
                                error:(NSError **)error;

+ (void)compileModelAtURL:(NSURL *)modelURL
        completionHandler:(void (^)(NSURL * _Nullable compiledModelURL,
                                    NSError * _Nullable error))handler;

- (nullable id<MLFeatureProvider>)predictionFromFeatures:(id<MLFeatureProvider>)input
                                                   error:(NSError **)error;

- (nullable id<MLFeatureProvider>)predictionFromFeatures:(id<MLFeatureProvider>)input
                                                 options:(MLPredictionOptions *)options
                                                   error:(NSError **)error;

@end

NS_ASSUME_NONNULL_END

#endif /* COREML_MLMODEL_H */
