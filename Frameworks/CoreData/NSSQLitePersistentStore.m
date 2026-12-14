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
#import <Foundation/NSArray.h>
#import <Foundation/NSData.h>
#import <Foundation/NSDictionary.h>
#import <Foundation/NSFileManager.h>
#import <Foundation/NSPropertyList.h>
#import <Foundation/NSSet.h>
#import <Foundation/NSString.h>
#import <Foundation/NSURL.h>
#include <sqlite3.h>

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
    return F23Exec(database, "CREATE TABLE IF NOT EXISTS Z_METADATA (Z_KEY TEXT PRIMARY KEY, Z_VALUE BLOB)")
        && F23Exec(database, "CREATE TABLE IF NOT EXISTS Z_OBJECT (Z_ENTITY TEXT NOT NULL, Z_REFERENCE TEXT NOT NULL, Z_DATA BLOB, PRIMARY KEY (Z_ENTITY, Z_REFERENCE))")
        && F23Exec(database, "CREATE TABLE IF NOT EXISTS Z_PRIMARYKEY (Z_ENTITY TEXT PRIMARY KEY, Z_NEXT INTEGER)");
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
        metadata=[NSDictionary dictionaryWithObjectsAndKeys:
                 [self identifier], NSStoreUUIDKey,
                 NSSQLiteStoreType, NSStoreTypeKey, nil];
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

-(BOOL)load:(NSError **)error {
    NSManagedObjectModel  *model=[[self persistentStoreCoordinator] managedObjectModel];
    NSMutableDictionary   *nodesByKey=[NSMutableDictionary dictionary];
    NSMutableArray        *rows=[NSMutableArray array];
    sqlite3_stmt          *statement=F23Prepare(_database, "SELECT Z_ENTITY, Z_REFERENCE, Z_DATA FROM Z_OBJECT");

    if(statement == NULL)
        return NO;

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

@end
