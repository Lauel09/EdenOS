// SPDX-License-Identifier: MPL-2.0
#import <Foundation/Foundation.h>
#import <CoreData/CoreData.h>
#import <dlfcn.h>
#import <string.h>

static int gFail = 0;
static NSMutableArray *gOrder = nil;
static NSMutableDictionary *gResults = nil;

static void ck(const char *name, BOOL ok) {
    printf("F33-CHECK %s %s\n", name, ok ? "PASS" : "FAIL");
    fflush(stdout);
    NSString *key = [NSString stringWithUTF8String:name];
    [gOrder addObject:key];
    [gResults setObject:(ok ? @"PASS" : @"FAIL") forKey:key];
    if (!ok) gFail++;
}
static void cki(const char *name, long got, long want) {
    BOOL ok = (got == want);
    ck(name, ok);
    if (!ok) { printf("F33-DIFF %s got=%ld want=%ld\n", name, got, want); fflush(stdout); }
}
static int checkGolden(NSString *path) {
    NSString *text = [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:NULL];
    if (text == nil) { printf("F33-RESULT FAIL (cannot read golden %s)\n", [path UTF8String]); return 1; }
    int bad = 0, n = 0;
    for (NSString *line in [text componentsSeparatedByString:@"\n"]) {
        if (![line hasPrefix:@"F33-CHECK "]) continue;
        NSArray *parts = [line componentsSeparatedByString:@" "];
        if ([parts count] < 3) continue;
        NSString *name = [parts objectAtIndex:1];
        NSString *want = [parts objectAtIndex:2];
        NSString *got = [gResults objectForKey:name];
        n++;
        if (![want isEqual:@"PASS"]) continue;
        if (got == nil) { printf("F33-DIFF %s missing in guest\n", [name UTF8String]); bad++; }
        else if (![got isEqual:@"PASS"]) { printf("F33-DIFF %s host=PASS guest=%s\n", [name UTF8String], [got UTF8String]); bad++; }
    }
    printf("F33-GOLDEN checks=%d diffs=%d\n", n, bad);
    if (bad == 0 && gFail == 0) { printf("F33-RESULT PASS\n"); return 0; }
    printf("F33-RESULT FAIL\n");
    return 1;
}

static NSAttributeDescription *attr(NSString *name, NSAttributeType t, BOOL opt) {
    NSAttributeDescription *a = [[NSAttributeDescription alloc] init];
    [a setName:name]; [a setAttributeType:t]; [a setOptional:opt]; return a;
}
static NSEntityDescription *ent(NSString *name, NSArray *props) {
    NSEntityDescription *e = [[NSEntityDescription alloc] init];
    [e setName:name]; [e setManagedObjectClassName:@"NSManagedObject"]; [e setProperties:props]; return e;
}
static NSManagedObjectModel *model1ent(NSEntityDescription *e) {
    NSManagedObjectModel *m = [[NSManagedObjectModel alloc] init];
    [m setEntities:[NSArray arrayWithObject:e]]; return m;
}
static NSManagedObjectModel *personV1(void) {
    return model1ent(ent(@"Person", [NSArray arrayWithObjects:attr(@"name", NSStringAttributeType, NO), attr(@"age", NSInteger64AttributeType, NO), nil]));
}
static NSString *tempDir(NSString *tag) {
    NSString *dir = [NSTemporaryDirectory() stringByAppendingPathComponent:[NSString stringWithFormat:@"f33-%@-%d", tag, (int)getpid()]];
    [[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:NULL];
    return dir;
}
static void rmrf(NSString *path) { [[NSFileManager defaultManager] removeItemAtPath:path error:NULL]; }
static NSArray *fetchAll(NSManagedObjectContext *ctx, NSString *entityName) {
    NSFetchRequest *fr = [[NSFetchRequest alloc] initWithEntityName:entityName];
    [fr setSortDescriptors:[NSArray arrayWithObject:[[NSSortDescriptor alloc] initWithKey:@"name" ascending:YES]]];
    NSError *e = nil;
    NSArray *r = [ctx executeFetchRequest:fr error:&e];
    [fr release];
    return r;
}
static NSPersistentStoreCoordinator *makePSC(NSManagedObjectModel *m, NSString *path, NSDictionary *opts, NSError **errOut) {
    NSPersistentStoreCoordinator *psc = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:m];
    [psc addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:[NSURL fileURLWithPath:path] options:opts error:errOut];
    return psc;
}
static BOOL isBoolYes(id v) { return [v isKindOfClass:[NSNumber class]] && [v boolValue] == YES; }

