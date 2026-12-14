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
    self = [super init];
    if (self) {
        _URL = [url copy];
        _type = [NSSQLiteStoreType copy];
        _options = [[NSMutableDictionary alloc] init];
        [self setShouldMigrateStoreAutomatically:YES];
        [self setShouldInferMappingModelAutomatically:YES];
    }
    return self;
}

- (void)dealloc {
    [_type release];
    [_configuration release];
    [_URL release];
    [_options release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    NSPersistentStoreDescription *copy = [[[self class] allocWithZone:zone] initWithURL:_URL];

    [copy setType:_type];
    [copy setConfiguration:_configuration];
    [copy->_options release];
    copy->_options = [_options mutableCopy];

    NSDictionary *pragmas = [_options objectForKey:NSSQLitePragmasOption];
    if (pragmas != nil)
        [copy->_options setObject:[[pragmas mutableCopy] autorelease] forKey:NSSQLitePragmasOption];
    return copy;
}

- (NSString *)type { return _type; }
- (NSString *)configuration { return _configuration; }
- (NSURL *)URL { return _URL; }
- (NSDictionary *)options { return _options; }

- (BOOL)isReadOnly {
    return [[_options objectForKey:NSReadOnlyPersistentStoreOption] boolValue];
}

- (NSTimeInterval)timeout {
    NSNumber *value = [_options objectForKey:NSPersistentStoreTimeoutOption];

    return value != nil ? [value doubleValue] : 240;
}

- (NSDictionary *)sqlitePragmas {
    NSDictionary *pragmas = [_options objectForKey:NSSQLitePragmasOption];

    return pragmas != nil ? pragmas : [NSDictionary dictionary];
}

- (BOOL)shouldAddStoreAsynchronously {
    return [[_options objectForKey:@"NSAddStoreAsynchronouslyOption"] boolValue];
}

- (BOOL)shouldMigrateStoreAutomatically {
    return [[_options objectForKey:NSMigratePersistentStoresAutomaticallyOption] boolValue];
}

- (BOOL)shouldInferMappingModelAutomatically {
    return [[_options objectForKey:NSInferMappingModelAutomaticallyOption] boolValue];
}

- (void)setType:(NSString *)value { value=[value copy]; [_type release]; _type=value; }
- (void)setConfiguration:(NSString *)value { value=[value copy]; [_configuration release]; _configuration=value; }
- (void)setURL:(NSURL *)value { value=[value copy]; [_URL release]; _URL=value; }

- (void)setReadOnly:(BOOL)value {
    [_options setObject:[NSNumber numberWithBool:value] forKey:NSReadOnlyPersistentStoreOption];
}

- (void)setTimeout:(NSTimeInterval)value {
    [_options setObject:[NSNumber numberWithDouble:value] forKey:NSPersistentStoreTimeoutOption];
}

- (void)setShouldAddStoreAsynchronously:(BOOL)value {
    [_options setObject:[NSNumber numberWithBool:value] forKey:@"NSAddStoreAsynchronouslyOption"];
}

- (void)setShouldMigrateStoreAutomatically:(BOOL)value {
    [_options setObject:[NSNumber numberWithBool:value] forKey:NSMigratePersistentStoresAutomaticallyOption];
}

- (void)setShouldInferMappingModelAutomatically:(BOOL)value {
    [_options setObject:[NSNumber numberWithBool:value] forKey:NSInferMappingModelAutomaticallyOption];
}

- (void)setOption:(id)option forKey:(NSString *)key {
    if(option == nil)
        [_options removeObjectForKey:key];
    else
        [_options setObject:option forKey:key];
}

- (void)setValue:(id)value forPragmaNamed:(NSString *)name {
    NSMutableDictionary *pragmas = [_options objectForKey:NSSQLitePragmasOption];

    if(pragmas == nil) {
        pragmas = [NSMutableDictionary dictionary];
        [_options setObject:pragmas forKey:NSSQLitePragmasOption];
    }
    if(value == nil)
        [pragmas removeObjectForKey:name];
    else
        [pragmas setObject:value forKey:name];
}

@end

@implementation NSPersistentContainer

+ (instancetype)persistentContainerWithName:(NSString *)name {
    return [[[self alloc] initWithName:name] autorelease];
}

+ (instancetype)persistentContainerWithName:(NSString *)name managedObjectModel:(NSManagedObjectModel *)model {
    return [[[self alloc] initWithName:name managedObjectModel:model] autorelease];
}

+ (NSURL *)defaultDirectoryURL {
    NSArray *paths = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES);
    NSString *base = [paths count] ? [paths objectAtIndex:0] : NSTemporaryDirectory();

    return [NSURL fileURLWithPath:[base stringByAppendingPathComponent:[[NSProcessInfo processInfo] processName]]];
}

- (instancetype)initWithName:(NSString *)name {
    return [self initWithName:name managedObjectModel:[[[NSManagedObjectModel alloc] init] autorelease]];
}

- (instancetype)initWithName:(NSString *)name managedObjectModel:(NSManagedObjectModel *)model {
    _name = [name copy];
    _managedObjectModel = [model retain];

    NSURL *url = [[[self class] defaultDirectoryURL] URLByAppendingPathComponent:[name stringByAppendingPathExtension:@"sqlite"]];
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
- (NSPersistentStoreCoordinator *)persistentStoreCoordinator { return [[self viewContext] persistentStoreCoordinator]; }

- (void)setPersistentStoreDescriptions:(NSArray *)value {
    value = [value copy];
    [_persistentStoreDescriptions release];
    _persistentStoreDescriptions = value;
}

- (NSManagedObjectContext *)viewContext {
    if(_viewContext == nil) {
        NSPersistentStoreCoordinator *coordinator = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:_managedObjectModel];

        _viewContext = [[NSManagedObjectContext alloc] initWithConcurrencyType:NSMainQueueConcurrencyType];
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
    NSManagedObjectContext *result = [[NSManagedObjectContext alloc] initWithConcurrencyType:NSPrivateQueueConcurrencyType];

    [result setPersistentStoreCoordinator:[[self viewContext] persistentStoreCoordinator]];
    return result;
}

- (void)performBackgroundTask:(void (^)(NSManagedObjectContext *context))block {
    NSManagedObjectContext *context = [self newBackgroundContext];

    block(context);
    [context release];
}

@end
