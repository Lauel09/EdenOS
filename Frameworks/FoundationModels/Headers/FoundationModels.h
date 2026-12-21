/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * FoundationModels.h -- EdenOS Apple-compatible FoundationModels.framework
 * umbrella header (ObjC + C ABI, Swift-bridgeable).
 */
#ifndef EDEN_FOUNDATION_MODELS_H
#define EDEN_FOUNDATION_MODELS_H

#import <Foundation/Foundation.h>
#include <stdbool.h>
#include <stdint.h>

NS_ASSUME_NONNULL_BEGIN

FOUNDATION_EXPORT NSString * const FMErrorDomain;

typedef NS_ENUM(NSInteger, FMErrorCode) {
    FMErrorNotEnabled         = 1001,
    FMErrorModelNotReady      = 1002,
    FMErrorInsufficientMemory = 1003,
    FMErrorInvalidSchema      = 1004,
    FMErrorInferenceFailed    = 1005,
    FMErrorDaemonUnavailable  = 1006,
    FMErrorToolFailed         = 1007,
};

typedef NS_ENUM(NSInteger, FMModelAvailability) {
    FMModelAvailabilityUnavailable = 0,
    FMModelAvailabilityAvailable   = 1,
};

typedef NS_ENUM(NSInteger, FMModelUnavailabilityReason) {
    FMModelUnavailabilityReasonNone                         = 0,
    FMModelUnavailabilityReasonAppleIntelligenceNotEnabled  = 1,
    FMModelUnavailabilityReasonModelNotReady                = 2,
    FMModelUnavailabilityReasonDeviceNotEligible            = 3,
};

@interface FMDynamicGenerationSchema : NSObject

@property (nonatomic, readonly, copy) NSString *schemaType;

+ (instancetype)stringSchema;
+ (instancetype)integerSchema;
+ (instancetype)numberSchema;
+ (instancetype)booleanSchema;
+ (instancetype)nullSchema;
+ (instancetype)enumSchemaWithValues:(NSArray *)values;
+ (instancetype)arraySchemaWithItems:(FMDynamicGenerationSchema *)itemSchema;
+ (instancetype)objectSchemaWithProperties:(NSDictionary *)properties
                                  required:(nullable NSArray *)required;
+ (instancetype)objectSchemaWithOrderedKeys:(NSArray *)keys
                                 properties:(NSDictionary *)properties
                                   required:(nullable NSArray *)required;

- (NSString *)toJSONSchemaString;

@end

@protocol FMTool <NSObject>

@property (nonatomic, readonly, copy) NSString *name;
@property (nonatomic, readonly, copy) NSString *toolDescription;
@property (nonatomic, readonly, nullable) FMDynamicGenerationSchema *parametersSchema;

- (nullable NSString *)callWithArguments:(NSDictionary *)arguments
                                   error:(NSError * _Nullable * _Nullable)error;

@end

typedef NSString * _Nullable (^FMToolCallBlock)(NSDictionary *arguments,
                                                NSError * _Nullable * _Nullable error);

@interface FMBlockTool : NSObject <FMTool>

- (instancetype)initWithName:(NSString *)name
                 description:(NSString *)toolDescription
            parametersSchema:(nullable FMDynamicGenerationSchema *)parametersSchema
                     handler:(FMToolCallBlock)handler;

@end

@interface FMGenerationOptions : NSObject

@property (nonatomic, assign) NSInteger maxTokens;
@property (nonatomic, assign) double temperature;
@property (nonatomic, assign) NSUInteger contextLength;
@property (nonatomic, assign) uint64_t memoryBudgetOverrideBytes;

+ (instancetype)defaultOptions;

@end

@interface FMTranscriptEntry : NSObject

@property (nonatomic, readonly, copy) NSString *role;
@property (nonatomic, readonly, copy) NSString *content;

- (instancetype)initWithRole:(NSString *)role content:(NSString *)content;

@end

@interface FMSystemLanguageModel : NSObject

@property (nonatomic, readonly, copy, nullable) NSString *modelName;
@property (nonatomic, readonly) FMModelAvailability availability;
@property (nonatomic, readonly) FMModelUnavailabilityReason availabilityReason;
@property (nonatomic, readonly, getter=isAvailable) BOOL available;

+ (instancetype)defaultModel;
+ (instancetype)modelWithName:(NSString *)modelName;
- (BOOL)supportsLocale:(NSLocale *)locale;

@end

typedef void (^FMTokenStreamBlock)(NSString *token, NSInteger index);

@interface FMLanguageModelSession : NSObject

@property (nonatomic, readonly) FMSystemLanguageModel *model;
@property (nonatomic, readonly, copy, nullable) NSString *instructions;
@property (nonatomic, readonly, copy) NSArray *tools;
@property (nonatomic, readonly, copy) NSArray *transcript;

- (instancetype)init;
- (instancetype)initWithModel:(nullable FMSystemLanguageModel *)model
                 instructions:(nullable NSString *)instructions
                        tools:(nullable NSArray *)tools;

- (nullable NSString *)respondToPrompt:(NSString *)prompt
                               options:(nullable FMGenerationOptions *)options
                                 error:(NSError * _Nullable * _Nullable)error;

- (nullable NSString *)streamResponseToPrompt:(NSString *)prompt
                                      options:(nullable FMGenerationOptions *)options
                                      onToken:(nullable FMTokenStreamBlock)onToken
                                        error:(NSError * _Nullable * _Nullable)error;

- (nullable NSString *)respondToPrompt:(NSString *)prompt
                            jsonSchema:(NSString *)jsonSchema
                               options:(nullable FMGenerationOptions *)options
                                 error:(NSError * _Nullable * _Nullable)error;

- (nullable NSString *)respondToPrompt:(NSString *)prompt
                                schema:(FMDynamicGenerationSchema *)schema
                               options:(nullable FMGenerationOptions *)options
                                 error:(NSError * _Nullable * _Nullable)error;

@end

/* C ABI for Swift / C callers */
#ifdef __cplusplus
extern "C" {
#endif

FOUNDATION_EXPORT bool FMIsAvailable(void);
FOUNDATION_EXPORT int32_t FMGetAvailabilityReason(void);
FOUNDATION_EXPORT int32_t FMGenerateSimple(const char * _Nullable model_name,
                                           const char *prompt,
                                           const char * _Nullable json_schema,
                                           int32_t max_tokens,
                                           char * _Nullable * _Nonnull out_text);

#ifdef __cplusplus
}
#endif

NS_ASSUME_NONNULL_END

#endif /* EDEN_FOUNDATION_MODELS_H */