static void sectionA(void) {
    ck("A01-migrate-const", [NSMigratePersistentStoresAutomaticallyOption isEqualToString:@"NSMigratePersistentStoresAutomaticallyOption"]);
    ck("A02-infer-const", [NSInferMappingModelAutomaticallyOption isEqualToString:@"NSInferMappingModelAutomaticallyOption"]);
    ck("A03-hasheskey-const", [NSStoreModelVersionHashesKey isEqualToString:@"NSStoreModelVersionHashes"]);
    ck("A04-identifierskey-const", [NSStoreModelVersionIdentifiersKey isEqualToString:@"NSStoreModelVersionIdentifiers"]);
    void *h = dlopen("/System/Library/Frameworks/CoreData.framework/CoreData", RTLD_NOW | RTLD_GLOBAL);
    ck("A05-fileprotection-unavailable", h != NULL && dlsym(h, "_NSPersistentStoreFileProtectionKey") == NULL);
    ck("A06-async-class", NSClassFromString(@"NSAsynchronousFetchRequest") != nil);
    ck("A07-asyncresult-class", NSClassFromString(@"NSAsynchronousFetchResult") != nil);
    ck("A08-asyncstore-class", NSClassFromString(@"NSPersistentStoreAsynchronousResult") != nil);

    NSAttributeDescription *a1 = attr(@"age", NSInteger64AttributeType, NO);
    ck("A09-attr-renaming-default", [[a1 renamingIdentifier] isEqualToString:@"age"]);
    NSAttributeDescription *a2 = attr(@"age", NSInteger64AttributeType, NO);
    [a2 setRenamingIdentifier:@"other"];
    ck("A10-attr-renaming-set", [[a2 renamingIdentifier] isEqualToString:@"other"]);
    ck("A11-attr-hash-renaming-same", [[a1 versionHash] isEqualToData:[a2 versionHash]]);
    NSEntityDescription *e1 = ent(@"Person", [NSArray arrayWithObjects:attr(@"name", NSStringAttributeType, NO), nil]);
    ck("A12-entity-renaming-default", [[e1 renamingIdentifier] isEqualToString:@"Person"]);
    NSEntityDescription *e2 = ent(@"Person", [NSArray arrayWithObjects:attr(@"name", NSStringAttributeType, NO), nil]);
    [e2 setRenamingIdentifier:@"OldPerson"];
    ck("A13-entity-hash-renaming-same", [[e1 versionHash] isEqualToData:[e2 versionHash]]);
}

typedef struct { NSManagedObjectContext *ctx; NSPersistentStoreCoordinator *psc; NSManagedObject *bob; NSString *dir; } BatchSetup;

static BatchSetup setupBatch(void) {
    BatchSetup s;
    s.dir = tempDir(@"batch");
    NSError *e = nil;
    s.psc = makePSC(personV1(), [s.dir stringByAppendingPathComponent:@"s.sqlite"], nil, &e);
    s.ctx = [[NSManagedObjectContext alloc] init];
    [s.ctx setPersistentStoreCoordinator:s.psc];
    struct { const char *n; long a; } seed[3] = {{"Alice",10},{"Bob",20},{"Carol",30}};
    for (int i = 0; i < 3; i++) {
        NSManagedObject *o = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:s.ctx];
        [o setValue:[NSString stringWithUTF8String:seed[i].n] forKey:@"name"];
        [o setValue:[NSNumber numberWithLong:seed[i].a] forKey:@"age"];
    }
    [s.ctx save:NULL];
    NSArray *all = fetchAll(s.ctx, @"Person");
    s.bob = [[all objectAtIndex:1] retain];
    (void)[s.bob valueForKey:@"age"];
    return s;
}
static NSManagedObject *findNamed(NSArray *objs, NSString *name) {
    for (NSManagedObject *o in objs) if ([[[o valueForKey:@"name"] description] isEqualToString:name]) return o;
    return nil;
}

