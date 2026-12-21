/* SPDX-License-Identifier: MPL-2.0 */
/*
 * PKInstallClient.h -- Atomic staging, script execution, rollback, receipt write & LSRegisterURL.
 */

#ifndef _PACKAGEKIT_PKINSTALLCLIENT_H
#define _PACKAGEKIT_PKINSTALLCLIENT_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

typedef void (^PKInstallProgressBlock)(NSString *phase, double percent);
typedef void (^PKInstallLogBlock)(NSString *message);

@interface PKInstallRequest : NSObject
@property (nonatomic, copy) NSString *packagePath;
@property (nonatomic, copy) NSString *targetVolume; /* "/" or "CurrentUserHomeDirectory" or mountpoint */
@property (nonatomic, copy, nullable) NSString *choiceChangesXMLPath;
@property (nonatomic, copy) NSString *installProcessName; /* default "installer" */
@property (nonatomic) BOOL commandLineInstall;            /* sets COMMAND_LINE_INSTALL=1 */
@property (nonatomic) BOOL verbose;
@property (nonatomic) BOOL allowUntrusted;                /* FREEDOM no-op */
@end

@interface PKInstallClient : NSObject
@property (nonatomic, copy, nullable) PKInstallProgressBlock progressHandler;
@property (nonatomic, copy, nullable) PKInstallLogBlock logHandler;

- (BOOL)installWithRequest:(PKInstallRequest *)request
                     error:(NSError * _Nullable * _Nullable)error;
@end

NS_ASSUME_NONNULL_END

#endif /* _PACKAGEKIT_PKINSTALLCLIENT_H */
