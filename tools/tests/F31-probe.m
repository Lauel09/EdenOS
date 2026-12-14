// SPDX-License-Identifier: MPL-2.0
#import <Foundation/Foundation.h>
#import <CoreData/CoreData.h>
#import <string.h>

static int gFail = 0;
static NSMutableArray *gOrder = nil;
static NSMutableDictionary *gResults = nil;

static void ck(const char *name, BOOL ok) {
    printf("F31-CHECK %s %s\n", name, ok ? "PASS" : "FAIL");
    fflush(stdout);
    NSString *key = [NSString stringWithUTF8String:name];
    [gOrder addObject:key];
    [gResults setObject:(ok ? @"PASS" : @"FAIL") forKey:key];
    if (!ok) gFail++;
}

static void cki(const char *name, long got, long want) {
    BOOL ok = (got == want);
    ck(name, ok);
    if (!ok) {
        printf("F31-DIFF %s got=%ld want=%ld\n", name, got, want);
        fflush(stdout);
    }
}

static int checkGolden(NSString *path) {
    NSString *text = [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:NULL];
    if (text == nil) {
        printf("F31-RESULT FAIL (cannot read golden %s)\n", [path UTF8String]);
        return 1;
    }
    int bad = 0, n = 0;
    for (NSString *line in [text componentsSeparatedByString:@"\n"]) {
        if (![line hasPrefix:@"F31-CHECK "]) continue;
        NSArray *parts = [line componentsSeparatedByString:@" "];
        if ([parts count] < 3) continue;
        NSString *name = [parts objectAtIndex:1];
        NSString *want = [parts objectAtIndex:2];
        NSString *got = [gResults objectForKey:name];
        n++;
        if (![want isEqual:@"PASS"]) continue;
        if (got == nil) {
            printf("F31-DIFF %s missing in guest\n", [name UTF8String]);
            bad++;
        } else if (![got isEqual:@"PASS"]) {
            printf("F31-DIFF %s host=PASS guest=%s\n", [name UTF8String], [got UTF8String]);
            bad++;
        }
    }
    printf("F31-GOLDEN checks=%d diffs=%d\n", n, bad);
    if (bad == 0 && gFail == 0) {
        printf("F31-RESULT PASS\n");
        return 0;
    }
    printf("F31-RESULT FAIL\n");
    return 1;
}

static NSAttributeDescription *attr(NSString *name, NSAttributeType type, BOOL preserves) {
    NSAttributeDescription *a = [[NSAttributeDescription alloc] init];
    [a setName:name];
    [a setAttributeType:type];
    [a setOptional:YES];
    if (preserves) [a setPreservesValueInHistoryOnDeletion:YES];
    return a;
}

static NSManagedObjectModel *modelWithPreserves(BOOL preserves, BOOL allowsExt) {
    NSAttributeDescription *secret = attr(@"secret", NSStringAttributeType, preserves);
    if (allowsExt) [secret setAllowsExternalBinaryDataStorage:YES];
    NSEntityDescription *e = [[NSEntityDescription alloc] init];
    [e setName:@"E"];
    [e setManagedObjectClassName:@"NSManagedObject"];
    [e setProperties:[NSArray arrayWithObject:secret]];
    NSManagedObjectModel *m = [[NSManagedObjectModel alloc] init];
    [m setEntities:[NSArray arrayWithObject:e]];
    return m;
}

static NSArray *histFetch(NSManagedObjectContext *ctx, NSPersistentHistoryChangeRequest *req, NSError **errOut) {
    NSError *err = nil;
    id result = [ctx executeRequest:req error:&err];
    if (errOut) *errOut = err;
    return result != nil ? [[result result] retain] : nil;
}

static NSPersistentHistoryChange *onlyChange(NSArray *txs) {
    if ([txs count] != 1) return nil;
    NSPersistentHistoryTransaction *tx = [txs objectAtIndex:0];
    if ([[tx changes] count] != 1) return nil;
    return [[tx changes] objectAtIndex:0];
}

static NSSet *updatedNames(NSPersistentHistoryChange *change) {
    NSMutableSet *names = [NSMutableSet set];
    for (NSPropertyDescription *p in [change updatedProperties]) [names addObject:[p name]];
    return names;
}

static BOOL hasTx(NSArray *txs, NSString *entityName, long number) {
    for (NSPersistentHistoryTransaction *tx in txs) {
        if ([tx transactionNumber] != number) continue;
        for (NSPersistentHistoryChange *ch in [tx changes]) {
            if ([[[[ch changedObjectID] entity] name] isEqualToString:entityName]) return YES;
        }
    }
    return NO;
}

static BOOL allTxsEntity(NSArray *txs, NSString *entityName) {
    if ([txs count] == 0) return NO;
    for (NSPersistentHistoryTransaction *tx in txs) {
        for (NSPersistentHistoryChange *ch in [tx changes]) {
            if (![[[[ch changedObjectID] entity] name] isEqualToString:entityName]) return NO;
        }
    }
    return YES;
}

static NSManagedObjectModel *buildPersonModel(void) {
    NSEntityDescription *person = [[NSEntityDescription alloc] init];
    [person setName:@"Person"];
    [person setManagedObjectClassName:@"NSManagedObject"];
    NSAttributeDescription *dfltAge = attr(@"dfltAge", NSInteger64AttributeType, YES);
    [dfltAge setDefaultValue:[NSNumber numberWithLongLong:7]];
    [person setProperties:[NSArray arrayWithObjects:
        attr(@"name", NSStringAttributeType, NO),
        attr(@"secret", NSStringAttributeType, YES),
        attr(@"age", NSInteger64AttributeType, YES),
        attr(@"score", NSDoubleAttributeType, YES),
        attr(@"when", NSDateAttributeType, YES),
        attr(@"blob", NSBinaryDataAttributeType, YES),
        attr(@"flag", NSBooleanAttributeType, YES),
        attr(@"note", NSStringAttributeType, YES),
        attr(@"plain", NSStringAttributeType, NO),
        dfltAge, nil]];
    NSManagedObjectModel *model = [[NSManagedObjectModel alloc] init];
    [model setEntities:[NSArray arrayWithObject:person]];
    return model;
}

static NSString *tempDir(NSString *tag) {
    NSString *dir = [NSTemporaryDirectory() stringByAppendingPathComponent:[NSString stringWithFormat:@"f31-%@-%d", tag, (int)getpid()]];
    [[NSFileManager defaultManager] createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:NULL];
    return dir;
}

static void rmrf(NSString *path) {
    [[NSFileManager defaultManager] removeItemAtPath:path error:NULL];
}

