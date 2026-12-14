/* SPDX-License-Identifier: MPL-2.0 */
#import "NSSQLitePersistentStore.h"
#import "NSManagedObjectID-Private.h"
#import <CoreData/NSPersistentStoreCoordinator.h>
#import <CoreData/NSEntityDescription.h>
#import <CoreData/NSPropertyDescription.h>
#import <CoreData/NSAttributeDescription.h>
#import <CoreData/NSRelationshipDescription.h>
#import <CoreData/NSManagedObject.h>
#import <CoreData/NSManagedObjectModel.h>
#import <CoreData/CoreDataErrors.h>
#import <CoreData/NSAtomicStoreCacheNode.h>
#import "NSPersistentHistory-Private.h"
#import <Foundation/NSArray.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSPropertyList.h>
#import <Foundation/NSKeyedArchiver.h>
#import <Foundation/NSKeyedUnarchiver.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSString.h>
#import <Foundation/NSURL.h>
#include <sqlite3.h>
#include <stdio.h>

static BOOL F23Exec(sqlite3 *database, const char *sql) {
    return sqlite3_exec(database, sql, NULL, NULL, NULL) == SQLITE_OK;
}

static sqlite3_stmt *F23Prepare(sqlite3 *database, const char *sql) {
    sqlite3_stmt *statement=NULL;

    if(sqlite3_prepare_v2(database, sql, -1, &statement, NULL) != SQLITE_OK)
        return NULL;

    return statement;
}

static BOOL F23CreateSchema(sqlite3 *database) {
    BOOL ok = F23Exec(database, "CREATE TABLE IF NOT EXISTS Z_METADATA (Z_KEY TEXT PRIMARY KEY, Z_VALUE BLOB)")
        && F23Exec(database, "CREATE TABLE IF NOT EXISTS Z_OBJECT (Z_ENTITY TEXT NOT NULL, Z_REFERENCE TEXT NOT NULL, Z_DATA BLOB, PRIMARY KEY (Z_ENTITY, Z_REFERENCE))")
        && F23Exec(database, "CREATE TABLE IF NOT EXISTS Z_PRIMARYKEY (Z_ENTITY TEXT PRIMARY KEY, Z_NEXT INTEGER)")
        && F23Exec(database, "CREATE TABLE IF NOT EXISTS Z_HISTORY_TX (Z_NUM INTEGER PRIMARY KEY, Z_TS REAL, Z_BUNDLE TEXT, Z_PROCESS TEXT, Z_CONTEXT TEXT, Z_AUTHOR TEXT)")
        && F23Exec(database, "CREATE TABLE IF NOT EXISTS Z_HISTORY_CH (Z_ID INTEGER PRIMARY KEY, Z_TX INTEGER, Z_TYPE INTEGER, Z_ENTITY TEXT, Z_REFERENCE TEXT, Z_UPDATED BLOB, Z_TOMBSTONE BLOB)")
        && F23Exec(database, "CREATE TABLE IF NOT EXISTS Z_HISTORY_STATE (Z_KEY TEXT PRIMARY KEY, Z_VALUE INTEGER)");
    (void)F23Exec(database, "ALTER TABLE Z_HISTORY_CH ADD COLUMN Z_TOMBSTONE BLOB");
    return ok;
}

static sqlite3 *F23OpenDatabase(NSString *path, int flags) {
    sqlite3 *database=NULL;

    if(sqlite3_open_v2([path UTF8String], &database, flags, NULL) != SQLITE_OK) {
        if(database != NULL)
            sqlite3_close(database);
        return NULL;
    }

    return database;
}

static NSDictionary *F23ReadMetadata(sqlite3 *database) {
    sqlite3_stmt *statement=F23Prepare(database, "SELECT Z_VALUE FROM Z_METADATA WHERE Z_KEY='NSMetadata'");
    NSDictionary *result=nil;

    if(statement == NULL)
        return nil;

    if(sqlite3_step(statement) == SQLITE_ROW) {
        const void *bytes=sqlite3_column_blob(statement, 0);
        int         length=sqlite3_column_bytes(statement, 0);

        if(bytes != NULL && length > 0) {
            NSData *data=[NSData dataWithBytes:bytes length:length];

            result=[NSPropertyListSerialization propertyListWithData:data options:NSPropertyListImmutable format:NULL error:NULL];
        }
    }

    sqlite3_finalize(statement);

    return result;
}

static BOOL F23WriteMetadata(sqlite3 *database, NSDictionary *metadata) {
    NSData       *data=[NSPropertyListSerialization dataWithPropertyList:metadata format:NSPropertyListBinaryFormat_v1_0 options:0 error:NULL];
    sqlite3_stmt *statement;

    if(data == nil)
        return NO;

    statement=F23Prepare(database, "INSERT OR REPLACE INTO Z_METADATA (Z_KEY, Z_VALUE) VALUES ('NSMetadata', ?)");

    if(statement == NULL)
        return NO;

    BOOL ok=(sqlite3_bind_blob(statement, 1, [data bytes], [data length], SQLITE_TRANSIENT) == SQLITE_OK
             && sqlite3_step(statement) == SQLITE_DONE);

    sqlite3_finalize(statement);

    return ok;
}

static NSDictionary *F23MetadataAtPath(NSString *path) {
    if(![[NSFileManager defaultManager] fileExistsAtPath:path])
        return nil;

    sqlite3 *database=F23OpenDatabase(path, SQLITE_OPEN_READONLY);

    if(database == NULL)
        return nil;

    NSDictionary *metadata=F23ReadMetadata(database);

    sqlite3_close(database);

    return metadata;
}