static void sectionB(void) {
    BatchSetup s = setupBatch();
    NSManagedObjectContext *ctx = s.ctx;
    NSError *e = nil;

    NSBatchUpdateRequest *bu = [NSBatchUpdateRequest batchUpdateRequestWithEntityName:@"Person"];
    cki("B01-bu-defaults", ((long)[bu resultType] == 0 && [bu includesSubentities] && (long)[bu requestType] == 6) ? 1 : 0, 1);
    BOOL threw = NO; BOOL nameOk = NO;
    @try { (void)[bu entity]; } @catch (NSException *ex) {
        threw = [[ex name] isEqualToString:@"NSObjectInaccessibleException"];
        nameOk = [[ex reason] rangeOfString:@"cannot respond to -entity"].location != NSNotFound;
    }
    ck("B02-bu-entity-pre-throws", threw && nameOk);
    [bu setPredicate:[NSPredicate predicateWithFormat:@"age >= 20"]];
    [bu setPropertiesToUpdate:[NSDictionary dictionaryWithObject:@"UPD" forKey:@"name"]];
    e = nil;
    id r = [ctx executeRequest:bu error:&e];
    ck("B03-bu-status-result", r != nil && e == nil && (long)[r resultType] == 0 && isBoolYes([r result]));
    ck("B04-bu-stale-materialized", [[s.bob valueForKey:@"name"] isEqualToString:@"Bob"]);
    NSManagedObject *bobAgain = findNamed(fetchAll(ctx, @"Person"), @"Bob");
    ck("B05-bu-stale-fetch", bobAgain != nil);
    ck("B06-bu-entity-post", [[[bu entity] name] isEqualToString:@"Person"]);
    [ctx reset];
    NSArray *all = fetchAll(ctx, @"Person");
    BOOL resetOk = findNamed(all, @"Alice") != nil && findNamed(all, @"UPD") != nil && findNamed(all, @"Bob") == nil;
    ck("B07-bu-after-reset", resetOk);

    NSBatchUpdateRequest *bu2 = [NSBatchUpdateRequest batchUpdateRequestWithEntityName:@"Person"];
    [bu2 setResultType:NSUpdatedObjectsCountResultType];
    NSExpression *inc = [NSExpression expressionForFunction:@"add:to:" arguments:[NSArray arrayWithObjects:[NSExpression expressionForKeyPath:@"age"], [NSExpression expressionForConstantValue:[NSNumber numberWithLong:5]], nil]];
    [bu2 setPropertiesToUpdate:[NSDictionary dictionaryWithObject:inc forKey:@"age"]];
    e = nil; r = [ctx executeRequest:bu2 error:&e];
    ck("B08-bu-count-expr", r != nil && [[r result] isKindOfClass:[NSNumber class]] && [[r result] longValue] == 3);
    [ctx reset];
    NSManagedObject *alice = findNamed(fetchAll(ctx, @"Person"), @"Alice");
    BOOL b09ok = alice != nil && [[alice valueForKey:@"age"] longValue] == 15;
    if (!b09ok) printf("F33-FAILINFO B09 alice=%s\n", alice ? [[[alice valueForKey:@"age"] description] UTF8String] : "<nil>");
    ck("B09-bu-expr-values", b09ok);

    NSBatchUpdateRequest *bu3 = [NSBatchUpdateRequest batchUpdateRequestWithEntityName:@"Person"];
    [bu3 setResultType:NSUpdatedObjectIDsResultType];
    [bu3 setPredicate:[NSPredicate predicateWithFormat:@"name == 'Alice'"]];
    [bu3 setPropertiesToUpdate:[NSDictionary dictionaryWithObject:[NSNumber numberWithLong:99] forKey:@"age"]];
    e = nil; r = [ctx executeRequest:bu3 error:&e];
    NSArray *ids = [r result];
    BOOL idsOk = r != nil && [ids count] == 1 && [[ids objectAtIndex:0] isEqual:[alice objectID]];
    ck("B10-bu-ids-result", idsOk);

    NSBatchUpdateRequest *bad1 = [NSBatchUpdateRequest batchUpdateRequestWithEntityName:@"Nope"];
    [bad1 setPropertiesToUpdate:[NSDictionary dictionaryWithObject:@"x" forKey:@"name"]];
    BOOL threw2 = NO; BOOL reason2 = NO;
    @try { (void)[ctx executeRequest:bad1 error:&e]; } @catch (NSException *ex) {
        threw2 = [[ex name] isEqualToString:@"NSInternalInconsistencyException"];
        reason2 = [[ex reason] rangeOfString:@"Can't find entity for batch update (Nope)"].location != NSNotFound;
    }
    ck("B11-bu-unknown-entity-throws", threw2 && reason2);

    NSBatchUpdateRequest *bad2 = [NSBatchUpdateRequest batchUpdateRequestWithEntityName:@"Person"];
    e = nil; r = [ctx executeRequest:bad2 error:&e];
    ck("B12-bu-nilprops-error", r == nil && (long)[e code] == 134030 && [[[e userInfo] objectForKey:@"Reason"] isEqualToString:@"Empty or Null Dictionary passed to propertiesToUpdate:"]);

    NSBatchUpdateRequest *badEmpty = [NSBatchUpdateRequest batchUpdateRequestWithEntityName:@"Person"];
    [badEmpty setPropertiesToUpdate:[NSDictionary dictionary]];
    e = nil; r = [ctx executeRequest:badEmpty error:&e];
    ck("B13-bu-emptyprops-error", r == nil && (long)[e code] == 134030);

    NSBatchUpdateRequest *bad3 = [NSBatchUpdateRequest batchUpdateRequestWithEntityName:@"Person"];
    [bad3 setPropertiesToUpdate:[NSDictionary dictionaryWithObject:@"x" forKey:@"nosuch"]];
    BOOL threw3 = NO;
    @try { (void)[ctx executeRequest:bad3 error:&e]; } @catch (NSException *ex) {
        threw3 = [[ex name] isEqualToString:@"NSInvalidArgumentException"];
    }
    ck("B14-bu-unknown-prop-throws", threw3);

    NSBatchUpdateRequest *bad4 = [NSBatchUpdateRequest batchUpdateRequestWithEntityName:@"Person"];
    [bad4 setPropertiesToUpdate:[NSDictionary dictionaryWithObject:@"notanumber" forKey:@"age"]];
    e = nil; r = nil; BOOL noThrow4 = YES;
    @try { r = [ctx executeRequest:bad4 error:&e]; } @catch (NSException *ex) { noThrow4 = NO; printf("F33-FAILINFO B15 exc=%s reason=%s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    if (noThrow4 && r == nil) printf("F33-FAILINFO B15 saveerr dom=%s code=%ld\n", e ? [[e domain] UTF8String] : "<nil>", e ? (long)[e code] : -1L);
    ck("B15-bu-wrongtype-ok", noThrow4 && r != nil);
    [ctx reset];
    alice = findNamed(fetchAll(ctx, @"Person"), @"Alice");
    ck("B16-bu-wrongtype-coerced", alice != nil && [[alice valueForKey:@"age"] isKindOfClass:[NSNumber class]] && [[alice valueForKey:@"age"] longValue] == 0);

    NSBatchUpdateRequest *bu4 = [NSBatchUpdateRequest batchUpdateRequestWithEntityName:@"Person"];
    [bu4 setPredicate:[NSPredicate predicateWithFormat:@"name == 'Alice'"]];
    NSAttributeDescription *ageProp = (NSAttributeDescription *)[[[alice entity] propertiesByName] objectForKey:@"age"];
    [bu4 setPropertiesToUpdate:[NSDictionary dictionaryWithObject:[NSNumber numberWithLong:77] forKey:(id)ageProp]];
    e = nil; r = [ctx executeRequest:bu4 error:&e];
    [ctx reset];
    alice = findNamed(fetchAll(ctx, @"Person"), @"Alice");
    ck("B17-bu-propdesc-key", r != nil && alice != nil && [[alice valueForKey:@"age"] longValue] == 77);

    /* subentities */
    NSEntityDescription *parent = ent(@"Parent", [NSArray arrayWithObject:attr(@"name", NSStringAttributeType, YES)]);
    NSEntityDescription *child = ent(@"Child", [NSArray arrayWithObjects:attr(@"extra", NSStringAttributeType, YES), nil]);
    [parent setSubentities:[NSArray arrayWithObject:child]];
    NSManagedObjectModel *mm = [[NSManagedObjectModel alloc] init];
    [mm setEntities:[NSArray arrayWithObjects:parent, child, nil]];
    NSString *path2 = [s.dir stringByAppendingPathComponent:@"sub.sqlite"];
    NSPersistentStoreCoordinator *psc2 = makePSC(mm, path2, nil, &e);
    NSManagedObjectContext *ctx2 = [[NSManagedObjectContext alloc] init];
    [ctx2 setPersistentStoreCoordinator:psc2];
    NSManagedObject *po = [NSEntityDescription insertNewObjectForEntityForName:@"Parent" inManagedObjectContext:ctx2];
    [po setValue:@"p1" forKey:@"name"];
    NSManagedObject *co = [NSEntityDescription insertNewObjectForEntityForName:@"Child" inManagedObjectContext:ctx2];
    [co setValue:@"c1" forKey:@"name"]; [co setValue:@"x" forKey:@"extra"];
    [ctx2 save:NULL];
    NSBatchUpdateRequest *buS = [NSBatchUpdateRequest batchUpdateRequestWithEntityName:@"Parent"];
    [buS setResultType:NSUpdatedObjectsCountResultType];
    [buS setPropertiesToUpdate:[NSDictionary dictionaryWithObject:@"zz" forKey:@"name"]];
    r = [ctx2 executeRequest:buS error:&e];
    ck("B18-bu-subentities-yes", r != nil && [[r result] longValue] == 2);
    NSBatchUpdateRequest *buS2 = [NSBatchUpdateRequest batchUpdateRequestWithEntityName:@"Parent"];
    [buS2 setIncludesSubentities:NO];
    [buS2 setResultType:NSUpdatedObjectsCountResultType];
    [buS2 setPropertiesToUpdate:[NSDictionary dictionaryWithObject:@"yy" forKey:@"name"]];
    r = [ctx2 executeRequest:buS2 error:&e];
    ck("B19-bu-subentities-no", r != nil && [[r result] longValue] == 1);
    [s.bob release];
    rmrf(s.dir);
}

static void sectionC(void) {
    BatchSetup s = setupBatch();
    NSManagedObjectContext *ctx = s.ctx;
    NSError *e = nil;
    id r = nil;

    NSFetchRequest *fr = [[NSFetchRequest alloc] initWithEntityName:@"Person"];
    [fr setPredicate:[NSPredicate predicateWithFormat:@"name == 'Bob'"]];
    NSBatchDeleteRequest *bd = [[NSBatchDeleteRequest alloc] initWithFetchRequest:fr];
    cki("C01-bd-defaults", ((long)[bd resultType] == 0 && (long)[bd requestType] == 7) ? 1 : 0, 1);
    ck("C02-bd-fetch-copied", [bd fetchRequest] != fr && [[[bd fetchRequest] entityName] isEqualToString:@"Person"]);
    [bd setResultType:NSBatchDeleteResultTypeCount];
    e = nil; r = [ctx executeRequest:bd error:&e];
    ck("C03-bd-count", r != nil && [[r result] longValue] == 1);
    ck("C04-bd-stale-registered", ![s.bob isDeleted] && [[s.bob valueForKey:@"name"] isEqualToString:@"Bob"]);
    [bd release]; [fr release];

    NSArray *rem = fetchAll(ctx, @"Person");
    NSMutableArray *remIds = [NSMutableArray array];
    for (NSManagedObject *o in rem) [remIds addObject:[o objectID]];
    NSBatchDeleteRequest *bd2 = [[NSBatchDeleteRequest alloc] initWithObjectIDs:remIds];
    [bd2 setResultType:NSBatchDeleteResultTypeObjectIDs];
    e = nil; r = [ctx executeRequest:bd2 error:&e];
    ck("C05-bd-ids", r != nil && (long)[[r result] count] == (long)[remIds count] && [bd2 fetchRequest] != nil);
    ck("C06-bd-remaining", [fetchAll(ctx, @"Person") count] == 0);
    [bd2 release];

    BOOL threw = NO;
    @try { NSBatchDeleteRequest *bdE = [[NSBatchDeleteRequest alloc] initWithObjectIDs:[NSArray array]]; (void)bdE; }
    @catch (NSException *ex) { threw = [[ex name] isEqualToString:@"NSInvalidArgumentException"]; }
    ck("C07-bd-empty-ids-throws", threw);

    NSBatchDeleteRequest *bd3 = [[NSBatchDeleteRequest alloc] initWithObjectIDs:remIds];
    e = nil; r = nil; BOOL noThrow = YES;
    @try { r = [ctx executeRequest:bd3 error:&e]; } @catch (NSException *ex) { noThrow = NO; }
    if (!(noThrow && r != nil && isBoolYes([r result]))) printf("F33-FAILINFO C08 noThrow=%d r=%s result=%s err=%ld\n", noThrow, r ? "non-nil" : "<nil>", r ? [[[r result] description] UTF8String] : "<nil>", e ? (long)[e code] : -1L);
    ck("C08-bd-unknown-ids-ok", noThrow && r != nil && isBoolYes([r result]));
    [bd3 release];
    [s.bob release];
    rmrf(s.dir);

    /* in-memory store: batch update/delete throw */
    NSPersistentStoreCoordinator *psc3 = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:personV1()];
    [psc3 addPersistentStoreWithType:NSInMemoryStoreType configuration:nil URL:nil options:nil error:&e];
    NSManagedObjectContext *ctx3 = [[NSManagedObjectContext alloc] init];
    [ctx3 setPersistentStoreCoordinator:psc3];
    NSManagedObject *mo = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx3];
    [mo setValue:@"M" forKey:@"name"]; [mo setValue:[NSNumber numberWithLong:1] forKey:@"age"];
    [ctx3 save:NULL];
    NSBatchUpdateRequest *buM = [NSBatchUpdateRequest batchUpdateRequestWithEntityName:@"Person"];
    [buM setPropertiesToUpdate:[NSDictionary dictionaryWithObject:@"Z" forKey:@"name"]];
    BOOL threwM = NO; BOOL reasonM = NO;
    @try { (void)[ctx3 executeRequest:buM error:&e]; } @catch (NSException *ex) {
        threwM = [[ex name] isEqualToString:@"NSInternalInconsistencyException"];
        reasonM = [[ex reason] rangeOfString:@"Unknown command type"].location != NSNotFound;
    }
    ck("C09-bu-inmemory-throws", threwM && reasonM);
    NSBatchDeleteRequest *bdM = [[NSBatchDeleteRequest alloc] initWithObjectIDs:[NSArray arrayWithObject:[mo objectID]]];
    BOOL threwM2 = NO;
    @try { (void)[ctx3 executeRequest:bdM error:&e]; } @catch (NSException *ex) {
        threwM2 = [[ex name] isEqualToString:@"NSInternalInconsistencyException"];
    }
    ck("C10-bd-inmemory-throws", threwM2);
    [bdM release];

    /* batch insert basics (entity accessibility mirrors update) */
    NSString *dir = tempDir(@"ins");
    NSPersistentStoreCoordinator *psc4 = makePSC(personV1(), [dir stringByAppendingPathComponent:@"s.sqlite"], nil, &e);
    NSManagedObjectContext *ctx4 = [[NSManagedObjectContext alloc] init];
    [ctx4 setPersistentStoreCoordinator:psc4];
    NSBatchInsertRequest *bi = [[NSBatchInsertRequest alloc] initWithEntityName:@"Person" objects:[NSArray arrayWithObjects:
        [NSDictionary dictionaryWithObjectsAndKeys:@"I1", @"name", [NSNumber numberWithLong:1], @"age", nil],
        [NSDictionary dictionaryWithObjectsAndKeys:@"I2", @"name", [NSNumber numberWithLong:2], @"age", nil], nil]];
    cki("C11-bi-defaults", ((long)[bi resultType] == 0 && (long)[bi requestType] == 5) ? 1 : 0, 1);
    BOOL threwI = NO;
    @try { (void)[bi entity]; } @catch (NSException *ex) { threwI = [[ex name] isEqualToString:@"NSObjectInaccessibleException"]; }
    ck("C12-bi-entity-pre-throws", threwI);
    e = nil; r = [ctx4 executeRequest:bi error:&e];
    ck("C13-bi-status-result", r != nil && isBoolYes([r result]) && [fetchAll(ctx4, @"Person") count] == 2);
    ck("C14-bi-entity-post", [[[bi entity] name] isEqualToString:@"Person"]);
    [bi release];
    rmrf(dir);
}