static void sectionA(void) {
    NSAttributeDescription *plain = attr(@"name", NSStringAttributeType, NO);
    NSAttributeDescription *secret = attr(@"secret", NSStringAttributeType, YES);
    ck("A01-preserves-default-no", ![plain preservesValueInHistoryOnDeletion]);
    ck("A02-preserves-get", [secret preservesValueInHistoryOnDeletion]);
    [secret setPreservesValueInHistoryOnDeletion:NO];
    ck("A03-preserves-toggle-off", ![secret preservesValueInHistoryOnDeletion]);
    [secret setPreservesValueInHistoryOnDeletion:YES];
    ck("A04-preserves-toggle-on", [secret preservesValueInHistoryOnDeletion]);

    ck("A05-allowsext-default-no", ![secret allowsExternalBinaryDataStorage]);
    [secret setAllowsExternalBinaryDataStorage:YES];
    ck("A06-allowsext-set", [secret allowsExternalBinaryDataStorage]);
    ck("A07-cloud-default-no", ![plain allowsCloudEncryption]);
    [plain setAllowsCloudEncryption:YES];
    ck("A08-cloud-set", [plain allowsCloudEncryption]);

    ck("A09-transformer-default-nil", [plain valueTransformerName] == nil);
    [plain setValueTransformerName:@"MyTransformer"];
    ck("A10-transformer-get", [[plain valueTransformerName] isEqualToString:@"MyTransformer"]);

    cki("A11-classname-string", [[attr(@"a", NSStringAttributeType, NO) attributeValueClassName] isEqualToString:@"NSString"] ? 1 : 0, 1);
    ck("A12-classname-i64", [[attr(@"a", NSInteger64AttributeType, NO) attributeValueClassName] isEqualToString:@"NSNumber"]);
    ck("A13-classname-double", [[attr(@"a", NSDoubleAttributeType, NO) attributeValueClassName] isEqualToString:@"NSNumber"]);
    ck("A14-classname-bool", [[attr(@"a", NSBooleanAttributeType, NO) attributeValueClassName] isEqualToString:@"NSNumber"]);
    ck("A15-classname-date", [[attr(@"a", NSDateAttributeType, NO) attributeValueClassName] isEqualToString:@"NSDate"]);
    ck("A16-classname-binary", [[attr(@"a", NSBinaryDataAttributeType, NO) attributeValueClassName] isEqualToString:@"NSData"]);
    ck("A17-classname-decimal", [[attr(@"a", NSDecimalAttributeType, NO) attributeValueClassName] isEqualToString:@"NSDecimalNumber"]);
    ck("A18-classname-uuid", [[attr(@"a", NSUUIDAttributeType, NO) attributeValueClassName] isEqualToString:@"NSUUID"]);
    ck("A19-classname-uri", [[attr(@"a", NSURIAttributeType, NO) attributeValueClassName] isEqualToString:@"NSURL"]);
    ck("A20-classname-transformable-nil", [attr(@"a", NSTransformableAttributeType, NO) attributeValueClassName] == nil);
    NSAttributeDescription *custom = attr(@"a", NSStringAttributeType, NO);
    [custom setAttributeValueClassName:@"MyClass"];
    ck("A21-classname-custom", [[custom attributeValueClassName] isEqualToString:@"MyClass"]);

    NSAttributeDescription *base = attr(@"x", NSStringAttributeType, NO);
    NSData *baseHash = [base versionHash];
    cki("A22-attr-hash-len", (long)[baseHash length], 32);
    NSAttributeDescription *vPres = attr(@"x", NSStringAttributeType, YES);
    ck("A23-attr-hash-preserves-differ", ![[vPres versionHash] isEqual:baseHash]);
    NSAttributeDescription *vExt = attr(@"x", NSStringAttributeType, NO);
    [vExt setAllowsExternalBinaryDataStorage:YES];
    ck("A24-attr-hash-allowsext-differ", ![[vExt versionHash] isEqual:baseHash]);
    NSAttributeDescription *vCloud = attr(@"x", NSStringAttributeType, NO);
    [vCloud setAllowsCloudEncryption:YES];
    ck("A25-attr-hash-cloud-same", [[vCloud versionHash] isEqual:baseHash]);
    NSAttributeDescription *vTrans = attr(@"x", NSStringAttributeType, NO);
    [vTrans setValueTransformerName:@"T"];
    ck("A26-attr-hash-transformer-same", [[vTrans versionHash] isEqual:baseHash]);
    NSAttributeDescription *vClass = attr(@"x", NSStringAttributeType, NO);
    [vClass setAttributeValueClassName:@"MyClass"];
    ck("A27-attr-hash-classname-same", [[vClass versionHash] isEqual:baseHash]);
    NSAttributeDescription *vDef = attr(@"x", NSStringAttributeType, NO);
    [vDef setDefaultValue:@"d"];
    ck("A28-attr-hash-default-same", [[vDef versionHash] isEqual:baseHash]);

    NSManagedObjectModel *mPres = modelWithPreserves(YES, NO);
    NSManagedObjectModel *mNoPres = modelWithPreserves(NO, NO);
    NSManagedObjectModel *mPres2 = modelWithPreserves(YES, NO);
    NSManagedObjectModel *mExt = modelWithPreserves(NO, YES);
    NSData *hPres = [[[mPres entitiesByName] objectForKey:@"E"] versionHash];
    ck("A29-entity-hash-preserves-differ", ![hPres isEqual:[[[mNoPres entitiesByName] objectForKey:@"E"] versionHash]]);
    ck("A30-entity-hash-same-models-equal", [hPres isEqual:[[[mPres2 entitiesByName] objectForKey:@"E"] versionHash]]);
    ck("A32-entity-hash-allowsext-vs-base", ![[[[mExt entitiesByName] objectForKey:@"E"] versionHash] isEqual:[[[mNoPres entitiesByName] objectForKey:@"E"] versionHash]]);
}

static NSDictionary *tombstoneForDelete(NSArray *txs) {
    NSPersistentHistoryChange *ch = onlyChange(txs);
    return ch != nil ? [ch tombstone] : nil;
}