static BOOL F23SetMetadataAtPath(NSString *path, NSDictionary *metadata) {
    sqlite3 *database=F23OpenDatabase(path, SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE);
    BOOL     ok;

    if(database == NULL)
        return NO;

    ok=F23CreateSchema(database) && F23WriteMetadata(database, metadata);

    sqlite3_close(database);

    return ok;
}

static NSDictionary *F23HashesForConfiguration(NSManagedObjectModel *model, NSString *configurationName) {
    NSMutableDictionary *result = [NSMutableDictionary dictionary];
    for(NSEntityDescription *entity in [model entitiesForConfiguration:configurationName])
        [result setObject:[entity versionHash] forKey:[entity name]];
    return result;
}

@interface NSSQLitePersistentStore (_historyLoad)
- (void)_loadHistory;
@end

@implementation NSSQLitePersistentStore

+(NSDictionary *)metadataForPersistentStoreWithURL:(NSURL *)url error:(NSError **)error {
    return F23MetadataAtPath([url path]);
}

+(BOOL)setMetadata:(NSDictionary *)metadata forPersistentStoreWithURL:(NSURL *)url error:(NSError **)error {
    return F23SetMetadataAtPath([url path], metadata);
}

-(id)initWithPersistentStoreCoordinator:(NSPersistentStoreCoordinator *)coordinator configurationName:(NSString *)configurationName URL:(NSURL *)url options:(NSDictionary *)options {
    if((self=[super initWithPersistentStoreCoordinator:coordinator configurationName:configurationName URL:url options:options]) == nil)
        return nil;

    _database=F23OpenDatabase([url path], SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE);

    if(_database == NULL) {
        [self dealloc];
        return nil;
    }

    if(!F23CreateSchema(_database)) {
        [self dealloc];
        return nil;
    }

    F23Exec(_database, "INSERT OR IGNORE INTO Z_PRIMARYKEY (Z_ENTITY, Z_NEXT) SELECT '__global__', COALESCE(MAX(CAST(Z_REFERENCE AS INTEGER)), 0)+1 FROM Z_OBJECT");

    NSDictionary *metadata=F23ReadMetadata(_database);

    if(metadata == nil) {
        NSManagedObjectModel *model=[[self persistentStoreCoordinator] managedObjectModel];
        NSArray *versionIdentifiers=[model versionIdentifiers] ? [[model versionIdentifiers] allObjects] : [NSArray array];

        metadata=[NSDictionary dictionaryWithObjectsAndKeys:
                 [self identifier], NSStoreUUIDKey,
                 NSSQLiteStoreType, NSStoreTypeKey,
                 F23HashesForConfiguration(model, [self configurationName]), NSStoreModelVersionHashesKey,
                 versionIdentifiers, NSStoreModelVersionIdentifiersKey, nil];
        F23WriteMetadata(_database, metadata);
    }
    else {
        NSString *identifier=[metadata objectForKey:NSStoreUUIDKey];

        if(identifier != nil)
            [self setIdentifier:identifier];
    }

    [self setMetadata:metadata];
    _dirtyObjectIDs=[[NSMutableSet alloc] init];
    _deletedObjectIDs=[[NSMutableSet alloc] init];
    [self _loadHistory];

    return self;
}

-(void)dealloc {
    if(_database != NULL)
        sqlite3_close(_database);

    [_dirtyObjectIDs release];
    [_deletedObjectIDs release];
    [super dealloc];
}

-(NSString *)type {
    return NSSQLiteStoreType;
}

-(NSAtomicStoreCacheNode *)_nodeForObjectID:(NSManagedObjectID *)objectID {
    NSAtomicStoreCacheNode *node=[self cacheNodeForObjectID:objectID];

    if(node == nil) {
        node=[[[NSAtomicStoreCacheNode alloc] initWithObjectID:objectID] autorelease];
        [self addCacheNodes:[NSSet setWithObject:node]];
        [_dirtyObjectIDs addObject:objectID];
    }

    return node;
}

-(NSAtomicStoreCacheNode *)newCacheNodeForManagedObject:(NSManagedObject *)managedObject {
    NSManagedObjectID      *objectID=[managedObject objectID];
    NSAtomicStoreCacheNode *node=[self cacheNodeForObjectID:objectID];

    if(node == nil)
        node=[[NSAtomicStoreCacheNode alloc] initWithObjectID:objectID];
    else
        [node retain];

    [self updateCacheNode:node fromManagedObject:managedObject];

    return node;
}

-(void)updateCacheNode:(NSAtomicStoreCacheNode *)node fromManagedObject:(NSManagedObject *)managedObject {
    if(node == nil)
        return;

    NSEntityDescription *entity=[managedObject entity];

    for(NSPropertyDescription *property in [entity properties]) {
        NSString *name=[property name];
        id        value=[managedObject primitiveValueForKey:name];

        if([property isKindOfClass:[NSRelationshipDescription class]]) {
            NSRelationshipDescription *relationship=(NSRelationshipDescription *)property;

            if(value == nil)
                continue;

            if([relationship isToMany]) {
                NSMutableSet *set=[NSMutableSet set];

                for(NSManagedObjectID *relatedID in value)
                    [set addObject:[self _nodeForObjectID:relatedID]];

                [node setValue:set forKey:name];
            }
            else {
                [node setValue:[self _nodeForObjectID:value] forKey:name];
            }
        }
        else if(value != nil) {
            [node setValue:value forKey:name];
        }
    }

    [_dirtyObjectIDs addObject:[node objectID]];
}

