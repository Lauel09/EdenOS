/* SPDX-License-Identifier: MPL-2.0 */
/*
 * PKDistribution.h -- Distribution XML / PackageInfo parser (libxml2) &
 * sandboxed Distribution JS evaluator (JavaScriptCore.framework).
 */

#ifndef _PACKAGEKIT_PKDISTRIBUTION_H
#define _PACKAGEKIT_PKDISTRIBUTION_H

#import <Foundation/Foundation.h>

@class PKArchive;

NS_ASSUME_NONNULL_BEGIN

@interface PKPackageReference : NSObject
@property (nonatomic, copy) NSString *identifier;
@property (nonatomic, copy) NSString *version;
@property (nonatomic) uint64_t installKBytes;
@property (nonatomic, copy) NSString *auth;
@property (nonatomic, copy) NSString *onConclusion;
@property (nonatomic, copy) NSString *subpath;         /* e.g. "Comp1.pkg" or "" for component pkg */
@property (nonatomic, copy) NSString *installLocation; /* e.g. "/" or "/Applications" */
@property (nonatomic, copy, nullable) NSString *preinstallScript;
@property (nonatomic, copy, nullable) NSString *postinstallScript;
@end

@interface PKDistributionChoice : NSObject
@property (nonatomic, copy) NSString *identifier;
@property (nonatomic, copy) NSString *title;
@property (nonatomic, copy) NSString *choiceDescription;
@property (nonatomic, copy, nullable) NSString *startSelectedExpr;
@property (nonatomic, copy, nullable) NSString *startEnabledExpr;
@property (nonatomic, copy, nullable) NSString *startVisibleExpr;
@property (nonatomic, copy, nullable) NSString *selectedExpr;
@property (nonatomic, copy, nullable) NSString *enabledExpr;
@property (nonatomic, copy, nullable) NSString *visibleExpr;
@property (nonatomic, copy, nullable) NSString *customLocation;
@property (nonatomic) BOOL selected;
@property (nonatomic) BOOL enabled;
@property (nonatomic) BOOL visible;
@property (nonatomic, strong) NSMutableArray *pkgRefIDs;
@end

@interface PKDistribution : NSObject
@property (nonatomic, copy) NSString *title;
@property (nonatomic, copy, nullable) NSString *welcomeFile;
@property (nonatomic, copy, nullable) NSString *readmeFile;
@property (nonatomic, copy, nullable) NSString *licenseFile;
@property (nonatomic, copy, nullable) NSString *conclusionFile;
@property (nonatomic, copy) NSString *customizeOption;
@property (nonatomic, copy) NSString *hostArchitectures;
@property (nonatomic) BOOL rootVolumeOnly;
@property (nonatomic) BOOL enableAnywhere;
@property (nonatomic) BOOL enableCurrentUserHome;
@property (nonatomic) BOOL enableLocalSystem;
@property (nonatomic, copy, nullable) NSString *installationCheckScript;
@property (nonatomic, copy, nullable) NSString *volumeCheckScript;
@property (nonatomic, copy) NSString *inlineScripts;
@property (nonatomic, strong) NSMutableArray *choicesOutline;
@property (nonatomic, strong) NSMutableArray *choices;
@property (nonatomic, strong) NSMutableDictionary *choicesByID;
@property (nonatomic, strong) NSMutableDictionary *pkgRefsByID;
@property (nonatomic, strong) NSMutableArray *orderedPkgRefs;

+ (nullable instancetype)distributionFromArchive:(PKArchive *)archive
                                           error:(NSError * _Nullable * _Nullable)error;
@end

@interface PKDistributionController : NSObject
@property (nonatomic, readonly, strong) PKDistribution *distribution;
@property (nonatomic, readonly, copy) NSString *targetVolume;
@property (nonatomic, readonly, copy, nullable) NSString *resultType;
@property (nonatomic, readonly, copy, nullable) NSString *resultTitle;
@property (nonatomic, readonly, copy, nullable) NSString *resultMessage;

- (nullable instancetype)initWithDistribution:(PKDistribution *)distribution
                                 targetVolume:(NSString *)targetVolume
                                        error:(NSError * _Nullable * _Nullable)error;

- (BOOL)runInstallationCheck:(NSError * _Nullable * _Nullable)error;
- (BOOL)runVolumeCheck:(NSError * _Nullable * _Nullable)error;
- (void)evaluateChoices;

- (BOOL)applyChoiceChangesXMLAtPath:(NSString *)plistPath
                              error:(NSError * _Nullable * _Nullable)error;
- (nullable NSData *)choiceChangesXMLData:(NSError * _Nullable * _Nullable)error;
- (NSArray *)selectedPackageReferences;

@end

NS_ASSUME_NONNULL_END

#endif /* _PACKAGEKIT_PKDISTRIBUTION_H */
