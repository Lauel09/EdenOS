// SPDX-License-Identifier: MPL-2.0
// F68 CoreData differential probe: parent/child contexts, automaticallyMerges,
// uniqueness constraints + NSConstraintConflict, fetch request breadth,
// fetched properties and expression descriptions.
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

static NSManagedObjectModel *personModel(void) {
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

static NSManagedObjectModel *uniqueModel(void) {
    NSEntityDescription *p = [[NSEntityDescription alloc] init];
    [p setName:@"Person"];
    [p setManagedObjectClassName:@"NSManagedObject"];
    [p setProperties:@[attr(@"name", NSStringAttributeType, NO),
                       attr(@"age", NSInteger32AttributeType, NO)]];
    [p setUniquenessConstraints:@[@[@"name"]]];
    NSManagedObjectModel *m = [[NSManagedObjectModel alloc] init];
    [m setEntities:@[p]];
    [p release];
    return [m autorelease];
}

static NSManagedObjectContext *ctxWithModel(NSManagedObjectModel *m, NSPersistentStoreCoordinator **coordOut) {
    NSError *err = nil;
    NSPersistentStoreCoordinator *coord = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:m];
    [coord addPersistentStoreWithType:NSInMemoryStoreType configuration:nil URL:nil options:nil error:&err];
    NSManagedObjectContext *ctx = [[NSManagedObjectContext alloc] init];
    [ctx setPersistentStoreCoordinator:coord];
    [coord release];
    if (coordOut) *coordOut = coord;
    return [ctx autorelease];
}

static NSManagedObject *insertPerson(NSManagedObjectContext *ctx, NSString *n, int age, NSString *city) {
    NSManagedObject *o = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [o setValue:n forKey:@"name"];
    [o setValue:@(age) forKey:@"age"];
    if (city) [o setValue:city forKey:@"city"];
    return o;
}

@interface F68Policy : NSMergePolicy
@property(nonatomic) NSUInteger constraintCalls;
@property(nonatomic, retain) NSArray *lastConstraintConflicts;
@property(nonatomic) NSUInteger mergeCalls;
@end

@implementation F68Policy
- (void)dealloc { [_lastConstraintConflicts release]; [super dealloc]; }
- (BOOL)resolveConstraintConflicts:(NSArray *)list error:(NSError **)error {
    _constraintCalls++;
    [_lastConstraintConflicts release];
    _lastConstraintConflicts = [list copy];
    return [super resolveConstraintConflicts:list error:error];
}
- (BOOL)resolveOptimisticLockingVersionConflicts:(NSArray *)list error:(NSError **)error {
    _mergeCalls++;
    return [super resolveOptimisticLockingVersionConflicts:list error:error];
}
@end

