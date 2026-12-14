/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreData/NSPersistentStoreDescription.h>
#import <CoreData/NSPersistentContainer.h>
#import <CoreData/NSPersistentStoreCoordinator.h>
#import <CoreData/NSManagedObjectContext.h>
#import <CoreData/NSManagedObjectModel.h>
#import <Foundation/NSPathUtilities.h>
#import <Foundation/NSProcessInfo.h>

@implementation NSPersistentStoreDescription

+ (instancetype)persistentStoreDescriptionWithURL:(NSURL *)URL {
    return [[[self alloc] initWithURL:URL] autorelease];
}

- (instancetype)initWithURL:(NSURL *)url {
    _URL = [url copy];
    _type = [NSSQLiteStoreType copy];
    _options = [[NSMutableDictionary alloc] init];
    _sqlitePragmas = [[NSMutableDictionary alloc] init];
    _timeout = 0;
    _shouldMigrateStoreAutomatically = YES;
    _shouldInferMappingModelAutomatically = YES;
    return self;
}

- (void)dealloc {
    [_type release];
    [_configuration release];
    [_URL release];
    [_options release];
    [_sqlitePragmas release];
    [super dealloc];
}

- (NSString *)type { return _type; }
- (NSString *)configuration { return _configuration; }
- (NSURL *)URL { return _URL; }
- (NSDictionary *)options { return _options; }
- (BOOL)isReadOnly { return _readOnly; }
- (NSTimeInterval)timeout { return _timeout; }
- (NSDictionary *)sqlitePragmas { return _sqlitePragmas; }
- (BOOL)shouldAddStoreAsynchronously { return _shouldAddStoreAsynchronously; }
- (BOOL)shouldMigrateStoreAutomatically { return _shouldMigrateStoreAutomatically; }
- (BOOL)shouldInferMappingModelAutomatically { return _shouldInferMappingModelAutomatically; }

- (void)setType:(NSString *)value { value=[value copy]; [_type release]; _type=value; }
- (void)setConfiguration:(NSString *)value { value=[value copy]; [_configuration release]; _configuration=value; }
- (void)setURL:(NSURL *)value { value=[value copy]; [_URL release]; _URL=value; }
- (void)setReadOnly:(BOOL)value { _readOnly=value; }
- (void)setTimeout:(NSTimeInterval)value { _timeout=value; }
- (void)setShouldAddStoreAsynchronously:(BOOL)value { _shouldAddStoreAsynchronously=value; }
- (void)setShouldMigrateStoreAutomatically:(BOOL)value { _shouldMigrateStoreAutomatically=value; }
- (void)setShouldInferMappingModelAutomatically:(BOOL)value { _shouldInferMappingModelAutomatically=value; }

- (void)setOption:(id)option forKey:(NSString *)key {
    if(option == nil)
        [_options removeObjectForKey:key];
    else
        [_options setObject:option forKey:key];
}

- (void)setValue:(id)value forPragmaNamed:(NSString *)name {
    if(value == nil)
        [_sqlitePragmas removeObjectForKey:name];
    else
        [_sqlitePragmas setObject:value forKey:name];
}

@end

@implementation NSPersistentContainer

+ (instancetype)persistentContainerWithName:(NSString *)name {
    return [[[self alloc] initWithName:name] autorelease];
}

+ (instancetype)persistentContainerWithName:(NSString *)name managedObjectModel:(NSManagedObjectModel *)model {
    return [[[self alloc] initWithName:name managedObjectModel:model] autorelease];
}

- (instancetype)initWithName:(NSString *)name {
    return [self initWithName:name managedObjectModel:[[[NSManagedObjectModel alloc] init] autorelease]];
}

- (instancetype)initWithName:(NSString *)name managedObjectModel:(NSManagedObjectModel *)model {
    _name = [name copy];
    _managedObjectModel = [model retain];

    NSString *applicationSupport = [NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES) objectAtIndex:0];
    NSString *directory = [applicationSupport stringByAppendingPathComponent:[[NSProcessInfo processInfo] processName]];
    NSURL *url = [NSURL fileURLWithPath:[[directory stringByAppendingPathComponent:name] stringByAppendingPathExtension:@"sqlite"]];
    NSPersistentStoreDescription *description = [NSPersistentStoreDescription persistentStoreDescriptionWithURL:url];

    _persistentStoreDescriptions = [[NSArray alloc] initWithObjects:description, nil];
    return self;
}

- (void)dealloc {
    [_name release];
    [_managedObjectModel release];
    [_viewContext release];
    [_persistentStoreDescriptions release];
    [super dealloc];
}

- (NSString *)name { return _name; }
- (NSManagedObjectModel *)managedObjectModel { return _managedObjectModel; }
- (NSArray *)persistentStoreDescriptions { return _persistentStoreDescriptions; }

- (void)setPersistentStoreDescriptions:(NSArray *)value {
    value = [value copy];
    [_persistentStoreDescriptions release];
    _persistentStoreDescriptions = value;
}

- (NSManagedObjectContext *)viewContext {
    if(_viewContext == nil) {
        NSPersistentStoreCoordinator *coordinator = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:_managedObjectModel];

        _viewContext = [[NSManagedObjectContext alloc] init];
        [_viewContext setPersistentStoreCoordinator:coordinator];
        [coordinator release];
    }
    return _viewContext;
}

- (void)loadPersistentStoresWithCompletionHandler:(void (^)(NSPersistentStoreDescription *description, NSError *error))block {
    NSPersistentStoreCoordinator *coordinator = [[self viewContext] persistentStoreCoordinator];

    for(NSPersistentStoreDescription *description in _persistentStoreDescriptions) {
        NSMutableDictionary *options = [NSMutableDictionary dictionaryWithDictionary:[description options]];

        if([description shouldMigrateStoreAutomatically])
            [options setObject:[NSNumber numberWithBool:YES] forKey:NSMigratePersistentStoresAutomaticallyOption];
        if([description shouldInferMappingModelAutomatically])
            [options setObject:[NSNumber numberWithBool:YES] forKey:NSInferMappingModelAutomaticallyOption];

        NSError *error = nil;

        [coordinator addPersistentStoreWithType:[description type] configuration:[description configuration]
                                     URL:[description URL] options:options error:&error];

        if(block != nil)
            block(description, error);
    }
}

- (NSManagedObjectContext *)newBackgroundContext {
    NSManagedObjectContext *result = [[NSManagedObjectContext alloc] init];

    [result setPersistentStoreCoordinator:[[self viewContext] persistentStoreCoordinator]];
    return result;
}

- (void)performBackgroundTask:(void (^)(NSManagedObjectContext *context))block {
    NSManagedObjectContext *context = [self newBackgroundContext];

    block(context);
    [context release];
}

@end