static void spinUntil(BOOL (^done)(void), double secs) {
    NSDate *dl = [NSDate dateWithTimeIntervalSinceNow:secs];
    while (!done() && [[NSDate date] compare:dl] == NSOrderedAscending)
        [[NSRunLoop mainRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
}

static void sectionD(void) {
    NSString *dir = tempDir(@"async");
    NSString *path = [dir stringByAppendingPathComponent:@"s.sqlite"];
    NSError *e = nil;
    NSPersistentStoreCoordinator *psc = makePSC(personV1(), path, nil, &e);
    NSManagedObjectContext *seed = [[NSManagedObjectContext alloc] init];
    [seed setPersistentStoreCoordinator:psc];
    for (int i = 0; i < 3; i++) {
        NSManagedObject *o = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:seed];
        [o setValue:[NSString stringWithFormat:@"N%d", i] forKey:@"name"];
        [o setValue:[NSNumber numberWithLong:i * 10] forKey:@"age"];
    }
    [seed save:NULL];

    NSManagedObjectContext *ctx = [[NSManagedObjectContext alloc] initWithConcurrencyType:NSMainQueueConcurrencyType];
    [ctx setPersistentStoreCoordinator:psc];
    cki("D01-ctx-mainqueue", (long)[ctx concurrencyType], 2);

    __block id captured = nil;
    __block int calls = 0;
    NSFetchRequest *fr = [[NSFetchRequest alloc] initWithEntityName:@"Person"];
    [fr setPredicate:[NSPredicate predicateWithFormat:@"age >= 10"]];
    NSAsynchronousFetchRequest *afr = [[NSAsynchronousFetchRequest alloc] initWithFetchRequest:fr completionBlock:^(NSAsynchronousFetchResult *res) {
        captured = [res retain]; calls++;
    }];
    ck("D02-afr-defaults", (long)[afr requestType] == 1 && [afr fetchRequest] == fr && [afr completionBlock] != nil && (long)[afr estimatedResultCount] == 0);
    __block id returned = nil;
    __block NSError *execErr = nil;
    [ctx performBlockAndWait:^{ returned = [[ctx executeRequest:afr error:&execErr] retain]; }];
    ck("D03-afr-immediate", returned != nil && [returned isKindOfClass:NSClassFromString(@"NSAsynchronousFetchResult")] && [returned finalResult] == nil && calls == 0 && execErr == nil && [returned progress] == nil);
    spinUntil(^BOOL { return captured != nil; }, 5.0);
    ck("D04-afr-completion-once", calls == 1 && captured == returned);
    NSMutableSet *names = [NSMutableSet set];
    for (NSManagedObject *o in [captured finalResult]) [names addObject:[o valueForKey:@"name"]];
    NSArray *sortedNames = [[names allObjects] sortedArrayUsingSelector:@selector(compare:)];
    BOOL d05ok = captured != nil && [[captured finalResult] count] == 2 && [sortedNames isEqualToArray:[NSArray arrayWithObjects:@"N1", @"N2", nil]] && [captured operationError] == nil && [captured managedObjectContext] == ctx && [captured fetchRequest] != nil;
    if (!d05ok) printf("F33-FAILINFO D05 count=%lu names=%s opErr=%ld ctxSame=%d fetchReq=%s\n", captured ? (unsigned long)[[captured finalResult] count] : 0UL, captured ? [[[names allObjects] description] UTF8String] : "<nil>", captured && [captured operationError] ? (long)[[captured operationError] code] : -1L, captured && [captured managedObjectContext] == ctx, captured && [captured fetchRequest] != nil ? "non-nil" : "<nil>");
    ck("D05-afr-final", d05ok);
    ck("D06-afr-est-after", (long)[afr estimatedResultCount] == 0);
    [afr release];

    __block id cap2 = nil;
    __block int calls2 = 0;
    NSAsynchronousFetchRequest *afr2 = [[NSAsynchronousFetchRequest alloc] initWithFetchRequest:fr completionBlock:^(NSAsynchronousFetchResult *res) {
        cap2 = [res retain]; calls2++;
    }];
    [ctx performBlockAndWait:^{
        id ret2 = [ctx executeRequest:afr2 error:&execErr];
        [(NSPersistentStoreAsynchronousResult *)ret2 cancel];
    }];
    spinUntil(^BOOL { return cap2 != nil; }, 5.0);
    ck("D07-afr-cancel", calls2 == 1 && cap2 != nil && [cap2 finalResult] != nil && [[cap2 finalResult] count] == 0 && [cap2 operationError] == nil);
    [afr2 release];

    __block int calls3 = 0;
    NSFetchRequest *frBad = [[NSFetchRequest alloc] initWithEntityName:@"Nope"];
    NSAsynchronousFetchRequest *afr3 = [[NSAsynchronousFetchRequest alloc] initWithFetchRequest:frBad completionBlock:^(NSAsynchronousFetchResult *res) { calls3++; }];
    BOOL threw3 = NO; BOOL reason3 = NO;
    @try { [ctx performBlockAndWait:^{ (void)[ctx executeRequest:afr3 error:&execErr]; }]; }
    @catch (NSException *ex) {
        threw3 = [[ex name] isEqualToString:@"NSInternalInconsistencyException"];
        reason3 = [[ex reason] rangeOfString:@"could not locate an NSEntityDescription"].location != NSNotFound;
    }
    spinUntil(^BOOL { return NO; }, 0.5);
    ck("D08-afr-unknown-entity-throws", threw3 && reason3 && calls3 == 0);
    [afr3 release]; [frBad release];

    NSManagedObjectContext *conf = [[NSManagedObjectContext alloc] init];
    [conf setPersistentStoreCoordinator:psc];
    NSAsynchronousFetchRequest *afr5 = [[NSAsynchronousFetchRequest alloc] initWithFetchRequest:fr completionBlock:nil];
    BOOL threw5 = NO; BOOL reason5 = NO;
    @try { (void)[conf executeRequest:afr5 error:&execErr]; }
    @catch (NSException *ex) {
        threw5 = [[ex name] isEqualToString:@"NSInvalidArgumentException"];
        reason5 = [[ex reason] rangeOfString:@"cannot support asynchronous fetch request"].location != NSNotFound &&
                  [[ex reason] hasPrefix:@"NSConfinementConcurrencyType context <"];
        if (!reason5) printf("F33-FAILINFO D09 reason=%s\n", [[ex reason] UTF8String]);
    }
    if (!(threw5 && reason5)) printf("F33-FAILINFO D09 threw=%d reasonOk=%d\n", threw5, reason5);
    ck("D09-afr-confinement-throws", threw5 && reason5);
    [afr5 release];

    NSAsynchronousFetchRequest *afr4 = [[NSAsynchronousFetchRequest alloc] initWithFetchRequest:fr completionBlock:nil];
    __block id ret4 = nil;
    [ctx performBlockAndWait:^{ ret4 = [[ctx executeRequest:afr4 error:&execErr] retain]; }];
    spinUntil(^BOOL { return ret4 != nil && [ret4 finalResult] != nil; }, 5.0);
    ck("D10-afr-no-completion", ret4 != nil && [[ret4 finalResult] count] == 2 && [ret4 operationError] == nil);
    [afr4 release];

    __block id cap6 = nil;
    NSFetchRequest *fr6 = [[NSFetchRequest alloc] initWithEntityName:@"Person"];
    [fr6 setResultType:NSDictionaryResultType];
    [fr6 setPropertiesToFetch:[NSArray arrayWithObjects:@"name", @"age", nil]];
    NSAsynchronousFetchRequest *afr6 = [[NSAsynchronousFetchRequest alloc] initWithFetchRequest:fr6 completionBlock:^(NSAsynchronousFetchResult *res) { cap6 = [res retain]; }];
    [ctx performBlockAndWait:^{ (void)[ctx executeRequest:afr6 error:&execErr]; }];
    spinUntil(^BOOL { return cap6 != nil; }, 5.0);
    BOOL dictOk = NO;
    if (cap6 != nil && [[cap6 finalResult] count] == 3) {
        dictOk = YES;
        for (NSDictionary *d in [cap6 finalResult]) if (![[d objectForKey:@"name"] isKindOfClass:[NSString class]]) dictOk = NO;
    }
    ck("D11-afr-dict-result", dictOk);
    [afr6 release]; [fr6 release]; [fr release];
    rmrf(dir);
}

static NSString *writeV1(NSString *dir) {
    NSString *path = [dir stringByAppendingPathComponent:@"v1.sqlite"];
    NSError *e = nil;
    NSPersistentStoreCoordinator *psc = makePSC(personV1(), path, nil, &e);
    NSManagedObjectContext *ctx = [[NSManagedObjectContext alloc] init];
    [ctx setPersistentStoreCoordinator:psc];
    NSManagedObject *o = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [o setValue:@"Alice" forKey:@"name"];
    [o setValue:[NSNumber numberWithLong:42] forKey:@"age"];
    [ctx save:NULL];
    [psc removePersistentStore:[[psc persistentStores] objectAtIndex:0] error:NULL];
    return path;
}
static NSPersistentStoreCoordinator *tryOpenCopy(NSString *src, NSString *dir, NSString *tag, NSManagedObjectModel *m, NSDictionary *opts, NSError **errOut) {
    NSString *path = [dir stringByAppendingPathComponent:[NSString stringWithFormat:@"%@.sqlite", tag]];
    [[NSFileManager defaultManager] copyItemAtPath:src toPath:path error:NULL];
    NSPersistentStoreCoordinator *psc = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:m];
    NSPersistentStore *store = [psc addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:[NSURL fileURLWithPath:path] options:opts error:errOut];
    if (store == nil) return nil;
    return psc;
}
static NSManagedObject *onlyPerson(NSPersistentStoreCoordinator *psc) {
    NSManagedObjectContext *ctx = [[NSManagedObjectContext alloc] init];
    [ctx setPersistentStoreCoordinator:psc];
    NSArray *all = fetchAll(ctx, @"Person");
    return [all count] ? [all objectAtIndex:0] : nil;
}