-(id)newReferenceObjectForManagedObject:(NSManagedObject *)managedObject {
    F23Exec(_database, "INSERT OR IGNORE INTO Z_PRIMARYKEY (Z_ENTITY, Z_NEXT) VALUES ('__global__', 1)");
    F23Exec(_database, "UPDATE Z_PRIMARYKEY SET Z_NEXT=Z_NEXT+1 WHERE Z_ENTITY='__global__'");

    sqlite3_stmt *statement=F23Prepare(_database, "SELECT Z_NEXT FROM Z_PRIMARYKEY WHERE Z_ENTITY='__global__'");
    long long     next=1;

    if(statement != NULL) {
        if(sqlite3_step(statement) == SQLITE_ROW)
            next=sqlite3_column_int64(statement, 0) - 1;
        sqlite3_finalize(statement);
    }

    return [[NSString alloc] initWithFormat:@"%lld", next];
}

-(void)willRemoveCacheNodes:(NSSet *)cacheNodes {
    [super willRemoveCacheNodes:cacheNodes];

    for(NSAtomicStoreCacheNode *node in cacheNodes) {
        NSManagedObjectID *objectID=[node objectID];

        [_deletedObjectIDs addObject:objectID];
        [_dirtyObjectIDs removeObject:objectID];
    }
}

-(void)_applyValues:(NSDictionary *)values toNode:(NSAtomicStoreCacheNode *)node nodesByKey:(NSDictionary *)nodesByKey {
    NSEntityDescription *entity=[[node objectID] entity];

    for(NSString *key in values) {
        id value=[values objectForKey:key];
        NSPropertyDescription *property=[[entity propertiesByName] objectForKey:key];

        if([property isKindOfClass:[NSRelationshipDescription class]]) {
            NSRelationshipDescription *relationship=(NSRelationshipDescription *)property;
            NSString                  *destination=[[relationship destinationEntity] name];

            if([relationship isToMany]) {
                NSMutableSet *set=[NSMutableSet set];

                for(NSString *reference in value) {
                    NSAtomicStoreCacheNode *related=[nodesByKey objectForKey:[NSString stringWithFormat:@"%@/%@", destination, reference]];

                    if(related != nil)
                        [set addObject:related];
                }

                [node setValue:set forKey:key];
            }
            else {
                NSAtomicStoreCacheNode *related=[nodesByKey objectForKey:[NSString stringWithFormat:@"%@/%@", destination, value]];

                if(related != nil)
                    [node setValue:related forKey:key];
            }
        }
        else {
            [node setValue:value forKey:key];
        }
    }
}

