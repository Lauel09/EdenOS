// SPDX-License-Identifier: MPL-2.0
// F66 CoreData differential probe: FRC sections/cache/delegate, container
// concurrency, migration inference, batch requests, persistent history.
#import <Foundation/Foundation.h>
#import <CoreData/CoreData.h>

static int fails = 0;

static void ck(const char *label, BOOL cond) {
    printf("%s %s\n", cond ? "PASS" : "FAIL", label);
    if (!cond) fails++;
}

static void val(const char *label, id v) {
    printf("%s = %s\n", label, v ? [[v description] UTF8String] : "(nil)");
}

static void errval(const char *label, NSError *e) {
    if (!e) { printf("%s = (nil)\n", label); return; }
    printf("%s = %s/%ld\n", label, [[e domain] UTF8String], (long)[e code]);
}

static void runSection(const char *name, void (^body)(void)) {
    @try {
        body();
    } @catch (NSException *ex) {
        printf("SECTION %s EXC %s: %s\n", name, [[ex name] UTF8String], [[ex reason] UTF8String]);
        fails++;
    }
}

static NSAttributeDescription *attr(NSString *name, NSAttributeType t, BOOL opt) {
    NSAttributeDescription *a = [[NSAttributeDescription alloc] init];
    [a setName:name];
    [a setAttributeType:t];
    [a setOptional:opt];
    return [a autorelease];
}

static NSManagedObjectModel *model1(void) {
    NSEntityDescription *p = [[NSEntityDescription alloc] init];
    [p setName:@"Person"];
    [p setManagedObjectClassName:@"NSManagedObject"];
    [p setProperties:@[attr(@"name", NSStringAttributeType, NO),
                       attr(@"age", NSInteger32AttributeType, NO),
                       attr(@"city", NSStringAttributeType, YES)]];
    NSManagedObjectModel *m = [[NSManagedObjectModel alloc] init];
    [m setEntities:@[p]];
    [p release];
    return [m autorelease];
}

static NSManagedObjectModel *model2(void) {
    NSEntityDescription *p = [[NSEntityDescription alloc] init];
    [p setName:@"Person"];
    [p setManagedObjectClassName:@"NSManagedObject"];
    NSAttributeDescription *rank = attr(@"rank", NSInteger32AttributeType, YES);
    [rank setDefaultValue:@7];
    [p setProperties:@[attr(@"name", NSStringAttributeType, NO),
                       attr(@"age", NSInteger32AttributeType, NO),
                       rank]];
    NSEntityDescription *c = [[NSEntityDescription alloc] init];
    [c setName:@"City"];
    [c setManagedObjectClassName:@"NSManagedObject"];
    [c setProperties:@[attr(@"title", NSStringAttributeType, YES)]];
    NSManagedObjectModel *m = [[NSManagedObjectModel alloc] init];
    [m setEntities:@[p, c]];
    [p release]; [c release];
    return [m autorelease];
}

static void insertPerson(NSManagedObjectContext *ctx, NSString *n, int age, NSString *city) {
    NSManagedObject *o = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [o setValue:n forKey:@"name"];
    [o setValue:@(age) forKey:@"age"];
    if (city) [o setValue:city forKey:@"city"];
}

@interface F66Delegate : NSObject <NSFetchedResultsControllerDelegate>
@property int willChange, didChange, objChange, secChange;
@end
@implementation F66Delegate
- (void)controllerWillChangeContent:(NSFetchedResultsController *)c { _willChange++; }
- (void)controllerDidChangeContent:(NSFetchedResultsController *)c { _didChange++; }
- (void)controller:(NSFetchedResultsController *)c didChangeObject:(id)o atIndexPath:(NSIndexPath *)ip forChangeType:(NSFetchedResultsChangeType)t newIndexPath:(NSIndexPath *)nip { _objChange++; }
- (void)controller:(NSFetchedResultsController *)c didChangeSection:(id)s atIndex:(NSUInteger)i forChangeType:(NSFetchedResultsChangeType)t { _secChange++; }
@end