static void sectionE(void) {
    NSString *dir = tempDir(@"mig");
    NSString *src = writeV1(dir);
    NSDictionary *both = [NSDictionary dictionaryWithObjectsAndKeys:
        [NSNumber numberWithBool:YES], NSMigratePersistentStoresAutomaticallyOption,
        [NSNumber numberWithBool:YES], NSInferMappingModelAutomaticallyOption, nil];
    NSDictionary *migOnly = [NSDictionary dictionaryWithObject:[NSNumber numberWithBool:YES] forKey:NSMigratePersistentStoresAutomaticallyOption];
    NSDictionary *infOnly = [NSDictionary dictionaryWithObject:[NSNumber numberWithBool:YES] forKey:NSInferMappingModelAutomaticallyOption];
    NSManagedObjectModel *v2add = model1ent(ent(@"Person", [NSArray arrayWithObjects:
        attr(@"name", NSStringAttributeType, NO), attr(@"age", NSInteger64AttributeType, NO), attr(@"nickname", NSStringAttributeType, YES), nil]));
    NSError *e = nil;

    NSPersistentStoreCoordinator *p1 = tryOpenCopy(src, dir, @"none", v2add, nil, &e);
    ck("E01-mig-none-134100", p1 == nil && (long)[e code] == 134100 && [[e domain] isEqualToString:NSCocoaErrorDomain] &&
       [[[e userInfo] objectForKey:@"reason"] isEqualToString:@"The model used to open the store is incompatible with the one used to create the store"] &&
       [[NSSet setWithArray:[[e userInfo] allKeys]] isEqualToSet:[NSSet setWithObjects:@"metadata", @"reason", nil]]);

    e = nil;
    NSPersistentStoreCoordinator *p2 = tryOpenCopy(src, dir, @"migonly", v2add, migOnly, &e);
    ck("E02-mig-migonly-134140", p2 == nil && (long)[e code] == 134140 &&
       [[[e userInfo] objectForKey:@"reason"] isEqualToString:@"Can't find mapping model for migration"] &&
       [[e userInfo] objectForKey:@"destinationModel"] == v2add);

    e = nil;
    NSPersistentStoreCoordinator *p3 = tryOpenCopy(src, dir, @"infonly", v2add, infOnly, &e);
    ck("E03-mig-inferonly-134100", p3 == nil && (long)[e code] == 134100);

    e = nil;
    NSPersistentStoreCoordinator *p4 = tryOpenCopy(src, dir, @"both", v2add, both, &e);
    NSManagedObject *o4 = p4 != nil ? onlyPerson(p4) : nil;
    ck("E04-mig-both-add", p4 != nil && o4 != nil && [[o4 valueForKey:@"name"] isEqualToString:@"Alice"] &&
       [[o4 valueForKey:@"age"] longValue] == 42 && [o4 valueForKey:@"nickname"] == nil);
    NSDictionary *meta = p4 != nil ? [NSPersistentStoreCoordinator metadataForPersistentStoreOfType:NSSQLiteStoreType URL:[NSURL fileURLWithPath:[dir stringByAppendingPathComponent:@"both.sqlite"]] error:&e] : nil;
    id hashes = [meta objectForKey:NSStoreModelVersionHashesKey];
    ck("E12-mig-metadata-hash", hashes != nil && [[hashes objectForKey:@"Person"] isEqualToData:[[[v2add entitiesByName] objectForKey:@"Person"] versionHash]]);

    NSAttributeDescription *years = attr(@"years", NSInteger64AttributeType, NO);
    [years setRenamingIdentifier:@"age"];
    NSManagedObjectModel *v2ren = model1ent(ent(@"Person", [NSArray arrayWithObjects:
        attr(@"name", NSStringAttributeType, NO), years, nil]));
    e = nil;
    NSPersistentStoreCoordinator *p5 = tryOpenCopy(src, dir, @"rename", v2ren, both, &e);
    NSManagedObject *o5 = p5 != nil ? onlyPerson(p5) : nil;
    ck("E05-mig-rename-id", p5 != nil && o5 != nil && [[o5 valueForKey:@"years"] longValue] == 42 && [[o5 valueForKey:@"name"] isEqualToString:@"Alice"]);

    NSManagedObjectModel *v2ren2 = model1ent(ent(@"Person", [NSArray arrayWithObjects:
        attr(@"name", NSStringAttributeType, NO), attr(@"years", NSInteger64AttributeType, NO), nil]));
    e = nil;
    NSPersistentStoreCoordinator *p6 = tryOpenCopy(src, dir, @"rename2", v2ren2, both, &e);
    NSError *under6 = [[e userInfo] objectForKey:NSUnderlyingErrorKey];
    ck("E06-mig-rename-noid-134110", p6 == nil && (long)[e code] == 134110 &&
       [[[e userInfo] objectForKey:@"reason"] isEqualToString:@"Cannot migrate store in-place: Validation error missing attribute values on mandatory destination attribute"] &&
       (long)[under6 code] == 134110 &&
       [[[under6 userInfo] objectForKey:@"entity"] isEqualToString:@"Person"] &&
       [[[under6 userInfo] objectForKey:@"attribute"] isEqualToString:@"years"] &&
       [[[under6 userInfo] objectForKey:@"reason"] isEqualToString:@"Validation error missing attribute values on mandatory destination attribute"]);

    NSManagedObjectModel *v2req = model1ent(ent(@"Person", [NSArray arrayWithObjects:
        attr(@"name", NSStringAttributeType, NO), attr(@"age", NSInteger64AttributeType, NO), attr(@"req", NSStringAttributeType, NO), nil]));
    e = nil;
    NSPersistentStoreCoordinator *p7 = tryOpenCopy(src, dir, @"req", v2req, both, &e);
    NSError *under7 = [[e userInfo] objectForKey:NSUnderlyingErrorKey];
    ck("E07-mig-addreq-134110", p7 == nil && (long)[e code] == 134110 && [[[under7 userInfo] objectForKey:@"attribute"] isEqualToString:@"req"]);

    NSAttributeDescription *reqD = attr(@"req", NSStringAttributeType, NO);
    [reqD setDefaultValue:@"dflt"];
    NSManagedObjectModel *v2reqd = model1ent(ent(@"Person", [NSArray arrayWithObjects:
        attr(@"name", NSStringAttributeType, NO), attr(@"age", NSInteger64AttributeType, NO), reqD, nil]));
    e = nil;
    NSPersistentStoreCoordinator *p8 = tryOpenCopy(src, dir, @"reqd", v2reqd, both, &e);
    NSManagedObject *o8 = p8 != nil ? onlyPerson(p8) : nil;
    ck("E08-mig-addreq-default", p8 != nil && o8 != nil && [[o8 valueForKey:@"req"] isEqualToString:@"dflt"]);

    NSManagedObjectModel *v2drop = model1ent(ent(@"Person", [NSArray arrayWithObjects:attr(@"name", NSStringAttributeType, NO), nil]));
    e = nil;
    NSPersistentStoreCoordinator *p9 = tryOpenCopy(src, dir, @"drop", v2drop, both, &e);
    NSManagedObject *o9 = p9 != nil ? onlyPerson(p9) : nil;
    ck("E09-mig-drop", p9 != nil && o9 != nil && [[o9 valueForKey:@"name"] isEqualToString:@"Alice"]);

    e = nil;
    NSPersistentStoreCoordinator *p10 = tryOpenCopy(src, dir, @"same", personV1(), nil, &e);
    NSManagedObject *o10 = p10 != nil ? onlyPerson(p10) : nil;
    ck("E10-mig-same-model", p10 != nil && o10 != nil && [[o10 valueForKey:@"age"] longValue] == 42);

    NSDictionary *ignore = [NSDictionary dictionaryWithObject:[NSNumber numberWithBool:YES] forKey:NSIgnorePersistentStoreVersioningOption];
    e = nil;
    NSPersistentStoreCoordinator *p11 = tryOpenCopy(src, dir, @"ignore", v2add, ignore, &e);
    ck("E11-mig-ignore-versioning-opens", p11 != nil);

    rmrf(dir);
}

