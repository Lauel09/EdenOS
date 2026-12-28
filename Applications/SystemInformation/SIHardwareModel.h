/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@interface SIFieldPair : NSObject
@property (nonatomic, copy, readonly) NSString *label;
@property (nonatomic, copy, readonly) NSString *value;
- (instancetype)initWithLabel:(NSString *)label value:(NSString *)value;
@end

@interface SIDetailSection : NSObject
@property (nonatomic, copy, nullable, readonly) NSString *heading;
@property (nonatomic, copy, readonly) NSArray<SIFieldPair *> *fields;
@property (nonatomic, copy, nullable, readonly) NSString *emptyMessage;
- (instancetype)initWithHeading:(nullable NSString *)heading
                         fields:(NSArray<SIFieldPair *> *)fields
                   emptyMessage:(nullable NSString *)emptyMessage;
@end

@interface SISidebarNode : NSObject
@property (nonatomic, copy, readonly) NSString *identifier;
@property (nonatomic, copy, readonly) NSString *title;
@property (nonatomic, assign, readonly) BOOL isGroup;
@property (nonatomic, copy, readonly) NSArray<SISidebarNode *> *children;
- (instancetype)initWithIdentifier:(NSString *)identifier
                             title:(NSString *)title
                           isGroup:(BOOL)isGroup
                          children:(NSArray<SISidebarNode *> *)children;
@end

@interface SIHardwareOverview : NSObject
@property (nonatomic, copy) NSString *modelName;
@property (nonatomic, copy) NSString *modelIdentifier;
@property (nonatomic, copy, nullable) NSString *modelNumber;
@property (nonatomic, copy, nullable) NSString *chipName;
@property (nonatomic, copy, nullable) NSString *processorName;
@property (nonatomic, copy, nullable) NSString *processorSpeed;
@property (nonatomic, assign) NSInteger numberOfProcessors;
@property (nonatomic, copy) NSString *totalNumberOfCores;
@property (nonatomic, copy, nullable) NSString *l2CacheText;
@property (nonatomic, copy, nullable) NSString *l2CacheLabel;
@property (nonatomic, copy, nullable) NSString *l3CacheText;
@property (nonatomic, copy, nullable) NSString *hyperThreadingStatus;
@property (nonatomic, copy) NSString *memoryText;
@property (nonatomic, copy, nullable) NSString *firmwareLabel;
@property (nonatomic, copy, nullable) NSString *firmwareVersion;
@property (nonatomic, copy, nullable) NSString *serialNumber;
@property (nonatomic, copy, nullable) NSString *hardwareUUID;
@property (nonatomic, copy) NSString *computerName;
@property (nonatomic, assign) BOOL isPortable;

- (NSArray<SIFieldPair *> *)orderedFieldPairs;
@end

@interface SIHardwareModel : NSObject
@property (nonatomic, copy, readonly) NSArray<SISidebarNode *> *rootGroups;
@property (nonatomic, strong, readonly) SIHardwareOverview *hardwareOverview;

- (void)refresh;
- (NSArray<SIDetailSection *> *)detailSectionsForNode:(SISidebarNode *)node;
- (nullable SISidebarNode *)nodeWithIdentifier:(NSString *)identifier;
- (NSString *)fullReportPlainText;

/* Pure formatting helpers exposed for unit & host-parity tests */
+ (NSString *)deriveModelNameFromIdentifier:(nullable NSString *)modelIdentifier
                                productName:(nullable NSString *)productName
                               architecture:(nullable NSString *)arch;
+ (BOOL)isPortableForModelIdentifier:(nullable NSString *)modelIdentifier
                           modelName:(nullable NSString *)modelName
                          hasBattery:(BOOL)hasBattery;
+ (NSString *)formatMemoryBytes:(uint64_t)bytes;
+ (NSString *)formatDecimalBytes:(uint64_t)bytes;
+ (NSString *)formatCacheBytes:(uint64_t)bytes;
+ (nullable NSString *)formatProcessorSpeedHz:(uint64_t)hz;
+ (NSString *)shortComputerNameFromHostname:(nullable NSString *)hostname;
+ (NSString *)computerNameWithDynamicStoreName:(nullable NSString *)dynamicName
                               preferencesName:(nullable NSString *)prefsName
                                      hostname:(nullable NSString *)hostname;
+ (BOOL)isDisplayPCIClassCode:(uint32_t)classCode;
@end

NS_ASSUME_NONNULL_END