static void printConstraintConflict(NSConstraintConflict *c, int idx) {
    printf("constraint[%d].constraint = %s\n", idx, [[[c constraint] componentsJoinedByString:@","] UTF8String]);
    NSMutableString *cv = [NSMutableString string];
    for (NSString *k in [[[c constraintValues] allKeys] sortedArrayUsingSelector:@selector(compare:)])
        [cv appendFormat:@"%@=%@;", k, [[c constraintValues] objectForKey:k]];
    printf("constraint[%d].values = %s\n", idx, [cv length] ? [cv UTF8String] : "(empty)");
    printf("constraint[%d].objects = %lu\n", idx, (unsigned long)[[c conflictingObjects] count]);
    printf("constraint[%d].snapshots = %lu\n", idx, (unsigned long)[[c conflictingSnapshots] count]);
    printf("constraint[%d].dbObject = %d\n", idx, [c databaseObject] != nil);
    printf("constraint[%d].dbSnapshot = %d\n", idx, [c databaseSnapshot] != nil);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    @autoreleasepool {
        runSection("parent-child", ^{
            NSError *pe = nil;
            NSPersistentStoreCoordinator *coord = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:personModel()];
            [coord addPersistentStoreWithType:NSInMemoryStoreType configuration:nil URL:nil options:nil error:&pe];
            NSManagedObjectContext *root = [[NSManagedObjectContext alloc] initWithConcurrencyType:NSMainQueueConcurrencyType];
            [root setPersistentStoreCoordinator:coord];
            [coord release];
            NSManagedObjectContext *child = [[NSManagedObjectContext alloc] initWithConcurrencyType:NSPrivateQueueConcurrencyType];
            [child setParentContext:root];
            val("pc.parent.isRoot", @([child parentContext] == root));
            val("pc.child.hasChanges.initial", @([child hasChanges]));
            NSManagedObject *childObj = insertPerson(child, @"k1", 10, @"x");
            val("pc.child.inserted.beforeSave", @([[child insertedObjects] count]));
            NSError *e = nil;
            BOOL ok = [child save:&e];
            val("pc.child.save", @(ok));
            errval("pc.child.save.err", e);
            val("pc.child.inserted.afterSave", @([[child insertedObjects] count]));
            val("pc.child.hasChanges.afterSave", @([child hasChanges]));
            val("pc.child.id.temporary.afterSave", @([[childObj objectID] isTemporaryID]));
            val("pc.root.inserted.afterChildSave", @([[root insertedObjects] count]));
            val("pc.root.hasChanges.afterChildSave", @([root hasChanges]));
            val("pc.root.registered.afterChildSave", @([[root registeredObjects] count]));
            ok = [root save:&e];
            val("pc.root.save", @(ok));
            NSFetchRequest *fr = [NSFetchRequest fetchRequestWithEntityName:@"Person"];
            val("pc.store.count", @([root countForFetchRequest:fr error:&e]));

            NSManagedObjectContext *sib = [[NSManagedObjectContext alloc] initWithConcurrencyType:NSPrivateQueueConcurrencyType];
            [sib setParentContext:root];
            NSManagedObject *k2 = insertPerson(root, @"k2", 11, @"y");
            ok = [root save:&e];
            val("pc.root.save2", @(ok));
            val("pc.sib.registered.noAuto", @([sib objectRegisteredForID:[k2 objectID]] != nil));
            [sib setAutomaticallyMergesChangesFromParent:YES];
            val("pc.sib.auto", @([sib automaticallyMergesChangesFromParent]));
            NSManagedObject *sibK2 = [sib objectWithID:[k2 objectID]];
            val("pc.sib.registered.afterWithID", @([sib objectRegisteredForID:[k2 objectID]] != nil));
            [k2 setValue:@"k2c" forKey:@"name"];
            ok = [root save:&e];
            val("pc.root.save3", @(ok));
            val("pc.sib.auto.value", [sibK2 valueForKey:@"name"]);
            [sib release];
            [child release];
            [root release];
        });

        runSection("unique-insert-same-context", ^{
            NSPersistentStoreCoordinator *coord = nil;
            NSManagedObjectContext *ctx = ctxWithModel(uniqueModel(), &coord);
            NSArray *uniq = [[[[[ctx persistentStoreCoordinator] managedObjectModel] entitiesByName] objectForKey:@"Person"] uniquenessConstraints];
            printf("uniq.constraints = %s\n", [[[uniq objectAtIndex:0] componentsJoinedByString:@","] UTF8String]);
            insertPerson(ctx, @"dup", 1, nil);
            insertPerson(ctx, @"dup", 2, nil);
            NSError *e = nil;
            BOOL ok = [ctx save:&e];
            val("uniq.errorPolicy.save", @(ok));
            errval("uniq.errorPolicy.err", e);
            id ec = [[e userInfo] objectForKey:@"conflictList"];
            printf("uniq.errorPolicy.err.conflictList = %lu\n", (unsigned long)[ec count]);
            for (NSUInteger i = 0; i < [ec count]; i++) {
                NSConstraintConflict *cc = [ec objectAtIndex:i];
                printf("uniq.errorPolicy.err.conflict[%lu] = %s/%lu/%d\n", (unsigned long)i, [[[cc constraint] componentsJoinedByString:@","] UTF8String], (unsigned long)[[cc conflictingObjects] count], [cc databaseObject] != nil);
            }
            val("uniq.errorPolicy.count", @([ctx countForFetchRequest:[NSFetchRequest fetchRequestWithEntityName:@"Person"] error:&e]));

            F68Policy *pol = [[F68Policy alloc] initWithMergeType:NSMergeByPropertyObjectTrumpMergePolicyType];
            [ctx setMergePolicy:pol];
            e = nil;
            ok = [ctx save:&e];
            val("uniq.objectTrump.save", @(ok));
            errval("uniq.objectTrump.err", e);
            printf("uniq.objectTrump.calls merge=%lu constraint=%lu\n", (unsigned long)[pol mergeCalls], (unsigned long)[pol constraintCalls]);
            for (NSUInteger i = 0; i < [[pol lastConstraintConflicts] count]; i++)
                printConstraintConflict([[pol lastConstraintConflicts] objectAtIndex:i], (int)i);
            val("uniq.objectTrump.count", @([ctx countForFetchRequest:[NSFetchRequest fetchRequestWithEntityName:@"Person"] error:&e]));
            NSArray *left = [ctx executeFetchRequest:[NSFetchRequest fetchRequestWithEntityName:@"Person"] error:&e];
            for (NSManagedObject *o in left)
                printf("uniq.objectTrump.left %s\n", [[o valueForKey:@"name"] UTF8String]);
            [pol release];
        });

        runSection("unique-store-conflict", ^{
            NSPersistentStoreCoordinator *coord = nil;
            NSManagedObjectContext *ctx1 = ctxWithModel(uniqueModel(), &coord);
            [ctx1 setMergePolicy:[[[NSMergePolicy alloc] initWithMergeType:NSMergeByPropertyObjectTrumpMergePolicyType] autorelease]];
            insertPerson(ctx1, @"same", 1, nil);
            NSError *e = nil;
            val("uniq.db.save1", @([ctx1 save:&e]));
            NSManagedObjectContext *ctx2 = [[NSManagedObjectContext alloc] init];
            [ctx2 setPersistentStoreCoordinator:[ctx1 persistentStoreCoordinator]];
            F68Policy *pol = [[F68Policy alloc] initWithMergeType:NSMergeByPropertyObjectTrumpMergePolicyType];
            [ctx2 setMergePolicy:pol];
            insertPerson(ctx2, @"same", 2, nil);
            e = nil;
            val("uniq.db.save2", @([ctx2 save:&e]));
            errval("uniq.db.save2.err", e);
            printf("uniq.db.calls merge=%lu constraint=%lu\n", (unsigned long)[pol mergeCalls], (unsigned long)[pol constraintCalls]);
            for (NSUInteger i = 0; i < [[pol lastConstraintConflicts] count]; i++)
                printConstraintConflict([[pol lastConstraintConflicts] objectAtIndex:i], (int)i);
            val("uniq.db.count", @([ctx1 countForFetchRequest:[NSFetchRequest fetchRequestWithEntityName:@"Person"] error:&e]));
            NSFetchRequest *lf = [NSFetchRequest fetchRequestWithEntityName:@"Person"];
            [lf setSortDescriptors:@[[NSSortDescriptor sortDescriptorWithKey:@"age" ascending:YES]]];
            NSArray *left = [ctx1 executeFetchRequest:lf error:&e];
            for (NSManagedObject *o in left)
                printf("uniq.db.left %s/%d\n", [[o valueForKey:@"name"] UTF8String], [[o valueForKey:@"age"] intValue]);
            [pol release];
            [ctx2 release];
        });

        runSection("fetch-breadth", ^{
            NSPersistentStoreCoordinator *coord = nil;
            NSManagedObjectContext *ctx = ctxWithModel(personModel(), &coord);
            insertPerson(ctx, @"a", 10, @"p");
            insertPerson(ctx, @"b", 20, @"p");
            insertPerson(ctx, @"c", 30, @"q");
            insertPerson(ctx, @"d", 40, @"q");
            insertPerson(ctx, @"e", 50, @"r");
            NSError *e = nil;
            val("fetch.setup.save", @([ctx save:&e]));
            NSFetchRequest *fr = [NSFetchRequest fetchRequestWithEntityName:@"Person"];
            [fr setSortDescriptors:@[[NSSortDescriptor sortDescriptorWithKey:@"age" ascending:YES]]];
            [fr setFetchOffset:1];
            [fr setFetchLimit:2];
            NSArray *r = [ctx executeFetchRequest:fr error:&e];
            printf("fetch.offsetLimit.names = %s\n", [[[r valueForKey:@"name"] componentsJoinedByString:@","] UTF8String]);
            [fr setFetchOffset:4];
            [fr setFetchLimit:0];
            r = [ctx executeFetchRequest:fr error:&e];
            printf("fetch.offsetOnly.names = %s\n", [[[r valueForKey:@"name"] componentsJoinedByString:@","] UTF8String]);

            NSFetchRequest *expr = [NSFetchRequest fetchRequestWithEntityName:@"Person"];
            [expr setResultType:NSDictionaryResultType];
            [expr setSortDescriptors:@[[NSSortDescriptor sortDescriptorWithKey:@"age" ascending:YES]]];
            NSExpressionDescription *nameExpr = [[NSExpressionDescription alloc] init];
            [nameExpr setName:@"n"];
            [nameExpr setExpression:[NSExpression expressionForKeyPath:@"name"]];
            [nameExpr setExpressionResultType:NSStringAttributeType];
            [expr setPropertiesToFetch:@[nameExpr]];
            NSArray *er = [ctx executeFetchRequest:expr error:&e];
            printf("fetch.expr.count = %lu\n", (unsigned long)[er count]);
            if ([er count]) {
                NSDictionary *d = [er objectAtIndex:0];
                printf("fetch.expr.keys = %s\n", [[[d allKeys] componentsJoinedByString:@","] UTF8String]);
                val("fetch.expr.n", [d objectForKey:@"n"]);
            }
            [nameExpr release];

            NSFetchRequest *pref = [NSFetchRequest fetchRequestWithEntityName:@"Person"];
            [pref setRelationshipKeyPathsForPrefetching:@[]];
            [pref setFetchBatchSize:2];
            r = [ctx executeFetchRequest:pref error:&e];
            val("fetch.prefetch.count", @([r count]));
        });

        runSection("fetched-property", ^{
            NSEntityDescription *p = [[NSEntityDescription alloc] init];
            [p setName:@"Person"];
            [p setManagedObjectClassName:@"NSManagedObject"];
            NSFetchRequest *fp = [[NSFetchRequest alloc] init];
            [fp setEntity:p];
            [fp setPredicate:[NSPredicate predicateWithFormat:@"age >= 30"]];
            NSFetchedPropertyDescription *fpd = [[NSFetchedPropertyDescription alloc] init];
            [fpd setName:@"adults"];
            [fpd setFetchRequest:fp];
            [fp release];
            [p setProperties:@[attr(@"name", NSStringAttributeType, NO),
                               attr(@"age", NSInteger32AttributeType, NO),
                               fpd]];
            NSManagedObjectModel *m = [[NSManagedObjectModel alloc] init];
            [m setEntities:@[p]];
            [p release];
            [fpd release];
            NSPersistentStoreCoordinator *coord = nil;
            NSManagedObjectContext *ctx = ctxWithModel(m, &coord);
            insertPerson(ctx, @"young", 20, nil);
            insertPerson(ctx, @"old1", 40, nil);
            insertPerson(ctx, @"old2", 50, nil);
            NSError *e = nil;
            val("fp.setup.save", @([ctx save:&e]));
            NSFetchRequest *fr = [NSFetchRequest fetchRequestWithEntityName:@"Person"];
            [fr setPredicate:[NSPredicate predicateWithFormat:@"name == %@", @"young"]];
            NSManagedObject *young = [[ctx executeFetchRequest:fr error:&e] objectAtIndex:0];
            id adults = [young valueForKey:@"adults"];
            printf("fp.adults.isArray = %d count = %lu\n", [adults isKindOfClass:[NSArray class]], (unsigned long)[adults count]);
            printf("fp.adults.names = %s\n", [[[[adults valueForKey:@"name"] sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","] UTF8String]);
        });

        printf("FAILS %d\n", fails);
    }
    return fails != 0;
}