int main(int argc, char **argv) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    gOrder = [NSMutableArray new];
    gResults = [NSMutableDictionary new];
    @try { sectionA(); } @catch (NSException *ex) { ck("A-wrap", NO); printf("F33-EXC A %s %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { sectionB(); } @catch (NSException *ex) { ck("B-wrap", NO); printf("F33-EXC B %s %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { sectionC(); } @catch (NSException *ex) { ck("C-wrap", NO); printf("F33-EXC C %s %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { sectionD(); } @catch (NSException *ex) { ck("D-wrap", NO); printf("F33-EXC D %s %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    @try { sectionE(); } @catch (NSException *ex) { ck("E-wrap", NO); printf("F33-EXC E %s %s\n", [[ex name] UTF8String], [[ex reason] UTF8String]); }
    int rc = 0;
    if (argc >= 3 && strcmp(argv[1], "--check") == 0) {
        rc = checkGolden([NSString stringWithUTF8String:argv[2]]);
    } else {
        printf("F33-SUMMARY checks=%d fails=%d\n", (int)[gOrder count], gFail);
        printf("F33-RESULT %s\n", gFail == 0 ? "PASS" : "FAIL");
        rc = gFail == 0 ? 0 : 1;
    }
    [pool release];
    return rc;
}