static void sectionB(void) {
    NSManagedObjectModel *model = buildPersonModel();
    NSEntityDescription *person = [[model entitiesByName] objectForKey:@"Person"];
    NSDictionary *opts = [NSDictionary dictionaryWithObject:[NSNumber numberWithBool:YES] forKey:NSPersistentHistoryTrackingKey];
    NSString *dir = tempDir(@"b");
    NSString *path = [dir stringByAppendingPathComponent:@"store.sqlite"];
    NSPersistentStoreCoordinator *psc = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model];
    NSPersistentStore *store = [psc addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:[NSURL fileURLWithPath:path] options:opts error:NULL];
    ck("B01-store", store != nil);
    NSManagedObjectContext *ctx = [[NSManagedObjectContext alloc] init];
    [ctx setPersistentStoreCoordinator:psc];
    [ctx setName:@"HistCtx"];
    [ctx setTransactionAuthor:@"auth1"];

    NSPersistentHistoryToken *tok0 = [psc currentPersistentHistoryTokenFromStores:nil];
    ck("B02-token0-non-nil", tok0 != nil);

    NSDate *whenDate = [NSDate dateWithTimeIntervalSinceReferenceDate:123456.0];
    NSData *blobData = [@"hello-blob" dataUsingEncoding:NSUTF8StringEncoding];
    NSManagedObject *p = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [p setValue:@"Alice" forKey:@"name"];
    [p setValue:@"s3cr3t" forKey:@"secret"];
    [p setValue:[NSNumber numberWithLongLong:42] forKey:@"age"];
    [p setValue:[NSNumber numberWithDouble:2.5] forKey:@"score"];
    [p setValue:whenDate forKey:@"when"];
    [p setValue:blobData forKey:@"blob"];
    [p setValue:[NSNumber numberWithBool:YES] forKey:@"flag"];
    [p setValue:@"plainval" forKey:@"plain"];
    [ctx save:NULL];

    NSArray *txs = histFetch(ctx, [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tok0], NULL);
    cki("B03-insert-tx-count", (long)[txs count], 1);
    NSPersistentHistoryChange *ins = onlyChange(txs);
    cki("B04-insert-type", ins ? (long)[ins changeType] : -1, NSPersistentHistoryChangeTypeInsert);
    ck("B05-insert-tombstone-nil", ins != nil && [ins tombstone] == nil);
    ck("B06-insert-updated-nil", ins != nil && [ins updatedProperties] == nil);
    NSPersistentHistoryToken *tok1 = [psc currentPersistentHistoryTokenFromStores:nil];

    [p setValue:@"newsecret" forKey:@"secret"];
    [p setValue:[NSNumber numberWithLongLong:99] forKey:@"age"];
    [ctx save:NULL];
    txs = histFetch(ctx, [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tok1], NULL);
    NSPersistentHistoryChange *upd = onlyChange(txs);
    cki("B07-update-type", upd ? (long)[upd changeType] : -1, NSPersistentHistoryChangeTypeUpdate);
    ck("B08-update-tombstone-nil", upd != nil && [upd tombstone] == nil);
    ck("B09-update-properties", upd != nil && [[NSSet setWithObjects:@"secret", @"age", nil] isEqualToSet:updatedNames(upd)]);
    NSPersistentHistoryToken *tok2 = [psc currentPersistentHistoryTokenFromStores:nil];

    [p setValue:@"pendingsecret" forKey:@"secret"];
    [p setValue:[NSNumber numberWithLongLong:100] forKey:@"age"];
    [p setValue:@"pendingnote" forKey:@"note"];
    [ctx deleteObject:p];
    [ctx save:NULL];
    txs = histFetch(ctx, [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tok2], NULL);
    NSPersistentHistoryChange *del = onlyChange(txs);
    cki("B10-delete-type", del ? (long)[del changeType] : -1, NSPersistentHistoryChangeTypeDelete);
    NSDictionary *tomb = del ? [del tombstone] : nil;
    ck("B11-tombstone-present", tomb != nil);
    ck("B12-tombstone-keys", tomb != nil && [[NSSet setWithArray:[tomb allKeys]] isEqualToSet:[NSSet setWithObjects:@"secret", @"age", @"score", @"when", @"blob", @"flag", @"dfltAge", nil]]);
    ck("B13-tombstone-committed-secret", [[tomb objectForKey:@"secret"] isEqualToString:@"newsecret"]);
    ck("B14-tombstone-committed-age", [[tomb objectForKey:@"age"] isEqual:[NSNumber numberWithLongLong:99]]);
    ck("B15-tombstone-score", [[tomb objectForKey:@"score"] doubleValue] == 2.5);
    ck("B16-tombstone-flag", [[tomb objectForKey:@"flag"] boolValue] == YES);
    ck("B17-tombstone-when", [[tomb objectForKey:@"when"] isEqual:whenDate]);
    ck("B18-tombstone-blob", [[tomb objectForKey:@"blob"] isEqual:blobData]);
    ck("B19-tombstone-default-age", [[tomb objectForKey:@"dfltAge"] isEqual:[NSNumber numberWithLongLong:7]]);
    ck("B20-tombstone-value-classes", [[tomb objectForKey:@"age"] isKindOfClass:[NSNumber class]] && [[tomb objectForKey:@"secret"] isKindOfClass:[NSString class]] && [[tomb objectForKey:@"when"] isKindOfClass:[NSDate class]] && [[tomb objectForKey:@"blob"] isKindOfClass:[NSData class]]);
    NSPersistentHistoryToken *tok3 = [psc currentPersistentHistoryTokenFromStores:nil];

    NSManagedObject *bob = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [bob setValue:@"Bob" forKey:@"name"];
    [bob setValue:@"bp" forKey:@"plain"];
    [ctx save:NULL];
    NSPersistentHistoryToken *tok4 = [psc currentPersistentHistoryTokenFromStores:nil];
    [ctx deleteObject:bob];
    [ctx save:NULL];
    txs = histFetch(ctx, [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tok4], NULL);
    NSPersistentHistoryChange *bobDel = onlyChange(txs);
    ck("B21-delete-defaultonly-tombstone", bobDel != nil && [bobDel changeType] == NSPersistentHistoryChangeTypeDelete && [[bobDel tombstone] isEqualToDictionary:[NSDictionary dictionaryWithObject:[NSNumber numberWithLongLong:7] forKey:@"dfltAge"]]);
    NSPersistentHistoryToken *tok5 = [psc currentPersistentHistoryTokenFromStores:nil];

    NSManagedObject *carol = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [carol setValue:@"Carol" forKey:@"name"];
    [carol setValue:@"cs" forKey:@"secret"];
    [ctx deleteObject:carol];
    [ctx save:NULL];
    NSPersistentHistoryToken *tok6 = [psc currentPersistentHistoryTokenFromStores:nil];
    txs = histFetch(ctx, [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tok5], NULL);
    cki("B22-insert-delete-samesave-no-tx", (long)[txs count], 0);
    ck("B23-insert-delete-token-unchanged", [tok6 isEqual:tok5]);

    NSManagedObject *dora = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [dora setValue:@"Dora" forKey:@"name"];
    [dora setValue:@"dsec" forKey:@"secret"];
    [ctx save:NULL];
    NSPersistentHistoryToken *tok7 = [psc currentPersistentHistoryTokenFromStores:nil];
    [ctx deleteObject:dora];
    [ctx save:NULL];
    txs = histFetch(ctx, [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tok7], NULL);
    tomb = tombstoneForDelete(txs);
    ck("B24-default-tombstone-keys", tomb != nil && [[NSSet setWithArray:[tomb allKeys]] isEqualToSet:[NSSet setWithObjects:@"secret", @"dfltAge", nil]]);
    ck("B25-default-tombstone-values", [[tomb objectForKey:@"secret"] isEqualToString:@"dsec"] && [[tomb objectForKey:@"dfltAge"] isEqual:[NSNumber numberWithLongLong:7]]);

    NSManagedObject *eve = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [eve setValue:@"Eve" forKey:@"name"];
    [eve setValue:@"esec" forKey:@"secret"];
    [ctx save:NULL];
    NSPersistentHistoryToken *tok8 = [psc currentPersistentHistoryTokenFromStores:nil];
    NSFetchRequest *fr = [[NSFetchRequest alloc] init];
    [fr setEntity:person];
    NSBatchDeleteRequest *bd = [[NSBatchDeleteRequest alloc] initWithFetchRequest:fr];
    [bd setResultType:NSBatchDeleteResultTypeObjectIDs];
    id bdResult = [ctx executeRequest:bd error:NULL];
    ck("B26-batchdelete-ids", bdResult != nil && [[bdResult result] count] == 1);
    [bd release];
    [fr release];
    [ctx save:NULL];
    txs = histFetch(ctx, [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tok8], NULL);
    NSPersistentHistoryChange *batchDel = onlyChange(txs);
    ck("B27-batchdelete-history-type", batchDel != nil && [batchDel changeType] == NSPersistentHistoryChangeTypeDelete);
    tomb = batchDel ? [batchDel tombstone] : nil;
    ck("B28-batchdelete-tombstone", tomb != nil && [[tomb objectForKey:@"secret"] isEqualToString:@"esec"] && [[tomb objectForKey:@"dfltAge"] isEqual:[NSNumber numberWithLongLong:7]]);

    NSPersistentHistoryToken *tok9 = [psc currentPersistentHistoryTokenFromStores:nil];
    NSArray *allBefore = histFetch(ctx, [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:nil], NULL);
    long countBefore = (long)[allBefore count];
    ck("B29-preclose-count-positive", countBefore > 0);
    [allBefore release];

    [psc removePersistentStore:store error:NULL];
    NSPersistentStoreCoordinator *psc2 = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model];
    NSPersistentStore *store2 = [psc2 addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:[NSURL fileURLWithPath:path] options:opts error:NULL];
    ck("B30-reopen-store", store2 != nil);
    ck("B31-reopen-token-equal", [[psc2 currentPersistentHistoryTokenFromStores:nil] isEqual:tok9]);
    NSManagedObjectContext *ctx2 = [[NSManagedObjectContext alloc] init];
    [ctx2 setPersistentStoreCoordinator:psc2];
    NSArray *reopen = histFetch(ctx2, [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:nil], NULL);
    cki("B32-reopen-count", (long)[reopen count], countBefore);
    [reopen release];
    NSArray *afterTok2 = histFetch(ctx2, [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tok2], NULL);
    NSPersistentHistoryChange *firstDel = nil;
    if ([afterTok2 count] > 0) {
        NSPersistentHistoryTransaction *firstTx = [afterTok2 objectAtIndex:0];
        if ([[firstTx changes] count] > 0) firstDel = [[firstTx changes] objectAtIndex:0];
    }
    tomb = firstDel ? [firstDel tombstone] : nil;
    ck("B33-reopen-tombstone-persisted", tomb != nil && [[tomb objectForKey:@"secret"] isEqualToString:@"newsecret"] && [[tomb objectForKey:@"age"] isEqual:[NSNumber numberWithLongLong:99]] && [[tomb objectForKey:@"blob"] isEqual:blobData] && [[tomb objectForKey:@"when"] isEqual:whenDate]);
    [afterTok2 release];
    [psc2 removePersistentStore:store2 error:NULL];
    rmrf(dir);
}

