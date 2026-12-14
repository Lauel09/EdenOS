/* Copyright (c) 2008 Dan Knapp

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <Foundation/NSLock.h>
#import <CoreData/CoreDataExports.h>

@class NSManagedObjectModel, NSPersistentStore, NSManagedObjectID, NSPersistentHistoryToken;

COREDATA_EXPORT NSString *const NSStoreTypeKey;
COREDATA_EXPORT NSString *const NSStoreUUIDKey;

COREDATA_EXPORT NSString *const NSXMLStoreType;
COREDATA_EXPORT NSString *const NSInMemoryStoreType;
COREDATA_EXPORT NSString *const NSSQLiteStoreType;
COREDATA_EXPORT NSString *const NSBinaryStoreType;
COREDATA_EXPORT NSString *const NSMigratePersistentStoresAutomaticallyOption;

COREDATA_EXPORT NSString *const NSPersistentStoreCoordinatorStoresDidChangeNotification;
COREDATA_EXPORT NSString *const NSAddedPersistentStoresKey;
COREDATA_EXPORT NSString *const NSRemovedPersistentStoresKey;
COREDATA_EXPORT NSString *const NSUUIDChangedPersistentStoresKey;

COREDATA_EXPORT NSString * const NSStoreTypeKey;
COREDATA_EXPORT NSString * const NSStoreUUIDKey;
COREDATA_EXPORT NSString * const NSStoreModelVersionHashesKey;
COREDATA_EXPORT NSString * const NSStoreModelVersionIdentifiersKey;
COREDATA_EXPORT NSString * const NSMigratePersistentStoresAutomaticallyOption;
COREDATA_EXPORT NSString * const NSInferMappingModelAutomaticallyOption;
COREDATA_EXPORT NSString * const NSPersistentHistoryTrackingKey;
COREDATA_EXPORT NSString * const NSBinaryExternalRecordType;
COREDATA_EXPORT NSString * const NSBinaryStoreInsecureDecodingCompatibilityOption;
COREDATA_EXPORT NSString * const NSBinaryStoreSecureDecodingClasses;
COREDATA_EXPORT NSString * const NSCoreDataCoreSpotlightExporter;
COREDATA_EXPORT NSString * const NSEntityNameInPathKey;
COREDATA_EXPORT NSString * const NSExternalRecordExtensionOption;
COREDATA_EXPORT NSString * const NSExternalRecordsDirectoryOption;
COREDATA_EXPORT NSString * const NSExternalRecordsFileFormatOption;
COREDATA_EXPORT NSString * const NSIgnorePersistentStoreVersioningOption;
COREDATA_EXPORT NSString * const NSModelPathKey;
COREDATA_EXPORT NSString * const NSObjectURIKey;
COREDATA_EXPORT NSString * const NSPersistentHistoryTokenKey;
COREDATA_EXPORT NSString * const NSPersistentStoreConnectionPoolMaxSizeKey;
COREDATA_EXPORT NSString * const NSPersistentStoreCoordinatorStoresWillChangeNotification;
COREDATA_EXPORT NSString * const NSPersistentStoreCoordinatorWillRemoveStoreNotification;
COREDATA_EXPORT NSString * const NSPersistentStoreDeferredLightweightMigrationOptionKey;
COREDATA_EXPORT NSString * const NSPersistentStoreDidImportUbiquitousContentChangesNotification;
COREDATA_EXPORT NSString * const NSPersistentStoreForceDestroyOption;
COREDATA_EXPORT NSString * const NSPersistentStoreModelVersionChecksumKey;
COREDATA_EXPORT NSString * const NSPersistentStoreOSCompatibility;
COREDATA_EXPORT NSString * const NSPersistentStoreRebuildFromUbiquitousContentOption;
COREDATA_EXPORT NSString * const NSPersistentStoreRemoteChangeNotification;
COREDATA_EXPORT NSString * const NSPersistentStoreRemoteChangeNotificationPostOptionKey;
COREDATA_EXPORT NSString * const NSPersistentStoreRemoveUbiquitousMetadataOption;
COREDATA_EXPORT NSString * const NSPersistentStoreStagedMigrationManagerOptionKey;
COREDATA_EXPORT NSString * const NSPersistentStoreTimeoutOption;
COREDATA_EXPORT NSString * const NSPersistentStoreURLKey;
COREDATA_EXPORT NSString * const NSPersistentStoreUbiquitousContainerIdentifierKey;
COREDATA_EXPORT NSString * const NSPersistentStoreUbiquitousContentNameKey;
COREDATA_EXPORT NSString * const NSPersistentStoreUbiquitousContentURLKey;
COREDATA_EXPORT NSString * const NSPersistentStoreUbiquitousPeerTokenOption;
COREDATA_EXPORT NSString * const NSPersistentStoreUbiquitousTransitionTypeKey;
COREDATA_EXPORT NSString * const NSReadOnlyPersistentStoreOption;
COREDATA_EXPORT NSString * const NSSQLiteAnalyzeOption;
COREDATA_EXPORT NSString * const NSSQLiteManualVacuumOption;
COREDATA_EXPORT NSString * const NSSQLitePragmasOption;
COREDATA_EXPORT NSString * const NSStorePathKey;
COREDATA_EXPORT NSString * const NSStoreUUIDInPathKey;
COREDATA_EXPORT NSString * const NSValidateXMLStoreOption;
COREDATA_EXPORT NSString * const NSXMLExternalRecordType;
COREDATA_EXPORT NSString * const NSPersistentCloudKitContainerEventUserInfoKey;

@interface NSPersistentStoreCoordinator : NSObject <NSLocking> {
    NSLock *_lock;
    NSManagedObjectModel *_model;
    NSMutableArray *_stores;
}

+ (NSDictionary *)registeredStoreTypes;
+ (void)registerStoreClass:(Class)storeClass forStoreType:(NSString *)storeType;

- initWithManagedObjectModel:(NSManagedObjectModel *)model;

- (NSManagedObjectModel *)managedObjectModel;

- (NSPersistentStore *)addPersistentStoreWithType:(NSString *)storeType configuration:(NSString *)configuration URL:(NSURL *)storeURL options:(NSDictionary *)options error:(NSError **)error;

- (BOOL)setURL:(NSURL *)url forPersistentStore:(NSPersistentStore *)store;

- (BOOL)removePersistentStore:(NSPersistentStore *)store error:(NSError **)error;
- (NSPersistentStore *)migratePersistentStore:(NSPersistentStore *)store toURL:(NSURL *)URL options:(NSDictionary *)options withType:(NSString *)storeType error:(NSError **)error;
- (NSArray *)persistentStores;
- (NSPersistentStore *)persistentStoreForURL:(NSURL *)URL;
- (NSURL *)URLForPersistentStore:(NSPersistentStore *)store;

- (NSManagedObjectID *)managedObjectIDForURIRepresentation:(NSURL *)URL;

- (void)lock;
- (BOOL)tryLock;
- (void)unlock;
- (void)performBlockAndWait:(void (^)(void))block;

- (NSDictionary *)metadataForPersistentStore:(NSPersistentStore *)store;
- (void)setMetadata:(NSDictionary *)metadata forPersistentStore:(NSPersistentStore *)store;
+ (BOOL)setMetadata:(NSDictionary *)metadata forPersistentStoreOfType:(NSString *)storeType URL:(NSURL *)url error:(NSError **)error;
+ (NSDictionary *)metadataForPersistentStoreOfType:(NSString *)storeType URL:(NSURL *)url error:(NSError **)error;

- (NSPersistentHistoryToken *)currentPersistentHistoryTokenFromStores:(NSArray *)stores;

@end