@interface F66TitleDelegate : NSObject <NSFetchedResultsControllerDelegate>
@end
@implementation F66TitleDelegate
- (NSString *)controller:(NSFetchedResultsController *)c sectionIndexTitleForSectionName:(NSString *)name {
    return [name uppercaseString];
}
@end

int main(void) {
    @autoreleasepool {
        val("enum.entityMapping.transform", @(NSTransformEntityMappingType));
        val("enum.entityMapping.add", @(NSAddEntityMappingType));
        val("enum.merge.objectTrump", @(NSMergeByPropertyObjectTrumpMergePolicyType));
        val("enum.merge.storeTrump", @(NSMergeByPropertyStoreTrumpMergePolicyType));
        val("enum.frc.insert", @(NSFetchedResultsChangeInsert));
        val("enum.frc.update", @(NSFetchedResultsChangeUpdate));

        runSection("entity-hierarchy", ^{
            NSEntityDescription *p = [[NSEntityDescription alloc] init];
            [p setName:@"P"];
            NSEntityDescription *c = [[NSEntityDescription alloc] init];
            [c setName:@"C"];
            NSEntityDescription *g = [[NSEntityDescription alloc] init];
            [g setName:@"G"];
            [p setSubentities:@[c]];
            [c setSubentities:@[g]];
            printf("entity.kind %d%d%d %d%d%d %d%d%d\n",
                [p isKindOfEntity:p], [p isKindOfEntity:c], [p isKindOfEntity:g],
                [c isKindOfEntity:p], [c isKindOfEntity:c], [c isKindOfEntity:g],
                [g isKindOfEntity:p], [g isKindOfEntity:c], [g isKindOfEntity:g]);
            val("entity.p.subentities", @([[p subentities] count]));
            val("entity.g.superentity", [[g superentity] name]);
        });

        runSection("frc", ^{
            NSError *err = nil;
            NSPersistentStoreCoordinator *coord = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model1()];
            [coord addPersistentStoreWithType:NSInMemoryStoreType configuration:nil URL:nil options:nil error:&err];
            NSManagedObjectContext *ctx = [[NSManagedObjectContext alloc] init];
            [ctx setPersistentStoreCoordinator:coord];

            NSFetchRequest *fr = [NSFetchRequest fetchRequestWithEntityName:@"Person"];
            [fr setSortDescriptors:@[[NSSortDescriptor sortDescriptorWithKey:@"city" ascending:YES],
                                     [NSSortDescriptor sortDescriptorWithKey:@"name" ascending:YES]]];
            NSFetchedResultsController *empty = [[NSFetchedResultsController alloc] initWithFetchRequest:fr managedObjectContext:ctx sectionNameKeyPath:nil cacheName:nil];
            val("frc.empty.perform", @([empty performFetch:&err]));
            val("frc.empty.fetched", @([[empty fetchedObjects] count]));
            val("frc.empty.sections", @([[empty sections] count]));
            if ([[empty sections] count]) {
                id<NSFetchedResultsSectionInfo> s0 = [[empty sections] objectAtIndex:0];
                val("frc.empty.section0.name", [s0 name]);
                val("frc.empty.section0.count", @([s0 numberOfObjects]));
                val("frc.empty.section0.indexTitle", [s0 indexTitle]);
            }
            val("frc.empty.indexTitles", [empty sectionIndexTitles]);
            [empty release];

            NSFetchedResultsController *emptyKey = [[NSFetchedResultsController alloc] initWithFetchRequest:fr managedObjectContext:ctx sectionNameKeyPath:@"city" cacheName:nil];
            val("frc.emptykey.perform", @([emptyKey performFetch:&err]));
            val("frc.emptykey.sections", @([[emptyKey sections] count]));
            [emptyKey release];

            insertPerson(ctx, @"alice", 31, @"paris");
            insertPerson(ctx, @"bob", 25, @"tokyo");
            insertPerson(ctx, @"carol", 42, @"paris");
            insertPerson(ctx, @"dave", 25, @"lima");
            [ctx save:&err];

            NSFetchedResultsController *frc = [[NSFetchedResultsController alloc] initWithFetchRequest:fr managedObjectContext:ctx sectionNameKeyPath:@"city" cacheName:nil];
            F66Delegate *del = [[F66Delegate alloc] init];
            [frc setDelegate:del];
            val("frc.perform", @([frc performFetch:&err]));
            val("frc.sections", @([[frc sections] count]));
            for (id<NSFetchedResultsSectionInfo> s in [frc sections])
                printf("frc.sec %s idx=%s n=%lu\n", [[s name] UTF8String], [[s indexTitle] UTF8String], (unsigned long)[s numberOfObjects]);
            val("frc.titles", [frc sectionIndexTitles]);
            val("frc.secForTitle.L", @([frc sectionForSectionIndexTitle:@"L" atIndex:0]));
            val("frc.secForTitle.P", @([frc sectionForSectionIndexTitle:@"P" atIndex:1]));
            val("frc.secForTitle.T", @([frc sectionForSectionIndexTitle:@"T" atIndex:2]));
            BOOL zraised = NO;
            @try { [frc sectionForSectionIndexTitle:@"zzz" atIndex:0]; } @catch (NSException *e) { zraised = YES; }
            val("frc.secForTitle.zzz.raises", @(zraised));
            F66TitleDelegate *tdel = [[F66TitleDelegate alloc] init];
            [frc setDelegate:tdel];
            [frc performFetch:&err];
            val("frc.titles.delegate", [frc sectionIndexTitles]);
            [frc setDelegate:del];
            val("frc.titles.afterDelegateChange", [frc sectionIndexTitles]);
            [tdel release];
            NSManagedObject *bob = [[[frc fetchedObjects] filteredArrayUsingPredicate:[NSPredicate predicateWithFormat:@"name == %@", @"bob"]] objectAtIndex:0];
            NSIndexPath *bobPath = [frc indexPathForObject:bob];
            printf("frc.idxPath.bob %lu-%lu\n", (unsigned long)[bobPath indexAtPosition:0], (unsigned long)[bobPath indexAtPosition:1]);
            val("frc.objAt.0.0", [[frc objectAtIndexPath:[NSIndexPath indexPathWithIndexes:(NSUInteger[]){0,0} length:2]] valueForKey:@"name"]);
            insertPerson(ctx, @"erin", 20, @"paris");
            [ctx save:&err];
            printf("frc.delegate will=%d did=%d obj=%d sec=%d\n", del.willChange, del.didChange, del.objChange, del.secChange);

            insertPerson(ctx, @"pending", 1, @"paris");
            [frc performFetch:&err];
            val("frc.pending.count", @([[frc fetchedObjects] count]));
            [frc release];
            [del release];

            NSFetchedResultsController *c1 = [[NSFetchedResultsController alloc] initWithFetchRequest:fr managedObjectContext:ctx sectionNameKeyPath:@"city" cacheName:@"F66cache"];
            val("frc.cache.fetch1", @([c1 performFetch:&err]));
            insertPerson(ctx, @"cached", 5, @"paris");
            [ctx save:&err];
            NSFetchedResultsController *c2 = [[NSFetchedResultsController alloc] initWithFetchRequest:fr managedObjectContext:ctx sectionNameKeyPath:@"city" cacheName:@"F66cache"];
            val("frc.cache.fetch2", @([c2 performFetch:&err]));
            val("frc.cache.count", @([[c2 fetchedObjects] count]));
            val("frc.cache.sections", @([[c2 sections] count]));
            [NSFetchedResultsController deleteCacheWithName:@"F66cache"];
            [c1 release]; [c2 release];
        });

        runSection("container", ^{
            NSPersistentContainer *pc = [NSPersistentContainer persistentContainerWithName:@"Probe" managedObjectModel:model1()];
            val("pc.view.concurrency", @([[pc viewContext] concurrencyType]));
            val("pc.bg.concurrency", @([[pc newBackgroundContext] concurrencyType]));
            NSPersistentStoreDescription *d0 = [[pc persistentStoreDescriptions] objectAtIndex:0];
            val("pc.desc0.type", [d0 type]);
            val("pc.desc0.url.last", [[d0 URL] lastPathComponent]);
            val("pc.desc0.async", @([d0 shouldAddStoreAsynchronously]));
            val("pc.desc0.timeout", @([d0 timeout]));
        });

        runSection("migration", ^{
            NSError *err = nil;
            NSString *src = [NSTemporaryDirectory() stringByAppendingPathComponent:@"F66mig-src.sqlite"];
            NSString *dst = [NSTemporaryDirectory() stringByAppendingPathComponent:@"F66mig-dst.sqlite"];
            [[NSFileManager defaultManager] removeItemAtPath:src error:NULL];
            [[NSFileManager defaultManager] removeItemAtPath:dst error:NULL];
            NSManagedObjectModel *m1 = model1();
            NSManagedObjectModel *m2 = model2();
            NSPersistentStoreCoordinator *c = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:m1];
            [c addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:[NSURL fileURLWithPath:src] options:nil error:&err];
            NSManagedObjectContext *ctx = [[NSManagedObjectContext alloc] init];
            [ctx setPersistentStoreCoordinator:c];
            insertPerson(ctx, @"mig1", 10, @"x");
            insertPerson(ctx, @"mig2", 20, @"y");
            [ctx save:&err];
            NSMappingModel *mm = [NSMappingModel inferredMappingModelForSourceModel:m1 destinationModel:m2 error:&err];
            val("mig.inferred", @(mm != nil));
            errval("mig.inferred.err", err);
            if (mm) {
                NSArray *mapNames = [[[mm entityMappings] valueForKey:@"name"] sortedArrayUsingSelector:@selector(compare:)];
                for (NSString *mapName in mapNames) {
                    NSEntityMapping *em = [[mm entityMappingsByName] objectForKey:mapName];
                    printf("mig.map %s type=%lu\n", [[em name] UTF8String], (unsigned long)[em mappingType]);
                }
                NSMigrationManager *mgr = [[NSMigrationManager alloc] initWithSourceModel:m1 destinationModel:m2];
                val("mig.migrate", @([mgr migrateStoreFromURL:[NSURL fileURLWithPath:src] type:NSSQLiteStoreType options:nil withMappingModel:mm toDestinationURL:[NSURL fileURLWithPath:dst] destinationType:NSSQLiteStoreType destinationOptions:nil error:&err]));
                errval("mig.migrate.err", err);
                val("mig.progress", @([mgr migrationProgress]));
                val("mig.current", [[mgr currentEntityMapping] name]);
                val("mig.mappingModel", [mgr mappingModel] ? @"set" : @"nil");
                val("mig.srcCtx", [mgr sourceContext] ? @"set" : @"nil");
                val("mig.dstCtx", [mgr destinationContext] ? @"set" : @"nil");
                NSPersistentStoreCoordinator *c2 = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:m2];
                [c2 addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:[NSURL fileURLWithPath:dst] options:nil error:&err];
                NSManagedObjectContext *ctx2 = [[NSManagedObjectContext alloc] init];
                [ctx2 setPersistentStoreCoordinator:c2];
                NSFetchRequest *fr = [NSFetchRequest fetchRequestWithEntityName:@"Person"];
                [fr setSortDescriptors:@[[NSSortDescriptor sortDescriptorWithKey:@"name" ascending:YES]]];
                NSArray *rows = [ctx2 executeFetchRequest:fr error:&err];
                val("mig.dst.count", @([rows count]));
                for (NSManagedObject *o in rows)
                    printf("mig.dst %s age=%s rank=%s\n", [[o valueForKey:@"name"] UTF8String], [[[o valueForKey:@"age"] description] UTF8String], [[[o valueForKey:@"rank"] description] UTF8String]);
                [mgr release];
            }
            [[NSFileManager defaultManager] removeItemAtPath:src error:NULL];
            [[NSFileManager defaultManager] removeItemAtPath:dst error:NULL];
        });

        runSection("batch", ^{
            NSError *err = nil;
            NSString *p = [NSTemporaryDirectory() stringByAppendingPathComponent:@"F66batch.sqlite"];
            [[NSFileManager defaultManager] removeItemAtPath:p error:NULL];
            NSPersistentStoreCoordinator *c = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model1()];
            [c addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:[NSURL fileURLWithPath:p] options:nil error:&err];
            NSManagedObjectContext *ctx = [[NSManagedObjectContext alloc] init];
            [ctx setPersistentStoreCoordinator:c];
            insertPerson(ctx, @"b1", 10, @"x");
            insertPerson(ctx, @"b2", 20, @"x");
            insertPerson(ctx, @"b3", 30, @"y");
            [ctx save:&err];

            NSBatchUpdateRequest *bu = [NSBatchUpdateRequest batchUpdateRequestWithEntityName:@"Person"];
            [bu setPropertiesToUpdate:@{@"age": @99}];
            [bu setPredicate:[NSPredicate predicateWithFormat:@"city == %@", @"x"]];
            [bu setResultType:NSUpdatedObjectsCountResultType];
            NSBatchUpdateResult *bur = [ctx executeRequest:bu error:&err];
            val("batch.up.resultType", @([bur resultType]));
            val("batch.up.count", [bur result]);
            errval("batch.up.err", err);

            NSBatchUpdateRequest *bu2 = [NSBatchUpdateRequest batchUpdateRequestWithEntityName:@"Person"];
            [bu2 setPropertiesToUpdate:@{@"age": @7}];
            [bu2 setResultType:NSUpdatedObjectIDsResultType];
            NSBatchUpdateResult *bur2 = [ctx executeRequest:bu2 error:&err];
            val("batch.up2.resultType", @([bur2 resultType]));
            val("batch.up2.ids", @([[bur2 result] count]));

            NSBatchDeleteRequest *bd = [[NSBatchDeleteRequest alloc] initWithFetchRequest:[NSFetchRequest fetchRequestWithEntityName:@"Person"]];
            [bd setResultType:NSBatchDeleteResultTypeCount];
            NSBatchDeleteResult *bdr = [ctx executeRequest:bd error:&err];
            val("batch.del.resultType", @([bdr resultType]));
            val("batch.del.count", [bdr result]);
            NSFetchRequest *fr = [NSFetchRequest fetchRequestWithEntityName:@"Person"];
            val("batch.del.after", @([ctx countForFetchRequest:fr error:&err]));
            [[NSFileManager defaultManager] removeItemAtPath:p error:NULL];
        });

        runSection("history", ^{
            NSError *err = nil;
            NSString *p = [NSTemporaryDirectory() stringByAppendingPathComponent:@"F66hist.sqlite"];
            [[NSFileManager defaultManager] removeItemAtPath:p error:NULL];
            NSDictionary *opts = [NSDictionary dictionaryWithObject:@YES forKey:NSPersistentHistoryTrackingKey];
            NSPersistentStoreCoordinator *hc = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model1()];
            [hc addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:[NSURL fileURLWithPath:p] options:opts error:&err];
            NSManagedObjectContext *hctx = [[NSManagedObjectContext alloc] init];
            [hctx setPersistentStoreCoordinator:hc];
            insertPerson(hctx, @"h1", 10, @"x");
            [hctx save:&err];
            insertPerson(hctx, @"h2", 20, @"x");
            [hctx save:&err];
            NSPersistentHistoryChangeRequest *r1 = [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:nil];
            NSPersistentHistoryResult *res1 = [hctx executeRequest:r1 error:&err];
            NSArray *t1 = [res1 result];
            val("hist.txns", @([t1 count]));
            NSPersistentHistoryToken *tok = [[t1 lastObject] token];
            val("hist.token", @(tok != nil));
            NSPersistentHistoryChangeRequest *r2 = [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tok];
            val("hist.after.count", @([[[hctx executeRequest:r2 error:&err] result] count]));
            NSPersistentHistoryChangeRequest *r3 = [NSPersistentHistoryChangeRequest fetchHistoryAfterDate:[NSDate dateWithTimeIntervalSince1970:0]];
            val("hist.afterdate.count", @([[[hctx executeRequest:r3 error:&err] result] count]));
            NSPersistentHistoryChangeRequest *del = [NSPersistentHistoryChangeRequest deleteHistoryBeforeToken:tok];
            id delres = [hctx executeRequest:del error:&err];
            val("hist.del.class", NSStringFromClass([delres class]));
            val("hist.del.result", [delres result]);
            val("hist.del.type", @([delres resultType]));
            errval("hist.del.err", err);
            NSPersistentHistoryChangeRequest *r5 = [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:nil];
            val("hist.after.del.count", @([[[hctx executeRequest:r5 error:&err] result] count]));
            [[NSFileManager defaultManager] removeItemAtPath:p error:NULL];
        });

        runSection("batch-insert", ^{
            NSError *err = nil;
            NSString *p = [NSTemporaryDirectory() stringByAppendingPathComponent:@"F66binsert.sqlite"];
            [[NSFileManager defaultManager] removeItemAtPath:p error:NULL];
            NSPersistentStoreCoordinator *c = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model1()];
            [c addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:[NSURL fileURLWithPath:p] options:nil error:&err];
            NSManagedObjectContext *ctx = [[NSManagedObjectContext alloc] init];
            [ctx setPersistentStoreCoordinator:c];
            NSBatchInsertRequest *bi = [NSBatchInsertRequest batchInsertRequestWithEntityName:@"Person" objects:@[@{@"name": @"i1", @"age": @1, @"city": @"x"}, @{@"name": @"i2", @"age": @2, @"city": @"y"}]];
            [bi setResultType:NSBatchInsertRequestResultTypeCount];
            NSBatchInsertResult *bir = [ctx executeRequest:bi error:&err];
            val("batch.ins.resultType", @([bir resultType]));
            val("batch.ins.count", [bir result]);
            errval("batch.ins.err", err);
            NSBatchInsertRequest *bi2 = [NSBatchInsertRequest batchInsertRequestWithEntityName:@"Person" objects:@[@{@"name": @"i3", @"age": @3}]];
            [bi2 setResultType:NSBatchInsertRequestResultTypeObjectIDs];
            NSBatchInsertResult *bir2 = [ctx executeRequest:bi2 error:&err];
            val("batch.ins2.resultType", @([bir2 resultType]));
            val("batch.ins2.ids", @([[bir2 result] count]));
            NSFetchRequest *fr = [NSFetchRequest fetchRequestWithEntityName:@"Person"];
            val("batch.ins.fetch", @([ctx countForFetchRequest:fr error:&err]));
            NSBatchInsertRequest *cm = [NSBatchInsertRequest batchInsertRequestWithEntityName:@"Person" objects:@[@{@"name": @"i4"}]];
            val("batch.ins.cm.objects", @([[cm objectsToInsert] count]));
            val("batch.ins.cm.dictHandler", [cm dictionaryHandler] ? @"set" : @"nil");
            NSBatchInsertRequest *hd = [NSBatchInsertRequest batchInsertRequestWithEntityName:@"Person" dictionaryHandler:^BOOL(NSMutableDictionary *o) { return NO; }];
            val("batch.ins.handler.dict", [hd dictionaryHandler] ? @"set" : @"nil");
            val("batch.ins.handler.man", [hd managedObjectHandler] ? @"set" : @"nil");
            [[NSFileManager defaultManager] removeItemAtPath:p error:NULL];
        });

        runSection("async-fetch", ^{
            NSError *err = nil;
            NSPersistentStoreCoordinator *c = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model1()];
            [c addPersistentStoreWithType:NSInMemoryStoreType configuration:nil URL:nil options:nil error:&err];
            NSManagedObjectContext *ctx = [[NSManagedObjectContext alloc] initWithConcurrencyType:NSPrivateQueueConcurrencyType];
            [ctx setPersistentStoreCoordinator:c];
            insertPerson(ctx, @"a1", 1, @"x");
            insertPerson(ctx, @"a2", 2, @"x");
            [ctx save:&err];
            __block BOOL done = NO;
            __block NSUInteger finalCount = 0;
            NSFetchRequest *fr = [NSFetchRequest fetchRequestWithEntityName:@"Person"];
            NSAsynchronousFetchRequest *af = [[NSAsynchronousFetchRequest alloc] initWithFetchRequest:fr completionBlock:^(NSAsynchronousFetchResult *r) {
                finalCount = [[r finalResult] count];
                done = YES;
            }];
            id ar = [ctx executeRequest:af error:&err];
            val("async.result.class", NSStringFromClass([ar class]));
            [NSThread sleepForTimeInterval:0.5];
            val("async.done", @(done));
            val("async.final", @(finalCount));
            [af release];
            BOOL raised = NO;
            NSManagedObjectContext *confinement = [[NSManagedObjectContext alloc] init];
            [confinement setPersistentStoreCoordinator:c];
            NSAsynchronousFetchRequest *af2 = [[NSAsynchronousFetchRequest alloc] initWithFetchRequest:fr completionBlock:nil];
            @try { [confinement executeRequest:af2 error:&err]; } @catch (NSException *e) { raised = [[e name] isEqual:NSInvalidArgumentException]; }
            val("async.confinement.raises", @(raised));
        });

        runSection("merge", ^{
            NSError *err = nil;
            NSPersistentStoreCoordinator *c = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model1()];
            [c addPersistentStoreWithType:NSInMemoryStoreType configuration:nil URL:nil options:nil error:&err];
            NSManagedObjectContext *seed = [[NSManagedObjectContext alloc] init];
            [seed setPersistentStoreCoordinator:c];
            insertPerson(seed, @"m", 1, @"x");
            [seed save:&err];
            NSFetchRequest *fr = [NSFetchRequest fetchRequestWithEntityName:@"Person"];
            NSManagedObjectID *oid = [[[[seed executeFetchRequest:fr error:&err] objectAtIndex:0] objectID] retain];
            NSManagedObjectContext *a = [[NSManagedObjectContext alloc] init];
            [a setPersistentStoreCoordinator:c];
            NSManagedObjectContext *b = [[NSManagedObjectContext alloc] init];
            [b setPersistentStoreCoordinator:c];
            NSManagedObject *oa = [a objectWithID:oid];
            NSManagedObject *ob = [b objectWithID:oid];
            __block int merges = 0;
            [[NSNotificationCenter defaultCenter] addObserverForName:NSManagedObjectContextDidSaveNotification object:b queue:nil usingBlock:^(NSNotification *n) {
                merges++;
                [a mergeChangesFromContextDidSaveNotification:n];
            }];
            [ob setValue:@5 forKey:@"age"];
            val("merge.save", @([b save:&err]));
            val("merge.count", @(merges));
            val("merge.updated", [oa valueForKey:@"age"]);
            insertPerson(b, @"m2", 2, @"y");
            val("merge.save2", @([b save:&err]));
            val("merge.registered", @([[a registeredObjects] count]));
            [b deleteObject:ob];
            val("merge.save3", @([b save:&err]));
            val("merge.deleted.registered", @([[a registeredObjects] count]));
            val("merge.deleted.isDeleted", @([oa isDeleted]));
        });

        printf("FAILS %d\n", fails);
    }
    return fails ? 1 : 0;
}