static void sectionC(void) {
    NSEntityDescription *entA = [[NSEntityDescription alloc] init];
    [entA setName:@"EntA"];
    [entA setManagedObjectClassName:@"NSManagedObject"];
    [entA setProperties:[NSArray arrayWithObjects:attr(@"name", NSStringAttributeType, NO), attr(@"secret", NSStringAttributeType, YES), nil]];
    NSEntityDescription *entB = [[NSEntityDescription alloc] init];
    [entB setName:@"EntB"];
    [entB setManagedObjectClassName:@"NSManagedObject"];
    [entB setProperties:[NSArray arrayWithObjects:attr(@"name", NSStringAttributeType, NO), attr(@"secret", NSStringAttributeType, YES), nil]];
    NSManagedObjectModel *model = [[NSManagedObjectModel alloc] init];
    [model setEntities:[NSArray arrayWithObjects:entA, entB, nil]];
    [model setEntities:[NSArray arrayWithObject:entA] forConfiguration:@"ConfigA"];
    [model setEntities:[NSArray arrayWithObject:entB] forConfiguration:@"ConfigB"];

    NSDictionary *opts = [NSDictionary dictionaryWithObject:[NSNumber numberWithBool:YES] forKey:NSPersistentHistoryTrackingKey];
    NSString *dir = tempDir(@"c");
    NSPersistentStoreCoordinator *psc = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model];
    NSPersistentStore *storeA = [psc addPersistentStoreWithType:NSSQLiteStoreType configuration:@"ConfigA" URL:[NSURL fileURLWithPath:[dir stringByAppendingPathComponent:@"a.sqlite"]] options:opts error:NULL];
    NSPersistentStore *storeB = [psc addPersistentStoreWithType:NSSQLiteStoreType configuration:@"ConfigB" URL:[NSURL fileURLWithPath:[dir stringByAppendingPathComponent:@"b.sqlite"]] options:opts error:NULL];
    ck("C01-stores", storeA != nil && storeB != nil && ![[storeA identifier] isEqual:[storeB identifier]]);
    NSManagedObjectContext *ctx = [[NSManagedObjectContext alloc] init];
    [ctx setPersistentStoreCoordinator:psc];

    NSPersistentHistoryToken *tok0 = [psc currentPersistentHistoryTokenFromStores:nil];
    NSManagedObject *oa = [NSEntityDescription insertNewObjectForEntityForName:@"EntA" inManagedObjectContext:ctx];
    [oa setValue:@"A1" forKey:@"name"];
    [oa setValue:@"asec" forKey:@"secret"];
    NSManagedObject *ob = [NSEntityDescription insertNewObjectForEntityForName:@"EntB" inManagedObjectContext:ctx];
    [ob setValue:@"B1" forKey:@"name"];
    [ob setValue:@"bsec" forKey:@"secret"];
    [ctx save:NULL];
    ck("C02-object-stores", [[[oa objectID] persistentStore] isEqual:storeA] && [[[ob objectID] persistentStore] isEqual:storeB]);

    NSPersistentHistoryToken *tokAll1 = [psc currentPersistentHistoryTokenFromStores:nil];
    NSPersistentHistoryToken *tokA1 = [psc currentPersistentHistoryTokenFromStores:[NSArray arrayWithObject:storeA]];
    NSPersistentHistoryToken *tokB1 = [psc currentPersistentHistoryTokenFromStores:[NSArray arrayWithObject:storeB]];
    NSPersistentHistoryToken *tokEmpty = [psc currentPersistentHistoryTokenFromStores:[NSArray array]];
    ck("C03-token-all-vs-single", tokAll1 != nil && tokA1 != nil && ![tokAll1 isEqual:tokA1] && ![tokAll1 isEqual:tokB1]);
    ck("C04-token-empty-array-is-all", [tokEmpty isEqual:tokAll1]);
    {
        NSError *ae = nil;
        NSData *data = [NSKeyedArchiver archivedDataWithRootObject:tokAll1 requiringSecureCoding:YES error:&ae];
        id back = data != nil ? [NSKeyedUnarchiver unarchivedObjectOfClass:[NSPersistentHistoryToken class] fromData:data error:&ae] : nil;
        ck("C05-multi-token-archive", back != nil && [back isEqual:tokAll1]);
    }

    [oa setValue:@"A2" forKey:@"name"];
    [ctx save:NULL];
    NSPersistentHistoryToken *tokA2 = [psc currentPersistentHistoryTokenFromStores:[NSArray arrayWithObject:storeA]];
    [ob setValue:@"B2" forKey:@"name"];
    [ctx save:NULL];
    NSPersistentHistoryToken *tokB2 = [psc currentPersistentHistoryTokenFromStores:[NSArray arrayWithObject:storeB]];
    NSPersistentHistoryToken *tokAll2 = [psc currentPersistentHistoryTokenFromStores:nil];

    NSArray *txs = histFetch(ctx, [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tokAll1], NULL);
    cki("C06-fetch-after-all1-count", (long)[txs count], 2);
    ck("C07-fetch-after-all1-entities", hasTx(txs, @"EntA", 2) && hasTx(txs, @"EntB", 2));
    [txs release];

    NSPersistentHistoryChangeRequest *reqAff = [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tokAll1];
    [reqAff setAffectedStores:[NSArray arrayWithObject:storeA]];
    txs = histFetch(ctx, reqAff, NULL);
    cki("C08-token-affectedstores-ignored", (long)[txs count], 2);
    [txs release];

    txs = histFetch(ctx, [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tokA1], NULL);
    cki("C09-fetch-after-aonly-count", (long)[txs count], 1);
    ck("C10-fetch-after-aonly-entity", hasTx(txs, @"EntA", 2) && !hasTx(txs, @"EntB", 2));
    [txs release];

    NSPersistentHistoryChangeRequest *reqAonlyB = [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tokA1];
    [reqAonlyB setAffectedStores:[NSArray arrayWithObject:storeB]];
    txs = histFetch(ctx, reqAonlyB, NULL);
    cki("C11-fetch-after-aonly-affectedB-count", (long)[txs count], 1);
    ck("C12-fetch-after-aonly-affectedB-entity", hasTx(txs, @"EntA", 2));
    [txs release];

    txs = histFetch(ctx, [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tok0], NULL);
    cki("C13-fetch-after-tok0-count", (long)[txs count], 4);
    [txs release];

    NSPersistentHistoryChangeRequest *reqNilA = [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:nil];
    [reqNilA setAffectedStores:[NSArray arrayWithObject:storeA]];
    txs = histFetch(ctx, reqNilA, NULL);
    cki("C14-fetchnil-affectedA-count", (long)[txs count], 2);
    ck("C15-fetchnil-affectedA-entities", allTxsEntity(txs, @"EntA"));
    [txs release];

    NSPersistentHistoryChangeRequest *reqNilEmpty = [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:nil];
    [reqNilEmpty setAffectedStores:[NSArray array]];
    txs = histFetch(ctx, reqNilEmpty, NULL);
    cki("C16-fetchnil-affected-empty-count", (long)[txs count], 4);
    [txs release];

    NSPersistentHistoryChangeRequest *reqDateB = [NSPersistentHistoryChangeRequest fetchHistoryAfterDate:[NSDate distantPast]];
    [reqDateB setAffectedStores:[NSArray arrayWithObject:storeB]];
    txs = histFetch(ctx, reqDateB, NULL);
    cki("C17-fetchdate-affectedB-count", (long)[txs count], 2);
    ck("C18-fetchdate-affectedB-entities", allTxsEntity(txs, @"EntB"));
    [txs release];

    NSArray *all = histFetch(ctx, [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:nil], NULL);
    NSPersistentHistoryTransaction *txA2 = nil;
    NSPersistentHistoryTransaction *txB2 = nil;
    for (NSPersistentHistoryTransaction *tx in all) {
        NSPersistentHistoryChange *ch = [[tx changes] count] ? [[tx changes] objectAtIndex:0] : nil;
        NSString *en = ch ? [[[ch changedObjectID] entity] name] : nil;
        if ([en isEqualToString:@"EntA"] && [tx transactionNumber] == 2) txA2 = tx;
        if ([en isEqualToString:@"EntB"] && [tx transactionNumber] == 2) txB2 = tx;
    }
    ck("C19-tx-tokens-single-store", txA2 != nil && txB2 != nil && [[txA2 token] isEqual:tokA2] && [[txB2 token] isEqual:tokB2] && ![[txA2 token] isEqual:[txB2 token]]);
    [all release];

    txs = histFetch(ctx, [NSPersistentHistoryChangeRequest fetchHistoryAfterTransaction:txB2], NULL);
    cki("C20-fetch-after-btx2-count", (long)[txs count], 0);
    if (txs) [txs release];

    id delResult = [ctx executeRequest:[NSPersistentHistoryChangeRequest deleteHistoryBeforeToken:tokA2] error:NULL];
    ck("C21-delete-before-aonly-result", delResult != nil && [[delResult result] boolValue]);
    txs = histFetch(ctx, [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:nil], NULL);
    cki("C22-after-delete-aonly-count", (long)[txs count], 3);
    ck("C23-after-delete-aonly-shape", !hasTx(txs, @"EntA", 1) && hasTx(txs, @"EntB", 1) && hasTx(txs, @"EntA", 2) && hasTx(txs, @"EntB", 2));
    [txs release];

    NSError *err = nil;
    id expResult = [ctx executeRequest:[NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tokA1] error:&err];
    ck("C24-expired-single-nil", expResult == nil);
    cki("C25-expired-single-code", (long)[err code], 134301);
    ck("C26-expired-single-domain", [[err domain] isEqualToString:NSCocoaErrorDomain]);

    NSPersistentHistoryChangeRequest *reqAll1 = [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tokAll1];
    err = nil;
    expResult = [ctx executeRequest:reqAll1 error:&err];
    ck("C27-expired-multi-nil", expResult == nil);
    cki("C28-expired-multi-code", (long)[err code], 134070);
    ck("C29-expired-multi-domain", [[err domain] isEqualToString:NSCocoaErrorDomain]);
    NSDictionary *ui = [err userInfo];
    ck("C30-expired-multi-keys", ui != nil && [[NSSet setWithArray:[ui allKeys]] isEqualToSet:[NSSet setWithObjects:@"Underlying errors", @"reason", @"NSPersistentStoreRequest", nil]]);
    ck("C31-expired-multi-reason", [[ui objectForKey:@"reason"] isEqualToString:@"One or more stores returned an error."]);
    NSArray *under = [ui objectForKey:@"Underlying errors"];
    cki("C32-expired-multi-underlying-count", (long)[under count], 1);
    NSError *under0 = [under count] ? [under objectAtIndex:0] : nil;
    cki("C33-expired-multi-underlying-code", (long)[under0 code], 134301);
    ck("C34-expired-multi-underlying-store", [[[under0 userInfo] objectForKey:@"NSStoreUUID"] isEqualToString:[storeA identifier]]);

    delResult = [ctx executeRequest:[NSPersistentHistoryChangeRequest deleteHistoryBeforeToken:tokAll2] error:NULL];
    ck("C35-delete-before-all2-result", delResult != nil && [[delResult result] boolValue]);
    txs = histFetch(ctx, [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:nil], NULL);
    cki("C36-after-delete-all2-count", (long)[txs count], 2);
    ck("C37-after-delete-all2-shape", hasTx(txs, @"EntA", 2) && hasTx(txs, @"EntB", 2));
    [txs release];

    err = nil;
    expResult = [ctx executeRequest:[NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tokAll1] error:&err];
    ck("C38-expired-both-nil", expResult == nil);
    cki("C39-expired-both-code", (long)[err code], 134070);
    NSArray *under2 = [[err userInfo] objectForKey:@"Underlying errors"];
    ck("C40-expired-both-underlying", [under2 count] >= 1 && [under2 count] <= 2 && [[under2 objectAtIndex:0] code] == 134301);

    err = nil;
    id delExp = [ctx executeRequest:[NSPersistentHistoryChangeRequest deleteHistoryBeforeToken:tokAll1] error:&err];
    ck("C41-delete-expired-nil", delExp == nil);
    cki("C42-delete-expired-code", (long)[err code], 134070);

    txs = histFetch(ctx, [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tokAll2], NULL);
    ck("C43-fetch-after-all2-not-expired", txs != nil);
    cki("C44-fetch-after-all2-count", (long)[txs count], 0);
    if (txs) [txs release];

    [oa setValue:@"A3" forKey:@"name"];
    [ctx save:NULL];
    [ob setValue:@"B3" forKey:@"name"];
    [ctx save:NULL];
    NSPersistentHistoryChangeRequest *delDate = [NSPersistentHistoryChangeRequest deleteHistoryBeforeDate:[NSDate dateWithTimeIntervalSinceReferenceDate:9999999999.0]];
    [delDate setAffectedStores:[NSArray arrayWithObject:storeA]];
    delResult = [ctx executeRequest:delDate error:NULL];
    ck("C45-delete-before-date-affected-result", delResult != nil && [[delResult result] boolValue]);
    txs = histFetch(ctx, [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:nil], NULL);
    ck("C46-after-delete-date-affected", txs != nil && allTxsEntity(txs, @"EntB"));
    cki("C47-after-delete-date-affected-count", (long)[txs count], 2);
    if (txs) [txs release];

    rmrf(dir);
}