-(BOOL)_migrateToModel:(NSManagedObjectModel *)model error:(NSError **)error {
    if(error != NULL)
        *error=nil;
    sqlite3_stmt *read=F23Prepare(_database, "SELECT Z_ENTITY, Z_REFERENCE, Z_DATA FROM Z_OBJECT");
    NSMutableArray *rows=[NSMutableArray array];

    if(read == NULL)
        return NO;

    while(sqlite3_step(read) == SQLITE_ROW) {
        const char *entityName=(const char *)sqlite3_column_text(read, 0);
        const char *reference=(const char *)sqlite3_column_text(read, 1);
        const void *bytes=sqlite3_column_blob(read, 2);
        int length=sqlite3_column_bytes(read, 2);
        NSMutableDictionary *row=[NSMutableDictionary dictionary];

        [row setObject:[NSString stringWithUTF8String:entityName] forKey:@"entity"];
        [row setObject:[NSString stringWithUTF8String:reference] forKey:@"reference"];
        if(bytes != NULL && length > 0)
            [row setObject:[NSData dataWithBytes:bytes length:length] forKey:@"data"];
        [rows addObject:row];
    }
    sqlite3_finalize(read);

    BOOL ok=F23Exec(_database, "BEGIN");

    for(NSDictionary *row in rows) {
        NSString *entityName=[row objectForKey:@"entity"];
        NSEntityDescription *entity=[[model entitiesByName] objectForKey:entityName];

        if(entity == nil) {
            for(NSEntityDescription *candidate in [[model entitiesByName] allValues]) {
                NSString *renaming=[candidate renamingIdentifier];

                if(renaming!=nil && ![renaming isEqualToString:[candidate name]] && [renaming isEqualToString:entityName]) {
                    entity=candidate;
                    break;
                }
            }
        }

        if(entity == nil) {
            sqlite3_stmt *del=F23Prepare(_database, "DELETE FROM Z_OBJECT WHERE Z_ENTITY=? AND Z_REFERENCE=?");

            if(del != NULL) {
                sqlite3_bind_text(del, 1, [entityName UTF8String], -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(del, 2, [[row objectForKey:@"reference"] UTF8String], -1, SQLITE_TRANSIENT);
                sqlite3_step(del);
                sqlite3_finalize(del);
            }
            continue;
        }

        NSData *data=[row objectForKey:@"data"];
        NSDictionary *values=data ? [NSPropertyListSerialization propertyListWithData:data options:NSPropertyListImmutable format:NULL error:NULL] : nil;
        NSMutableDictionary *migrated=[NSMutableDictionary dictionary];

        for(NSPropertyDescription *property in [entity properties]) {
            NSString *name=[property name];
            id value=[values objectForKey:name];

            if(value == nil) {
                NSString *renaming=[property renamingIdentifier];

                if(renaming!=nil && ![renaming isEqualToString:name])
                    value=[values objectForKey:renaming];
            }

            if(value == nil && [property isKindOfClass:[NSAttributeDescription class]])
                value=[(NSAttributeDescription *)property defaultValue];

            if(value == nil && [property isKindOfClass:[NSAttributeDescription class]] && ![property isOptional]) {
                if(error != NULL && *error==nil) {
                    NSDictionary *underlyingInfo=[NSDictionary dictionaryWithObjectsAndKeys:
                        [entity name],@"entity",
                        name,@"attribute",
                        @"Validation error missing attribute values on mandatory destination attribute",@"reason",nil];
                    NSError *underlying=[NSError errorWithDomain:NSCocoaErrorDomain code:NSMigrationError userInfo:underlyingInfo];
                    NSURL *storeURL=[self URL]!=nil?[self URL]:[NSURL URLWithString:@""];
                    NSDictionary *userInfo=[NSDictionary dictionaryWithObjectsAndKeys:
                        underlying,NSUnderlyingErrorKey,
                        storeURL,@"destinationURL",
                        storeURL,@"sourceURL",
                        @"Cannot migrate store in-place: Validation error missing attribute values on mandatory destination attribute",@"reason",nil];

                    *error=[NSError errorWithDomain:NSCocoaErrorDomain code:NSMigrationError userInfo:userInfo];
                }
                ok=NO;
                break;
            }

            if(value != nil)
                [migrated setObject:value forKey:name];
        }

        if(!ok)
            break;

        NSData *newData=[NSPropertyListSerialization dataWithPropertyList:migrated format:NSPropertyListBinaryFormat_v1_0 options:0 error:NULL];
        sqlite3_stmt *write=F23Prepare(_database, "UPDATE Z_OBJECT SET Z_DATA=? WHERE Z_ENTITY=? AND Z_REFERENCE=?");

        if(write == NULL || newData == nil) {
            ok=NO;
            break;
        }
        sqlite3_bind_blob(write, 1, [newData bytes], [newData length], SQLITE_TRANSIENT);
        sqlite3_bind_text(write, 2, [entityName UTF8String], -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(write, 3, [[row objectForKey:@"reference"] UTF8String], -1, SQLITE_TRANSIENT);
        if(sqlite3_step(write) != SQLITE_DONE)
            ok=NO;
        sqlite3_finalize(write);

        if(!ok)
            break;
    }

    if(ok) {
        NSDictionary *metadata=[self metadata];
        NSMutableDictionary *updated=[NSMutableDictionary dictionaryWithDictionary:metadata];
        NSArray *versionIdentifiers=[model versionIdentifiers] ? [[model versionIdentifiers] allObjects] : [NSArray array];

        [updated setObject:F23HashesForConfiguration(model, [self configurationName]) forKey:NSStoreModelVersionHashesKey];
        [updated setObject:versionIdentifiers forKey:NSStoreModelVersionIdentifiersKey];
        ok=F23WriteMetadata(_database, updated);

        if(ok)
            [self setMetadata:updated];
    }

    if(ok)
        ok=F23Exec(_database, "COMMIT");
    else
        F23Exec(_database, "ROLLBACK");

    return ok;
}

-(BOOL)load:(NSError **)error {
    NSManagedObjectModel  *model=[[self persistentStoreCoordinator] managedObjectModel];
    NSMutableDictionary   *nodesByKey=[NSMutableDictionary dictionary];
    NSMutableArray        *rows=[NSMutableArray array];
    sqlite3_stmt          *statement=F23Prepare(_database, "SELECT Z_ENTITY, Z_REFERENCE, Z_DATA FROM Z_OBJECT");

    if(statement == NULL)
        return NO;

    NSDictionary *metadata=[self metadata];

    if(![model isConfiguration:[self configurationName] compatibleWithStoreMetadata:metadata]) {
        BOOL ignoreVersioning=[[[self options] objectForKey:NSIgnorePersistentStoreVersioningOption] boolValue];
        BOOL migrateOpt=[[[self options] objectForKey:NSMigratePersistentStoresAutomaticallyOption] boolValue];
        BOOL inferOpt=[[[self options] objectForKey:NSInferMappingModelAutomaticallyOption] boolValue];

        if(ignoreVersioning) {
            /* host opens the store and continues updating metadata hashes */
        }
        else if(!migrateOpt) {
            sqlite3_finalize(statement);

            if(error != NULL) {
                NSDictionary *userInfo=[NSDictionary dictionaryWithObjectsAndKeys:
                    metadata,@"metadata",
                    @"The model used to open the store is incompatible with the one used to create the store",@"reason",nil];

                *error=[NSError errorWithDomain:NSCocoaErrorDomain code:NSPersistentStoreIncompatibleVersionHashError userInfo:userInfo];
            }
            return NO;
        }
        else if(!inferOpt) {
            sqlite3_finalize(statement);

            if(error != NULL) {
                NSDictionary *userInfo=[NSDictionary dictionaryWithObjectsAndKeys:
                    model,@"destinationModel",
                    @"Can't find mapping model for migration",@"reason",nil];

                *error=[NSError errorWithDomain:NSCocoaErrorDomain code:NSMigrationMissingMappingModelError userInfo:userInfo];
            }
            return NO;
        }
        else {
            NSError *migrationError=nil;

            if(![self _migrateToModel:model error:&migrationError]) {
                sqlite3_finalize(statement);

                if(error != NULL) {
                    if(migrationError!=nil)
                        *error=migrationError;
                    else {
                        NSDictionary *userInfo=[NSDictionary dictionaryWithObject:@"Cannot migrate store in-place" forKey:@"reason"];

                        *error=[NSError errorWithDomain:NSCocoaErrorDomain code:NSMigrationError userInfo:userInfo];
                    }
                }
                return NO;
            }
            metadata=[self metadata];
        }
    }

    if([metadata objectForKey:NSStoreModelVersionHashesKey] == nil) {
        NSMutableDictionary *updated=[NSMutableDictionary dictionaryWithDictionary:metadata];
        NSArray *versionIdentifiers=[model versionIdentifiers] ? [[model versionIdentifiers] allObjects] : [NSArray array];

        [updated setObject:F23HashesForConfiguration(model, [self configurationName]) forKey:NSStoreModelVersionHashesKey];
        [updated setObject:versionIdentifiers forKey:NSStoreModelVersionIdentifiersKey];
        F23WriteMetadata(_database, updated);
        [self setMetadata:updated];
    }

    while(sqlite3_step(statement) == SQLITE_ROW) {
        const char          *entityName=(const char *)sqlite3_column_text(statement, 0);
        const char          *reference=(const char *)sqlite3_column_text(statement, 1);
        const void          *bytes=sqlite3_column_blob(statement, 2);
        int                  length=sqlite3_column_bytes(statement, 2);
        NSString            *entityNameString=[NSString stringWithUTF8String:entityName];
        NSEntityDescription *entity=[[model entitiesByName] objectForKey:entityNameString];

        if(entity == nil)
            continue;

        NSString               *referenceString=[NSString stringWithUTF8String:reference];
        NSManagedObjectID      *objectID=[self objectIDForEntity:entity referenceObject:referenceString];
        NSAtomicStoreCacheNode *node=[[NSAtomicStoreCacheNode alloc] initWithObjectID:objectID];
        NSData                 *data=bytes != NULL ? [NSData dataWithBytes:bytes length:length] : nil;

        [nodesByKey setObject:node forKey:[NSString stringWithFormat:@"%@/%@", entityNameString, referenceString]];
        [rows addObject:[NSArray arrayWithObjects:node, data, nil]];
        [node release];
    }

    sqlite3_finalize(statement);

    for(NSArray *row in rows) {
        NSAtomicStoreCacheNode *node=[row objectAtIndex:0];
        NSData                 *data=[row objectAtIndex:1];
        NSDictionary           *values=nil;

        if(data != nil)
            values=[NSPropertyListSerialization propertyListWithData:data options:NSPropertyListImmutable format:NULL error:NULL];

        if(values != nil)
            [self _applyValues:values toNode:node nodesByKey:nodesByKey];
    }

    [self addCacheNodes:[NSSet setWithArray:[nodesByKey allValues]]];

    return YES;
}

-(NSDictionary *)_encodeNode:(NSAtomicStoreCacheNode *)node {
    NSEntityDescription *entity=[[node objectID] entity];
    NSMutableDictionary *result=[NSMutableDictionary dictionary];

    for(NSString *key in [[node propertyCache] allKeys]) {
        id value=[[node propertyCache] objectForKey:key];
        NSPropertyDescription *property=[[entity propertiesByName] objectForKey:key];

        if([property isKindOfClass:[NSRelationshipDescription class]]) {
            NSRelationshipDescription *relationship=(NSRelationshipDescription *)property;

            if([relationship isToMany]) {
                NSMutableArray *references=[NSMutableArray array];

                for(NSAtomicStoreCacheNode *related in value)
                    [references addObject:[[self referenceObjectForObjectID:[related objectID]] description]];

                [result setObject:references forKey:key];
            }
            else {
                [result setObject:[[self referenceObjectForObjectID:[(NSAtomicStoreCacheNode *)value objectID]] description] forKey:key];
            }
        }
        else {
            [result setObject:value forKey:key];
        }
    }

    return result;
}

-(BOOL)_writeNode:(NSAtomicStoreCacheNode *)node {
    NSDictionary *values=[self _encodeNode:node];
    NSData       *data=[NSPropertyListSerialization dataWithPropertyList:values format:NSPropertyListBinaryFormat_v1_0 options:0 error:NULL];

    if(data == nil)
        return NO;

    NSEntityDescription *entity=[[node objectID] entity];
    NSString            *reference=[[self referenceObjectForObjectID:[node objectID]] description];
    sqlite3_stmt        *statement=F23Prepare(_database, "INSERT OR REPLACE INTO Z_OBJECT (Z_ENTITY, Z_REFERENCE, Z_DATA) VALUES (?, ?, ?)");

    if(statement == NULL)
        return NO;

    BOOL ok=(sqlite3_bind_text(statement, 1, [[entity name] UTF8String], -1, SQLITE_TRANSIENT) == SQLITE_OK
             && sqlite3_bind_text(statement, 2, [reference UTF8String], -1, SQLITE_TRANSIENT) == SQLITE_OK
             && sqlite3_bind_blob(statement, 3, [data bytes], [data length], SQLITE_TRANSIENT) == SQLITE_OK
             && sqlite3_step(statement) == SQLITE_DONE);

    sqlite3_finalize(statement);

    return ok;
}

-(BOOL)_deleteObjectID:(NSManagedObjectID *)objectID {
    sqlite3_stmt *statement=F23Prepare(_database, "DELETE FROM Z_OBJECT WHERE Z_ENTITY=? AND Z_REFERENCE=?");

    if(statement == NULL)
        return NO;

    NSString *entityName=[[objectID entity] name];
    NSString *reference=[[self referenceObjectForObjectID:objectID] description];

    BOOL ok=(sqlite3_bind_text(statement, 1, [entityName UTF8String], -1, SQLITE_TRANSIENT) == SQLITE_OK
             && sqlite3_bind_text(statement, 2, [reference UTF8String], -1, SQLITE_TRANSIENT) == SQLITE_OK
             && sqlite3_step(statement) == SQLITE_DONE);

    sqlite3_finalize(statement);

    return ok;
}

-(BOOL)save:(NSError **)error {
    BOOL ok=F23Exec(_database, "BEGIN");

    if(ok) {
        for(NSManagedObjectID *objectID in [_dirtyObjectIDs allObjects]) {
            NSAtomicStoreCacheNode *node=[self cacheNodeForObjectID:objectID];

            if(node != nil && ![self _writeNode:node]) {
                ok=NO;
                break;
            }
        }
    }

    if(ok) {
        for(NSManagedObjectID *objectID in _deletedObjectIDs) {
            if(![self _deleteObjectID:objectID]) {
                ok=NO;
                break;
            }
        }
    }

    if(ok)
        ok=F23WriteMetadata(_database, [self metadata]);

    if(ok)
        ok=F23Exec(_database, "COMMIT");
    else
        F23Exec(_database, "ROLLBACK");

    if(ok) {
        [_dirtyObjectIDs removeAllObjects];
        [_deletedObjectIDs removeAllObjects];
    }

    if(!ok && error != NULL) {
        NSDictionary *userInfo=[NSDictionary dictionaryWithObject:@"Unable to save SQLite persistent store" forKey:NSLocalizedDescriptionKey];

        *error=[NSError errorWithDomain:NSCocoaErrorDomain code:NSPersistentStoreSaveError userInfo:userInfo];
    }

    return ok;
}

- (void)_loadHistory {
    int64_t nextTransaction = 1;
    int64_t nextChange = 1;
    int64_t deletedThrough = 0;
    sqlite3_stmt *statement = F23Prepare(_database, "SELECT Z_VALUE FROM Z_HISTORY_STATE WHERE Z_KEY='txnext'");
    if(statement != NULL) {
        if(sqlite3_step(statement) == SQLITE_ROW)
            nextTransaction = sqlite3_column_int64(statement, 0);
        sqlite3_finalize(statement);
    }
    statement = F23Prepare(_database, "SELECT Z_VALUE FROM Z_HISTORY_STATE WHERE Z_KEY='chnext'");
    if(statement != NULL) {
        if(sqlite3_step(statement) == SQLITE_ROW)
            nextChange = sqlite3_column_int64(statement, 0);
        sqlite3_finalize(statement);
    }
    statement = F23Prepare(_database, "SELECT Z_VALUE FROM Z_HISTORY_STATE WHERE Z_KEY='delthrough'");
    if(statement != NULL) {
        if(sqlite3_step(statement) == SQLITE_ROW)
            deletedThrough = sqlite3_column_int64(statement, 0);
        sqlite3_finalize(statement);
    }

    NSManagedObjectModel *model = [[self persistentStoreCoordinator] managedObjectModel];
    NSMutableArray *transactions = [NSMutableArray array];
    statement = F23Prepare(_database, "SELECT Z_NUM, Z_TS, Z_BUNDLE, Z_PROCESS, Z_CONTEXT, Z_AUTHOR FROM Z_HISTORY_TX ORDER BY Z_NUM");
    if(statement != NULL) {
        while(sqlite3_step(statement) == SQLITE_ROW) {
            int64_t number = sqlite3_column_int64(statement, 0);
            double ts = sqlite3_column_double(statement, 1);
            const unsigned char *bundle = sqlite3_column_text(statement, 2);
            const unsigned char *process = sqlite3_column_text(statement, 3);
            const unsigned char *contextName = sqlite3_column_text(statement, 4);
            const unsigned char *author = sqlite3_column_text(statement, 5);
            NSMutableArray *changes = [NSMutableArray array];
            sqlite3_stmt *changeStatement = F23Prepare(_database, "SELECT Z_ID, Z_TYPE, Z_ENTITY, Z_REFERENCE, Z_UPDATED, Z_TOMBSTONE FROM Z_HISTORY_CH WHERE Z_TX=? ORDER BY Z_ID");
            if(changeStatement != NULL) {
                sqlite3_bind_int64(changeStatement, 1, number);
                while(sqlite3_step(changeStatement) == SQLITE_ROW) {
                    int64_t changeID = sqlite3_column_int64(changeStatement, 0);
                    int type = sqlite3_column_int(changeStatement, 1);
                    const unsigned char *entityName = sqlite3_column_text(changeStatement, 2);
                    const unsigned char *reference = sqlite3_column_text(changeStatement, 3);
                    NSEntityDescription *entity = entityName != NULL ? [[model entitiesByName] objectForKey:[NSString stringWithUTF8String:(const char *)entityName]] : nil;
                    if(entity == nil || reference == NULL)
                        continue;
                    NSManagedObjectID *objectID = [self objectIDForEntity:entity referenceObject:[NSString stringWithUTF8String:(const char *)reference]];
                    NSMutableSet *updated = nil;
                    const void *bytes = sqlite3_column_blob(changeStatement, 4);
                    int length = sqlite3_column_bytes(changeStatement, 4);
                    if(bytes != NULL && length > 0) {
                        NSData *data = [NSData dataWithBytes:bytes length:length];
                        id plist = [NSPropertyListSerialization propertyListWithData:data options:NSPropertyListImmutable format:NULL error:NULL];
                        if([plist isKindOfClass:[NSArray class]]) {
                            updated = [NSMutableSet set];
                            for(NSString *name in plist) {
                                id property = [[entity propertiesByName] objectForKey:name];
                                if(property != nil)
                                    [updated addObject:property];
                            }
                        }
                    }
                    NSDictionary *tombstone = nil;
                    {
                        const void *tbytes = sqlite3_column_blob(changeStatement, 5);
                        int tlength = sqlite3_column_bytes(changeStatement, 5);
                        if(tbytes != NULL && tlength > 0) {
                            NSData *tdata = [NSData dataWithBytes:tbytes length:tlength];
                            id tpl = [NSPropertyListSerialization propertyListWithData:tdata options:NSPropertyListImmutable format:NULL error:NULL];
                            if([tpl isKindOfClass:[NSDictionary class]])
                                tombstone = tpl;
                            else {
                                @try {
                                    id tun = [NSKeyedUnarchiver unarchivedObjectOfClass:[NSDictionary class] fromData:tdata error:NULL];
                                    if([tun isKindOfClass:[NSDictionary class]])
                                        tombstone = tun;
                                } @catch(id exception) {
                                    tombstone = nil;
                                }
                            }
                        }
                    }
                    NSPersistentHistoryChange *change = [[NSPersistentHistoryChange alloc] _initWithChangeID:changeID changedObjectID:objectID changeType:(NSPersistentHistoryChangeType)type tombstone:tombstone updatedProperties:updated transaction:nil];
                    [changes addObject:change];
                    [change release];
                }
                sqlite3_finalize(changeStatement);
            }
            NSPersistentHistoryToken *token = [[NSPersistentHistoryToken alloc] _initWithStoreID:[self identifier] number:number];
            NSPersistentHistoryTransaction *transaction = [[NSPersistentHistoryTransaction alloc] _initWithTimestamp:[NSDate dateWithTimeIntervalSinceReferenceDate:ts] changes:changes transactionNumber:number storeID:[self identifier] bundleID:bundle != NULL ? [NSString stringWithUTF8String:(const char *)bundle] : nil processID:process != NULL ? [NSString stringWithUTF8String:(const char *)process] : nil contextName:contextName != NULL ? [NSString stringWithUTF8String:(const char *)contextName] : nil author:author != NULL ? [NSString stringWithUTF8String:(const char *)author] : nil token:token];
            [token release];
            for(NSPersistentHistoryChange *change in changes)
                [change _setTransaction:transaction];
            [transactions addObject:transaction];
            [transaction release];
            if(number >= nextTransaction)
                nextTransaction = number + 1;
        }
        sqlite3_finalize(statement);
    }
    [self _setLoadedHistoryTransactions:transactions nextTransaction:nextTransaction nextChangeID:nextChange deletedThrough:deletedThrough];
}

- (void)_persistHistoryTransaction:(NSPersistentHistoryTransaction *)transaction {
    if(_database == NULL)
        return;
    BOOL ok = F23Exec(_database, "BEGIN");
    if(ok) {
        sqlite3_stmt *statement = F23Prepare(_database, "INSERT OR REPLACE INTO Z_HISTORY_TX (Z_NUM, Z_TS, Z_BUNDLE, Z_PROCESS, Z_CONTEXT, Z_AUTHOR) VALUES (?, ?, ?, ?, ?, ?)");
        ok = statement != NULL
            && sqlite3_bind_int64(statement, 1, [transaction transactionNumber]) == SQLITE_OK
            && sqlite3_bind_double(statement, 2, [[transaction timestamp] timeIntervalSinceReferenceDate]) == SQLITE_OK
            && sqlite3_bind_text(statement, 3, [[transaction bundleID] UTF8String], -1, SQLITE_TRANSIENT) == SQLITE_OK
            && sqlite3_bind_text(statement, 4, [[transaction processID] UTF8String], -1, SQLITE_TRANSIENT) == SQLITE_OK
            && sqlite3_bind_text(statement, 5, [[transaction contextName] UTF8String], -1, SQLITE_TRANSIENT) == SQLITE_OK
            && sqlite3_bind_text(statement, 6, [[transaction author] UTF8String], -1, SQLITE_TRANSIENT) == SQLITE_OK
            && sqlite3_step(statement) == SQLITE_DONE;
        if(statement != NULL)
            sqlite3_finalize(statement);
    }
    if(ok) {
        for(NSPersistentHistoryChange *change in [transaction changes]) {
            NSMutableArray *names = [NSMutableArray array];
            for(NSPropertyDescription *property in [change updatedProperties])
                [names addObject:[property name]];
            [names sortUsingSelector:@selector(compare:)];
            NSData *updatedData = [names count] ? [NSPropertyListSerialization dataWithPropertyList:names format:NSPropertyListBinaryFormat_v1_0 options:0 error:NULL] : nil;
            NSData *tombstoneData = nil;
            if([change tombstone] != nil) {
                tombstoneData = [NSPropertyListSerialization dataWithPropertyList:[change tombstone] format:NSPropertyListBinaryFormat_v1_0 options:0 error:NULL];
                if(tombstoneData == nil) {
                    @try {
                        tombstoneData = [NSKeyedArchiver archivedDataWithRootObject:[change tombstone] requiringSecureCoding:YES error:NULL];
                    } @catch(id exception) {
                        tombstoneData = nil;
                    }
                }
            }
            sqlite3_stmt *statement = F23Prepare(_database, "INSERT OR REPLACE INTO Z_HISTORY_CH (Z_ID, Z_TX, Z_TYPE, Z_ENTITY, Z_REFERENCE, Z_UPDATED, Z_TOMBSTONE) VALUES (?, ?, ?, ?, ?, ?, ?)");
            NSString *reference = [NSString stringWithFormat:@"%@", [[change changedObjectID] referenceObject]];
            ok = statement != NULL
                && sqlite3_bind_int64(statement, 1, [change changeID]) == SQLITE_OK
                && sqlite3_bind_int64(statement, 2, [transaction transactionNumber]) == SQLITE_OK
                && sqlite3_bind_int(statement, 3, (int)[change changeType]) == SQLITE_OK
                && sqlite3_bind_text(statement, 4, [[[[change changedObjectID] entity] name] UTF8String], -1, SQLITE_TRANSIENT) == SQLITE_OK
                && sqlite3_bind_text(statement, 5, [reference UTF8String], -1, SQLITE_TRANSIENT) == SQLITE_OK
                && (updatedData != nil ? sqlite3_bind_blob(statement, 6, [updatedData bytes], [updatedData length], SQLITE_TRANSIENT) : sqlite3_bind_null(statement, 6)) == SQLITE_OK
                && (tombstoneData != nil ? sqlite3_bind_blob(statement, 7, [tombstoneData bytes], [tombstoneData length], SQLITE_TRANSIENT) : sqlite3_bind_null(statement, 7)) == SQLITE_OK
                && sqlite3_step(statement) == SQLITE_DONE;
            if(statement != NULL)
                sqlite3_finalize(statement);
            if(!ok)
                break;
        }
    }
    if(ok) {
        sqlite3_stmt *statement = F23Prepare(_database, "INSERT OR REPLACE INTO Z_HISTORY_STATE (Z_KEY, Z_VALUE) VALUES ('txnext', ?)");
        ok = statement != NULL && sqlite3_bind_int64(statement, 1, _nextHistoryTransactionNumber) == SQLITE_OK && sqlite3_step(statement) == SQLITE_DONE;
        if(statement != NULL)
            sqlite3_finalize(statement);
    }
    if(ok) {
        sqlite3_stmt *statement = F23Prepare(_database, "INSERT OR REPLACE INTO Z_HISTORY_STATE (Z_KEY, Z_VALUE) VALUES ('chnext', ?)");
        ok = statement != NULL && sqlite3_bind_int64(statement, 1, _nextHistoryChangeID) == SQLITE_OK && sqlite3_step(statement) == SQLITE_DONE;
        if(statement != NULL)
            sqlite3_finalize(statement);
    }
    if(ok)
        ok = F23Exec(_database, "COMMIT");
    else
        F23Exec(_database, "ROLLBACK");
}

- (void)_persistHistoryDeletionBeforeNumber:(int64_t)number beforeDate:(NSDate *)date deletedThrough:(int64_t)deletedThrough {
    if(_database == NULL)
        return;
    const char *condition = date != nil ? "Z_TS < ?" : "Z_NUM < ?";
    char sql[256];
    BOOL ok = F23Exec(_database, "BEGIN");
    if(ok) {
        snprintf(sql, sizeof(sql), "DELETE FROM Z_HISTORY_CH WHERE Z_TX IN (SELECT Z_NUM FROM Z_HISTORY_TX WHERE %s)", condition);
        sqlite3_stmt *statement = F23Prepare(_database, sql);
        ok = statement != NULL && (date != nil ? sqlite3_bind_double(statement, 1, [date timeIntervalSinceReferenceDate]) : sqlite3_bind_int64(statement, 1, number)) == SQLITE_OK && sqlite3_step(statement) == SQLITE_DONE;
        if(statement != NULL)
            sqlite3_finalize(statement);
    }
    if(ok) {
        snprintf(sql, sizeof(sql), "DELETE FROM Z_HISTORY_TX WHERE %s", condition);
        sqlite3_stmt *statement = F23Prepare(_database, sql);
        ok = statement != NULL && (date != nil ? sqlite3_bind_double(statement, 1, [date timeIntervalSinceReferenceDate]) : sqlite3_bind_int64(statement, 1, number)) == SQLITE_OK && sqlite3_step(statement) == SQLITE_DONE;
        if(statement != NULL)
            sqlite3_finalize(statement);
    }
    if(ok) {
        sqlite3_stmt *statement = F23Prepare(_database, "INSERT OR REPLACE INTO Z_HISTORY_STATE (Z_KEY, Z_VALUE) VALUES ('delthrough', ?)");
        ok = statement != NULL && sqlite3_bind_int64(statement, 1, deletedThrough) == SQLITE_OK && sqlite3_step(statement) == SQLITE_DONE;
        if(statement != NULL)
            sqlite3_finalize(statement);
    }
    if(ok)
        ok = F23Exec(_database, "COMMIT");
    else
        F23Exec(_database, "ROLLBACK");
}

@end