static void sectionD(void) {
    NSDictionary *opts = [NSDictionary dictionaryWithObject:[NSNumber numberWithBool:YES] forKey:NSPersistentHistoryTrackingKey];
    NSManagedObjectModel *model = buildPersonModel();
    NSPersistentStoreCoordinator *psc = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model];
    NSPersistentStore *store = [psc addPersistentStoreWithType:NSInMemoryStoreType configuration:nil URL:nil options:opts error:NULL];
    ck("D01-memory-store", store != nil);
    NSManagedObjectContext *ctx = [[NSManagedObjectContext alloc] init];
    [ctx setPersistentStoreCoordinator:psc];
    ck("D02-memory-token-nil", [psc currentPersistentHistoryTokenFromStores:nil] == nil);
    NSManagedObject *p = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [p setValue:@"Mem" forKey:@"name"];
    [p setValue:@"memsec" forKey:@"secret"];
    ck("D03-memory-save-works", [ctx save:NULL]);
    NSError *err = nil;
    id res = [ctx executeRequest:[NSPersistentHistoryChangeRequest fetchHistoryAfterToken:nil] error:&err];
    ck("D04-memory-fetch-nil", res == nil);
    cki("D05-memory-fetch-code", (long)[err code], 134091);
    ck("D06-memory-fetch-reason", [[[err userInfo] objectForKey:@"Reason"] isEqualToString:@"Store Type does not support Persistent History"]);
    err = nil;
    res = [ctx executeRequest:[NSPersistentHistoryChangeRequest deleteHistoryBeforeDate:[NSDate date]] error:&err];
    ck("D07-memory-delete-code", res == nil && [err code] == 134091 && [[[err userInfo] objectForKey:@"Reason"] isEqualToString:@"Store Type does not support Persistent History"]);

    NSString *dir = tempDir(@"d");
    NSPersistentStoreCoordinator *psc2 = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model];
    NSPersistentStore *store2 = [psc2 addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:[NSURL fileURLWithPath:[dir stringByAppendingPathComponent:@"nt.sqlite"]] options:nil error:NULL];
    ck("D08-notracking-store", store2 != nil);
    NSManagedObjectContext *ctx2 = [[NSManagedObjectContext alloc] init];
    [ctx2 setPersistentStoreCoordinator:psc2];
    NSManagedObject *p2 = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx2];
    [p2 setValue:@"NT" forKey:@"name"];
    [ctx2 save:NULL];
    ck("D09-notracking-token-nil", [psc2 currentPersistentHistoryTokenFromStores:nil] == nil);
    err = nil;
    res = [ctx2 executeRequest:[NSPersistentHistoryChangeRequest fetchHistoryAfterToken:nil] error:&err];
    ck("D10-notracking-fetch", res == nil && [err code] == 134091 && [[[err userInfo] objectForKey:@"Reason"] isEqualToString:@"No history tracking option detected on store"]);

    NSEntityDescription *entA = [[NSEntityDescription alloc] init];
    [entA setName:@"EntA"];
    [entA setManagedObjectClassName:@"NSManagedObject"];
    [entA setProperties:[NSArray arrayWithObject:attr(@"name", NSStringAttributeType, NO)]];
    NSEntityDescription *entB = [[NSEntityDescription alloc] init];
    [entB setName:@"EntB"];
    [entB setManagedObjectClassName:@"NSManagedObject"];
    [entB setProperties:[NSArray arrayWithObject:attr(@"name", NSStringAttributeType, NO)]];
    NSManagedObjectModel *model2 = [[NSManagedObjectModel alloc] init];
    [model2 setEntities:[NSArray arrayWithObjects:entA, entB, nil]];
    [model2 setEntities:[NSArray arrayWithObject:entA] forConfiguration:@"ConfigA"];
    [model2 setEntities:[NSArray arrayWithObject:entB] forConfiguration:@"ConfigB"];
    NSPersistentStoreCoordinator *psc3 = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model2];
    NSPersistentStore *storeA = [psc3 addPersistentStoreWithType:NSSQLiteStoreType configuration:@"ConfigA" URL:[NSURL fileURLWithPath:[dir stringByAppendingPathComponent:@"m.sqlite"]] options:opts error:NULL];
    NSPersistentStore *storeB = [psc3 addPersistentStoreWithType:NSInMemoryStoreType configuration:@"ConfigB" URL:nil options:opts error:NULL];
    ck("D11-mixed-stores", storeA != nil && storeB != nil);
    NSManagedObjectContext *ctx3 = [[NSManagedObjectContext alloc] init];
    [ctx3 setPersistentStoreCoordinator:psc3];
    NSManagedObject *pa = [NSEntityDescription insertNewObjectForEntityForName:@"EntA" inManagedObjectContext:ctx3];
    [pa setValue:@"a" forKey:@"name"];
    NSManagedObject *pb = [NSEntityDescription insertNewObjectForEntityForName:@"EntB" inManagedObjectContext:ctx3];
    [pb setValue:@"b" forKey:@"name"];
    [ctx3 save:NULL];
    NSPersistentHistoryToken *tokA = [psc3 currentPersistentHistoryTokenFromStores:[NSArray arrayWithObject:storeA]];
    ck("D12-mixed-tokenA", tokA != nil && [psc3 currentPersistentHistoryTokenFromStores:[NSArray arrayWithObject:storeB]] == nil);
    ck("D13-mixed-token-all-equals-A", [[psc3 currentPersistentHistoryTokenFromStores:nil] isEqual:tokA]);
    NSArray *txs = histFetch(ctx3, [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:nil], NULL);
    cki("D14-mixed-fetchnil-count", (long)[txs count], 1);
    ck("D15-mixed-fetchnil-entity", allTxsEntity(txs, @"EntA"));
    if (txs) [txs release];
    rmrf(dir);
}

static void sectionE(void) {
    ck("E01-NSAffectedObjectsErrorKey", [NSAffectedObjectsErrorKey isEqualToString:@"NSAffectedObjectsErrorKey"]);
    ck("E02-NSBinaryExternalRecordType", [NSBinaryExternalRecordType isEqualToString:@"Binary"]);
    ck("E03-NSBinaryStoreInsecureDecodingCompatibilityOption", [NSBinaryStoreInsecureDecodingCompatibilityOption isEqualToString:@"_NSBinaryStoreInsecureDecodingCompatibilityOption"]);
    ck("E04-NSBinaryStoreSecureDecodingClasses", [NSBinaryStoreSecureDecodingClasses isEqualToString:@"NSBinaryStoreSecureDecodingClasses"]);
    ck("E05-NSCoreDataCoreSpotlightExporter", [NSCoreDataCoreSpotlightExporter isEqualToString:@"NSCoreDataCoreSpotlightExporter"]);
    ck("E06-NSDeletedObjectIDsKey", [NSDeletedObjectIDsKey isEqualToString:@"deleted_objectIDs"]);
    ck("E07-NSEntityNameInPathKey", [NSEntityNameInPathKey isEqualToString:@"NSEntityNameInPath"]);
    ck("E08-NSExternalRecordExtensionOption", [NSExternalRecordExtensionOption isEqualToString:@"NSExternalRecordExtensionOption"]);
    ck("E09-NSExternalRecordsDirectoryOption", [NSExternalRecordsDirectoryOption isEqualToString:@"NSExternalRecordsDirectoryOption"]);
    ck("E10-NSExternalRecordsFileFormatOption", [NSExternalRecordsFileFormatOption isEqualToString:@"NSExternalRecordsFileFormatOption"]);
    ck("E11-NSIgnorePersistentStoreVersioningOption", [NSIgnorePersistentStoreVersioningOption isEqualToString:@"NSIgnorePersistentStoreVersioningOption"]);
    ck("E12-NSInsertedObjectIDsKey", [NSInsertedObjectIDsKey isEqualToString:@"inserted_objectIDs"]);
    ck("E13-NSInvalidatedObjectIDsKey", [NSInvalidatedObjectIDsKey isEqualToString:@"invalidated_objectIDs"]);
    ck("E14-NSManagedObjectContextDidMergeChangesObjectIDsNotification", [NSManagedObjectContextDidMergeChangesObjectIDsNotification isEqualToString:@"NSManagedObjectContextDidMergeChangesObjectIDsNotification"]);
    ck("E15-NSManagedObjectContextObjectsDidChangeNotification", [NSManagedObjectContextObjectsDidChangeNotification isEqualToString:@"NSObjectsChangedInManagingContextNotification"]);
    ck("E16-NSManagedObjectContextQueryGenerationKey", [NSManagedObjectContextQueryGenerationKey isEqualToString:@"newQueryGeneration"]);
    ck("E17-NSMigrationDestinationObjectKey", [NSMigrationDestinationObjectKey isEqualToString:@"destination"]);
    ck("E18-NSMigrationEntityMappingKey", [NSMigrationEntityMappingKey isEqualToString:@"entityMapping"]);
    ck("E19-NSMigrationEntityPolicyKey", [NSMigrationEntityPolicyKey isEqualToString:@"entityPolicy"]);
    ck("E20-NSMigrationManagerKey", [NSMigrationManagerKey isEqualToString:@"manager"]);
    ck("E21-NSMigrationPropertyMappingKey", [NSMigrationPropertyMappingKey isEqualToString:@"propertyMapping"]);
    ck("E22-NSMigrationSourceObjectKey", [NSMigrationSourceObjectKey isEqualToString:@"source"]);
    ck("E23-NSModelPathKey", [NSModelPathKey isEqualToString:@"NSModelPath"]);
    ck("E24-NSObjectURIKey", [NSObjectURIKey isEqualToString:@"NSObjectURI"]);
    ck("E25-NSPersistentCloudKitContainerEventUserInfoKey", [NSPersistentCloudKitContainerEventUserInfoKey isEqualToString:@"event"]);
    ck("E26-NSPersistentHistoryTokenKey", [NSPersistentHistoryTokenKey isEqualToString:@"historyToken"]);
    ck("E27-NSPersistentStoreConnectionPoolMaxSizeKey", [NSPersistentStoreConnectionPoolMaxSizeKey isEqualToString:@"NSPersistentStoreConnectionPoolMaxSize"]);
    ck("E28-NSPersistentStoreCoordinatorStoresWillChangeNotification", [NSPersistentStoreCoordinatorStoresWillChangeNotification isEqualToString:@"NSPersistentStoreCoordinatorStoresWillChangeNotification"]);
    ck("E29-NSPersistentStoreCoordinatorWillRemoveStoreNotification", [NSPersistentStoreCoordinatorWillRemoveStoreNotification isEqualToString:@"NSPersistentStoreCoordinatorWillRemoveStoreNotification"]);
    ck("E30-NSPersistentStoreDeferredLightweightMigrationOptionKey", [NSPersistentStoreDeferredLightweightMigrationOptionKey isEqualToString:@"NSPersistentStoreDeferredLightweightMigrationOptionKey"]);
    ck("E31-NSPersistentStoreDidImportUbiquitousContentChangesNotification", [NSPersistentStoreDidImportUbiquitousContentChangesNotification isEqualToString:@"com.apple.coredata.ubiquity.importer.didfinishimport"]);
    ck("E32-NSPersistentStoreForceDestroyOption", [NSPersistentStoreForceDestroyOption isEqualToString:@"NSPersistentStoreForceDestroyOption"]);
    ck("E33-NSPersistentStoreModelVersionChecksumKey", [NSPersistentStoreModelVersionChecksumKey isEqualToString:@"NSStoreModelVersionChecksumKey"]);
    ck("E34-NSPersistentStoreOSCompatibility", [NSPersistentStoreOSCompatibility isEqualToString:@"NSPersistentStoreOSCompatibility"]);
    ck("E35-NSPersistentStoreRebuildFromUbiquitousContentOption", [NSPersistentStoreRebuildFromUbiquitousContentOption isEqualToString:@"NSPersistentStoreRebuildFromUbiquitousContentOption"]);
    ck("E36-NSPersistentStoreRemoteChangeNotification", [NSPersistentStoreRemoteChangeNotification isEqualToString:@"NSPersistentStoreRemoteChangeNotification"]);
    ck("E37-NSPersistentStoreRemoteChangeNotificationPostOptionKey", [NSPersistentStoreRemoteChangeNotificationPostOptionKey isEqualToString:@"NSPersistentStoreRemoteChangeNotificationOptionKey"]);
    ck("E38-NSPersistentStoreRemoveUbiquitousMetadataOption", [NSPersistentStoreRemoveUbiquitousMetadataOption isEqualToString:@"NSPersistentStoreRemoveUbiquitousMetadataOption"]);
    ck("E39-NSPersistentStoreStagedMigrationManagerOptionKey", [NSPersistentStoreStagedMigrationManagerOptionKey isEqualToString:@"NSPersistentStoreStagedMigrationManagerOptionKey"]);
    ck("E40-NSPersistentStoreTimeoutOption", [NSPersistentStoreTimeoutOption isEqualToString:@"NSPersistentStoreTimeoutOption"]);
    ck("E41-NSPersistentStoreURLKey", [NSPersistentStoreURLKey isEqualToString:@"storeURL"]);
    ck("E42-NSPersistentStoreUbiquitousContainerIdentifierKey", [NSPersistentStoreUbiquitousContainerIdentifierKey isEqualToString:@"NSPersistentStoreUbiquitousContainerIdentifierKey"]);
    ck("E43-NSPersistentStoreUbiquitousContentNameKey", [NSPersistentStoreUbiquitousContentNameKey isEqualToString:@"NSPersistentStoreUbiquitousContentNameKey"]);
    ck("E44-NSPersistentStoreUbiquitousContentURLKey", [NSPersistentStoreUbiquitousContentURLKey isEqualToString:@"NSPersistentStoreUbiquitousContentURLKey"]);
    ck("E45-NSPersistentStoreUbiquitousPeerTokenOption", [NSPersistentStoreUbiquitousPeerTokenOption isEqualToString:@"NSPersistentStoreUbiquitousPeerTokenOption"]);
    ck("E46-NSPersistentStoreUbiquitousTransitionTypeKey", [NSPersistentStoreUbiquitousTransitionTypeKey isEqualToString:@"NSPersistentStoreUbiquitousTransitionTypeKey"]);
    ck("E47-NSReadOnlyPersistentStoreOption", [NSReadOnlyPersistentStoreOption isEqualToString:@"NSReadOnlyPersistentStoreOption"]);
    ck("E48-NSRefreshedObjectIDsKey", [NSRefreshedObjectIDsKey isEqualToString:@"refreshed_objectIDs"]);
    ck("E49-NSSQLiteAnalyzeOption", [NSSQLiteAnalyzeOption isEqualToString:@"NSSQLiteAnalyzeOption"]);
    ck("E50-NSSQLiteErrorDomain", [NSSQLiteErrorDomain isEqualToString:@"NSSQLiteErrorDomain"]);
    ck("E51-NSSQLiteManualVacuumOption", [NSSQLiteManualVacuumOption isEqualToString:@"NSSQLiteManualVacuumOption"]);
    ck("E52-NSSQLitePragmasOption", [NSSQLitePragmasOption isEqualToString:@"NSSQLitePragmasOption"]);
    ck("E53-NSStorePathKey", [NSStorePathKey isEqualToString:@"NSStorePath"]);
    ck("E54-NSStoreUUIDInPathKey", [NSStoreUUIDInPathKey isEqualToString:@"NSStoreUUIDInPath"]);
    ck("E55-NSUpdatedObjectIDsKey", [NSUpdatedObjectIDsKey isEqualToString:@"updated_objectIDs"]);
    ck("E56-NSValidateXMLStoreOption", [NSValidateXMLStoreOption isEqualToString:@"NSValidateXMLStoreOption"]);
    ck("E57-NSXMLExternalRecordType", [NSXMLExternalRecordType isEqualToString:@"XML"]);
}

int main(int argc, char **argv) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    gOrder = [NSMutableArray new];
    gResults = [NSMutableDictionary new];
    sectionA();
    sectionB();
    sectionC();
    sectionD();
    sectionE();
    int rc = 0;
    if (argc >= 3 && strcmp(argv[1], "--check") == 0) {
        rc = checkGolden([NSString stringWithUTF8String:argv[2]]);
    } else {
        printf("F31-SUMMARY checks=%d fails=%d\n", (int)[gOrder count], gFail);
        printf("F31-RESULT %s\n", gFail == 0 ? "PASS" : "FAIL");
        rc = gFail == 0 ? 0 : 1;
    }
    [pool release];
    return rc;
}
