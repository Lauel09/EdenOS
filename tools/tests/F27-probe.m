// SPDX-License-Identifier: MPL-2.0
// F27: CoreData breadth 2 probe. Runs the same checks on the macOS host (golden)
// and in the guest; --check <golden> requires every host check to pass here.
#import <Foundation/Foundation.h>
#import <CoreData/CoreData.h>
#import <Foundation/NSExpression.h>
#import <Foundation/NSComparisonPredicate.h>
#import <Foundation/NSCompoundPredicate.h>

static int gFail = 0;
static NSMutableArray *gOrder = nil;
static NSMutableDictionary *gResults = nil;

static void ck(const char *name, BOOL ok) {
    printf("F27-CHECK %s %s\n", name, ok ? "PASS" : "FAIL");
    fflush(stdout);
    NSString *key = [NSString stringWithUTF8String:name];
    [gOrder addObject:key];
    [gResults setObject:(ok ? @"PASS" : @"FAIL") forKey:key];
    if (!ok) gFail++;
}

static void cks(const char *name, id got, id want) {
    BOOL ok = (got == want) || (got != nil && want != nil && [got isEqual:want]);
    ck(name, ok);
    if (!ok) {
        printf("F27-DIFF %s got=%s want=%s\n", name,
               got ? [[got description] UTF8String] : "(nil)",
               want ? [[want description] UTF8String] : "(nil)");
        fflush(stdout);
    }
}

static void cki(const char *name, long got, long want) {
    BOOL ok = (got == want);
    ck(name, ok);
    if (!ok) {
        printf("F27-DIFF %s got=%ld want=%ld\n", name, got, want);
        fflush(stdout);
    }
}

static int checkGolden(NSString *path) {
    NSString *text = [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:NULL];
    if (text == nil) {
        printf("F27-RESULT FAIL (cannot read golden %s)\n", [path UTF8String]);
        return 1;
    }
    int bad = 0, n = 0;
    for (NSString *line in [text componentsSeparatedByString:@"\n"]) {
        if (![line hasPrefix:@"F27-CHECK "]) continue;
        NSArray *parts = [line componentsSeparatedByString:@" "];
        if ([parts count] < 3) continue;
        NSString *name = [parts objectAtIndex:1];
        NSString *want = [parts objectAtIndex:2];
        NSString *got = [gResults objectForKey:name];
        n++;
        if (![want isEqual:@"PASS"]) continue;
        if (got == nil) {
            printf("F27-DIFF %s missing in guest\n", [name UTF8String]);
            bad++;
        } else if (![got isEqual:@"PASS"]) {
            printf("F27-DIFF %s host=PASS guest=%s\n", [name UTF8String], [got UTF8String]);
            bad++;
        }
    }
    printf("F27-GOLDEN checks=%d diffs=%d\n", n, bad);
    if (bad == 0 && gFail == 0) {
        printf("F27-RESULT PASS\n");
        return 0;
    }
    printf("F27-RESULT FAIL\n");
    return 1;
}

static void rmrf(NSString *path) {
    [[NSFileManager defaultManager] removeItemAtPath:path error:NULL];
}

static NSAttributeDescription *attr(NSString *name, NSAttributeType type, BOOL optional) {
    NSAttributeDescription *a = [[NSAttributeDescription alloc] init];
    [a setName:name];
    [a setAttributeType:type];
    [a setOptional:optional];
    return a;
}

// Builds the shared F27 model: Department <-> Person, Person tags (ordered) <-> Tag.
static NSManagedObjectModel *buildModel(void) {
    NSAttributeDescription *deptName = attr(@"name", NSStringAttributeType, NO);
    NSAttributeDescription *personName = attr(@"name", NSStringAttributeType, NO);
    NSAttributeDescription *personAge = attr(@"age", NSInteger32AttributeType, YES);
    [personAge setDefaultValue:[NSNumber numberWithInt:0]];
    [personAge setValidationPredicates:[NSArray arrayWithObjects:
                                        [NSPredicate predicateWithFormat:@"SELF >= 1"],
                                        [NSPredicate predicateWithFormat:@"SELF <= 200"], nil]
               withValidationWarnings:[NSArray arrayWithObjects:@"min", @"max", nil]];
    NSAttributeDescription *tagLabel = attr(@"label", NSStringAttributeType, YES);

    NSEntityDescription *department = [[NSEntityDescription alloc] init];
    [department setName:@"Department"];
    [department setManagedObjectClassName:@"NSManagedObject"];
    NSEntityDescription *person = [[NSEntityDescription alloc] init];
    [person setName:@"Person"];
    [person setManagedObjectClassName:@"NSManagedObject"];
    NSEntityDescription *tag = [[NSEntityDescription alloc] init];
    [tag setName:@"Tag"];
    [tag setManagedObjectClassName:@"NSManagedObject"];

    NSRelationshipDescription *departmentRel = [[NSRelationshipDescription alloc] init];
    [departmentRel setName:@"department"];
    [departmentRel setDestinationEntity:department];
    [departmentRel setMinCount:0];
    [departmentRel setMaxCount:1];
    [departmentRel setOptional:YES];
    [departmentRel setDeleteRule:NSNullifyDeleteRule];

    NSRelationshipDescription *employeesRel = [[NSRelationshipDescription alloc] init];
    [employeesRel setName:@"employees"];
    [employeesRel setDestinationEntity:person];
    [employeesRel setMinCount:0];
    [employeesRel setMaxCount:0];
    [employeesRel setOptional:YES];
    [employeesRel setDeleteRule:NSDenyDeleteRule];
    [departmentRel setInverseRelationship:employeesRel];
    [employeesRel setInverseRelationship:departmentRel];

    NSRelationshipDescription *tagsRel = [[NSRelationshipDescription alloc] init];
    [tagsRel setName:@"tags"];
    [tagsRel setDestinationEntity:tag];
    [tagsRel setMinCount:0];
    [tagsRel setMaxCount:0];
    [tagsRel setOptional:YES];
    [tagsRel setDeleteRule:NSCascadeDeleteRule];
    [tagsRel setOrdered:YES];

    NSRelationshipDescription *ownerRel = [[NSRelationshipDescription alloc] init];
    [ownerRel setName:@"owner"];
    [ownerRel setDestinationEntity:person];
    [ownerRel setMinCount:0];
    [ownerRel setMaxCount:1];
    [ownerRel setOptional:YES];
    [ownerRel setDeleteRule:NSNullifyDeleteRule];
    [tagsRel setInverseRelationship:ownerRel];
    [ownerRel setInverseRelationship:tagsRel];

    [department setProperties:[NSArray arrayWithObjects:deptName, employeesRel, nil]];
    [person setProperties:[NSArray arrayWithObjects:personName, personAge, departmentRel, tagsRel, nil]];
    [tag setProperties:[NSArray arrayWithObjects:tagLabel, ownerRel, nil]];

    NSManagedObjectModel *model = [[NSManagedObjectModel alloc] init];
    [model setEntities:[NSArray arrayWithObjects:person, department, tag, nil]];
    return model;
}

// G1: fetch request result types.
static void g1_fetch_result_types(NSManagedObjectContext *ctx, NSEntityDescription *person) {
    NSManagedObject *alice = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [alice setValue:@"Alice" forKey:@"name"];
    [alice setValue:[NSNumber numberWithInt:30] forKey:@"age"];
    NSManagedObject *bob = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [bob setValue:@"Bob" forKey:@"name"];
    [bob setValue:[NSNumber numberWithInt:25] forKey:@"age"];
    [ctx save:NULL];

    NSFetchRequest *fr = [[NSFetchRequest alloc] init];
    [fr setEntity:person];
    cki("G1-01-default-resulttype", [fr resultType], NSManagedObjectResultType);
    ck("G1-02-default-pending", [fr includesPendingChanges]);
    ck("G1-03-default-subentities", [fr includesSubentities]);
    ck("G1-04-default-faults", [fr returnsObjectsAsFaults]);
    ck("G1-05-default-propertyvalues", [fr includesPropertyValues]);

    NSArray *objects = [ctx executeFetchRequest:fr error:NULL];
    cki("G1-06-object-fetch", [objects count], 2);

    [fr setResultType:NSManagedObjectIDResultType];
    NSArray *ids = [ctx executeFetchRequest:fr error:NULL];
    NSMutableSet *wantIDs = [NSMutableSet set];
    for (NSManagedObject *o in objects) [wantIDs addObject:[o objectID]];
    cki("G1-07-id-fetch-count", [ids count], 2);
    ck("G1-08-id-fetch-set", [[NSSet setWithArray:ids] isEqual:wantIDs]);
    ck("G1-09-id-uri-roundtrip", ids.count > 0 && [[ctx persistentStoreCoordinator] managedObjectIDForURIRepresentation:
                                                    [[ids objectAtIndex:0] URIRepresentation]] != nil);

    [fr setResultType:NSDictionaryResultType];
    NSArray *dicts = [ctx executeFetchRequest:fr error:NULL];
    cki("G1-10-dict-nilprops-count", [dicts count], 2);
    ck("G1-11-dict-nilprops-keys", [[NSSet setWithArray:[[dicts objectAtIndex:0] allKeys]] isEqual:
                                   [NSSet setWithObjects:@"name", @"age", nil]]);

    [fr setPropertiesToFetch:[NSArray arrayWithObject:@"name"]];
    dicts = [ctx executeFetchRequest:fr error:NULL];
    ck("G1-12-dict-name-only", [[dicts objectAtIndex:0] objectForKey:@"name"] != nil &&
       [[dicts objectAtIndex:0] objectForKey:@"age"] == nil);
    cki("G1-13-dict-name-count", [dicts count], 2);

    NSExpressionDescription *ed = [[NSExpressionDescription alloc] init];
    [ed setName:@"doubleAge"];
    [ed setExpression:[NSExpression expressionForFunction:@"multiply:by:" arguments:
                       [NSArray arrayWithObjects:[NSExpression expressionForKeyPath:@"age"],
                        [NSExpression expressionForConstantValue:[NSNumber numberWithInt:2]], nil]]];
    [ed setExpressionResultType:NSInteger64AttributeType];
    [fr setPropertiesToFetch:[NSArray arrayWithObject:ed]];
    dicts = [ctx executeFetchRequest:fr error:NULL];
    ck("G1-14-dict-expr-count", [dicts count] == 2);
    ck("G1-15-dict-expr-value", [[dicts objectAtIndex:0] objectForKey:@"doubleAge"] != nil &&
       [[dicts objectAtIndex:1] objectForKey:@"doubleAge"] != nil);

    [fr setResultType:NSCountResultType];
    [fr setPropertiesToFetch:nil];
    NSArray *counts = [ctx executeFetchRequest:fr error:NULL];
    cki("G1-16-count-result-count", [counts count], 1);
    cki("G1-17-count-result-value", [[counts objectAtIndex:0] intValue], 2);

    [fr setResultType:NSDictionaryResultType];
    [fr setPropertiesToFetch:[NSArray arrayWithObject:@"name"]];
    [fr setReturnsDistinctResults:YES];
    NSManagedObject *dup = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [dup setValue:@"Alice" forKey:@"name"];
    dicts = [ctx executeFetchRequest:fr error:NULL];
    cki("G1-18-distinct", [dicts count], 2);
    [ctx rollback];

    [fr setResultType:NSManagedObjectResultType];
    [fr setReturnsDistinctResults:NO];
    [fr setPropertiesToFetch:nil];
    [fr setFetchLimit:1];
    cki("G1-19-limit", [[ctx executeFetchRequest:fr error:NULL] count], 1);
    [fr setFetchOffset:1];
    cki("G1-20-limit-offset", [[ctx executeFetchRequest:fr error:NULL] count], 1);
    [fr setFetchLimit:0];
    [fr setFetchOffset:0];
}

// G2: expression descriptions and NSExpression predicates.
static void g2_expressions(NSManagedObjectContext *ctx, NSEntityDescription *person) {
    NSFetchRequest *fr = [[NSFetchRequest alloc] init];
    [fr setEntity:person];
    [fr setSortDescriptors:[NSArray arrayWithObject:[NSSortDescriptor sortDescriptorWithKey:@"age" ascending:YES]]];
    [fr setPredicate:[NSPredicate predicateWithFormat:@"age > 20 + 5"]];
    NSArray *r = [ctx executeFetchRequest:fr error:NULL];
    cki("G2-01-format-expr", [r count], 1);

    [fr setPredicate:[NSPredicate predicateWithFormat:@"age > %@", [NSNumber numberWithInt:26]]];
    r = [ctx executeFetchRequest:fr error:NULL];
    cki("G2-02-format-constant", [r count], 1);

    NSExpression *lhs = [NSExpression expressionForKeyPath:@"age"];
    NSExpression *rhs = [NSExpression expressionForConstantValue:[NSNumber numberWithInt:26]];
    NSComparisonPredicate *cp = [NSComparisonPredicate predicateWithLeftExpression:lhs rightExpression:rhs
                                                                         modifier:NSDirectPredicateModifier
                                                                             type:NSGreaterThanPredicateOperatorType
                                                                          options:0];
    NSManagedObject *alice = nil;
    for (NSManagedObject *o in [ctx executeFetchRequest:fr error:NULL])
        if ([[o valueForKey:@"name"] isEqual:@"Alice"]) alice = o;
    ck("G2-03-comparison-expr", alice != nil && [cp evaluateWithObject:alice]);

    NSCompoundPredicate *compound = [NSCompoundPredicate andPredicateWithSubpredicates:
                                     [NSArray arrayWithObjects:[NSPredicate predicateWithFormat:@"age >= 25"],
                                      [NSPredicate predicateWithFormat:@"name BEGINSWITH 'A'"], nil]];
    ck("G2-04-compound", [compound evaluateWithObject:alice]);
    ck("G2-05-expression-type-keypath", [lhs expressionType] == NSKeyPathExpressionType);
    ck("G2-06-expression-type-constant", [rhs expressionType] == NSConstantValueExpressionType);

    NSExpression *fn = [NSExpression expressionForFunction:@"multiply:by:" arguments:
                        [NSArray arrayWithObjects:lhs, [NSExpression expressionForConstantValue:[NSNumber numberWithInt:3]], nil]];
    cki("G2-07-function-eval", [[fn expressionValueWithObject:alice context:nil] intValue], 90);

    [fr setPredicate:nil];
    NSExpressionDescription *ed = [[NSExpressionDescription alloc] init];
    [ed setName:@"plusOne"];
    [ed setExpression:[NSExpression expressionForFunction:@"add:to:" arguments:
                       [NSArray arrayWithObjects:[NSExpression expressionForKeyPath:@"age"],
                        [NSExpression expressionForConstantValue:[NSNumber numberWithInt:1]], nil]]];
    [ed setExpressionResultType:NSInteger32AttributeType];
    [fr setResultType:NSDictionaryResultType];
    [fr setPropertiesToFetch:[NSArray arrayWithObject:ed]];
    NSArray *dicts = [ctx executeFetchRequest:fr error:NULL];
    cki("G2-08-fetch-description-count", [dicts count], 2);
    cki("G2-09-fetch-description-first", [[[dicts objectAtIndex:0] objectForKey:@"plusOne"] intValue], 26);
    ck("G2-10-description-name", [[ed name] isEqual:@"plusOne"]);
    cki("G2-11-description-resulttype", [ed expressionResultType], NSInteger32AttributeType);

    [fr setPropertiesToFetch:[NSArray arrayWithObjects:@"name", ed, nil]];
    dicts = [ctx executeFetchRequest:fr error:NULL];
    ck("G2-12-fetch-name-and-expr", [[dicts objectAtIndex:0] objectForKey:@"name"] != nil &&
       [[dicts objectAtIndex:0] objectForKey:@"plusOne"] != nil);
}

// G3: attribute validation.
static void g3_validation(NSManagedObjectContext *ctx, NSEntityDescription *person) {
    NSManagedObject *bad = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [bad setValue:@"Bad" forKey:@"name"];
    [bad setValue:[NSNumber numberWithInt:500] forKey:@"age"];
    NSError *err = nil;
    BOOL ok = [bad validateForInsert:&err];
    ck("G3-01-range-invalid", !ok);
    cki("G3-02-range-code", err ? (long)[err code] : -1, 1550);
    cks("G3-03-range-key", err ? [[err userInfo] objectForKey:@"NSValidationErrorKey"] : nil, @"age");

    id v = [NSNumber numberWithInt:500];
    err = nil;
    ck("G3-04-validate-value", ![bad validateValue:&v forKey:@"age" error:&err]);

    [bad setValue:[NSNumber numberWithInt:30] forKey:@"age"];
    err = nil;
    ck("G3-05-range-valid", [bad validateForInsert:&err]);

    BOOL raised = NO;
    @try { [bad setValue:@"notanumber" forKey:@"age"]; }
    @catch (NSException *e) { raised = [[e name] isEqual:NSInvalidArgumentException]; }
    ck("G3-06-value-class-raise", raised);
    [bad setValue:[NSNumber numberWithInt:30] forKey:@"age"];

    NSManagedObject *missing = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [missing setValue:[NSNumber numberWithInt:5] forKey:@"age"];
    err = nil;
    ok = [missing validateForInsert:&err];
    ck("G3-07-required-invalid", !ok);
    cki("G3-08-required-code", err ? (long)[err code] : -1, 1570);
    cks("G3-09-required-key", err ? [[err userInfo] objectForKey:@"NSValidationErrorKey"] : nil, @"name");
    [missing setValue:@"M" forKey:@"name"];
    err = nil;
    ck("G3-10-required-valid", [missing validateForInsert:&err]);

    NSManagedObject *invalid = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [invalid setValue:@"Inv" forKey:@"name"];
    [invalid setValue:[NSNumber numberWithInt:999] forKey:@"age"];
    err = nil;
    ok = [ctx save:&err];
    ck("G3-11-save-invalid", !ok);
    cki("G3-12-save-invalid-code", err ? (long)[err code] : -1, 1550);
    [ctx rollback];
    err = nil;
    ck("G3-13-save-valid", [ctx save:&err]);
}

// G4: delete rules, relationship ordering, inverse maintenance.
static void g4_relationships(void) {
    NSPersistentStoreCoordinator *pc = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:buildModel()];
    [pc addPersistentStoreWithType:NSInMemoryStoreType configuration:nil URL:nil options:nil error:NULL];
    NSManagedObjectContext *ctx = [[NSManagedObjectContext alloc] init];
    [ctx setPersistentStoreCoordinator:pc];
    NSManagedObject *dept = [NSEntityDescription insertNewObjectForEntityForName:@"Department" inManagedObjectContext:ctx];
    [dept setValue:@"D1" forKey:@"name"];
    NSManagedObject *emp = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [emp setValue:@"E1" forKey:@"name"];
    [emp setValue:[NSNumber numberWithInt:5] forKey:@"age"];
    [emp setValue:dept forKey:@"department"];
    cki("G4-01-inverse-count", [[dept valueForKey:@"employees"] count], 1);
    ck("G4-02-inverse-contains", [[dept valueForKey:@"employees"] containsObject:emp]);
    ck("G4-03-toone-not-tomany", ![[[emp entity] relationshipsByName] objectForKey:@"department"] == nil &&
       ![[[[emp entity] relationshipsByName] objectForKey:@"department"] isToMany]);
    ck("G4-04-tomany", [[[[emp entity] relationshipsByName] objectForKey:@"tags"] isToMany]);
    ck("G4-05-ordered-flag", [[[[emp entity] relationshipsByName] objectForKey:@"tags"] isOrdered]);
    cki("G4-06-delete-rule-cascade", [[[[emp entity] relationshipsByName] objectForKey:@"tags"] deleteRule], NSCascadeDeleteRule);
    cki("G4-07-delete-rule-deny", [[[[dept entity] relationshipsByName] objectForKey:@"employees"] deleteRule], NSDenyDeleteRule);
    [ctx save:NULL];

    [ctx deleteObject:dept];
    NSError *err = nil;
    BOOL ok = [ctx save:&err];
    ck("G4-08-deny-save", !ok);
    cki("G4-09-deny-code", err ? (long)[err code] : -1, 1600);
    printf("F27-INFO deny userInfo=%s\n", err ? [[[err userInfo] description] UTF8String] : "-");
    fflush(stdout);
    [ctx rollback];

    NSManagedObject *t1 = [NSEntityDescription insertNewObjectForEntityForName:@"Tag" inManagedObjectContext:ctx];
    [t1 setValue:@"t1" forKey:@"label"];
    NSManagedObject *t2 = [NSEntityDescription insertNewObjectForEntityForName:@"Tag" inManagedObjectContext:ctx];
    [t2 setValue:@"t2" forKey:@"label"];
    NSManagedObject *p2 = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [p2 setValue:@"P2" forKey:@"name"];
    [p2 setValue:[NSNumber numberWithInt:6] forKey:@"age"];
    NSMutableOrderedSet *os = [NSMutableOrderedSet orderedSet];
    [os addObject:t1];
    [os addObject:t2];
    [p2 setValue:os forKey:@"tags"];
    id got = [p2 valueForKey:@"tags"];
    ck("G4-10-ordered-set", [got isKindOfClass:[NSOrderedSet class]]);
    cki("G4-11-ordered-count", [got count], 2);
    cks("G4-12-ordered-first", [[got objectAtIndex:0] valueForKey:@"label"], @"t1");
    cks("G4-13-inverse-owner", [t1 valueForKey:@"owner"], p2);
    [ctx save:NULL];

    NSManagedObjectID *p2id = [p2 objectID];
    [ctx deleteObject:p2];
    [ctx save:NULL];
    NSFetchRequest *fr = [[NSFetchRequest alloc] init];
    [fr setEntity:[NSEntityDescription entityForName:@"Tag" inManagedObjectContext:ctx]];
    cki("G4-14-cascade-tags", [[ctx executeFetchRequest:fr error:NULL] count], 0);
    ck("G4-15-deleted-id", [ctx objectWithID:p2id] != nil);
}

// G5: merge policy.
static void g5_merge_policy(void) {
    NSManagedObjectModel *model = buildModel();
    NSString *path = @"/tmp/F27-merge.sqlite";
    rmrf(path);
    rmrf([path stringByAppendingString:@"-wal"]);
    rmrf([path stringByAppendingString:@"-shm"]);
    NSURL *url = [NSURL fileURLWithPath:path];
    NSPersistentStoreCoordinator *pc = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model];
    [pc addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:url options:nil error:NULL];

    NSManagedObjectContext *c1 = [[NSManagedObjectContext alloc] init];
    [c1 setPersistentStoreCoordinator:pc];
    NSManagedObject *m = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:c1];
    [m setValue:@"M" forKey:@"name"];
    [m setValue:[NSNumber numberWithInt:10] forKey:@"age"];
    [c1 save:NULL];
    NSManagedObjectID *mid = [m objectID];

    NSManagedObjectContext *c2 = [[NSManagedObjectContext alloc] init];
    [c2 setPersistentStoreCoordinator:pc];
    NSManagedObject *m2 = [c2 objectWithID:mid];
    [m2 valueForKey:@"name"];
    NSManagedObjectContext *c3 = [[NSManagedObjectContext alloc] init];
    [c3 setPersistentStoreCoordinator:pc];
    NSManagedObject *m3 = [c3 objectWithID:mid];
    [m3 valueForKey:@"name"];
    [m2 setValue:@"M2" forKey:@"name"];
    [m2 setValue:[NSNumber numberWithInt:20] forKey:@"age"];
    [c2 save:NULL];

    NSManagedObjectContext *fresh = [[NSManagedObjectContext alloc] init];
    [fresh setPersistentStoreCoordinator:pc];

    [m3 setValue:@"M3" forKey:@"name"];
    NSError *err = nil;
    BOOL saved = [c3 save:&err];
    ck("G5-01-error-policy-default", [[c3 mergePolicy] isEqual:NSErrorMergePolicy]);
    ck("G5-02-error-policy-save", !saved);
    cki("G5-03-error-policy-code", err ? (long)[err code] : -1, 133020);
    cki("G5-04-error-policy-conflicts", err ? (int)[[[err userInfo] objectForKey:@"conflictList"] count] : -1, 1);
    NSManagedObject *check = [fresh objectWithID:mid];
    cks("G5-05-error-policy-store", [check valueForKey:@"name"], @"M2");

    [m3 setValue:@"M3" forKey:@"name"];
    [c3 setMergePolicy:NSMergePolicy.overwriteMergePolicy];
    err = nil;
    saved = [c3 save:&err];
    ck("G5-06-overwrite-save", saved);
    check = [[[NSManagedObjectContext alloc] init] autorelease];
    [(NSManagedObjectContext *)check setPersistentStoreCoordinator:pc];
    cks("G5-07-overwrite-store", [[(NSManagedObjectContext *)check objectWithID:mid] valueForKey:@"name"], @"M3");

    NSManagedObjectContext *c4 = [[NSManagedObjectContext alloc] init];
    [c4 setPersistentStoreCoordinator:pc];
    NSManagedObject *m4 = [c4 objectWithID:mid];
    [m4 valueForKey:@"name"];
    NSManagedObjectContext *c5 = [[NSManagedObjectContext alloc] init];
    [c5 setPersistentStoreCoordinator:pc];
    NSManagedObject *m5 = [c5 objectWithID:mid];
    [m5 valueForKey:@"name"];
    [m4 setValue:@"C4" forKey:@"name"];
    [c4 save:NULL];
    [m5 setValue:[NSNumber numberWithInt:55] forKey:@"age"];
    [c5 setMergePolicy:NSMergePolicy.mergeByPropertyObjectTrumpMergePolicy];
    err = nil;
    saved = [c5 save:&err];
    ck("G5-08-objecttrump-save", saved);
    cks("G5-09-objecttrump-unchanged", [m5 valueForKey:@"name"], @"C4");
    cki("G5-10-objecttrump-changed", [[m5 valueForKey:@"age"] intValue], 55);
    NSManagedObjectContext *c6 = [[NSManagedObjectContext alloc] init];
    [c6 setPersistentStoreCoordinator:pc];
    cks("G5-11-objecttrump-store", [[c6 objectWithID:mid] valueForKey:@"name"], @"C4");

    NSManagedObjectContext *c7 = [[NSManagedObjectContext alloc] init];
    [c7 setPersistentStoreCoordinator:pc];
    NSManagedObject *m7 = [c7 objectWithID:mid];
    [m7 valueForKey:@"name"];
    NSManagedObjectContext *c8 = [[NSManagedObjectContext alloc] init];
    [c8 setPersistentStoreCoordinator:pc];
    NSManagedObject *m8 = [c8 objectWithID:mid];
    [m8 valueForKey:@"name"];
    [m7 setValue:@"C7" forKey:@"name"];
    [c7 save:NULL];
    [m8 setValue:@"C8" forKey:@"name"];
    [c8 setMergePolicy:NSMergePolicy.mergeByPropertyStoreTrumpMergePolicy];
    err = nil;
    saved = [c8 save:&err];
    ck("G5-12-storetrump-save", saved);
    NSManagedObjectContext *c9 = [[NSManagedObjectContext alloc] init];
    [c9 setPersistentStoreCoordinator:pc];
    cks("G5-13-storetrump-store", [[c9 objectWithID:mid] valueForKey:@"name"], @"C7");
    cki("G5-14-merge-policy-type", [[NSMergePolicy overwriteMergePolicy] mergeType], NSOverwriteMergePolicyType);
}

// G6: NSFetchedResultsController ordering and sections.
static void g6_frc(NSManagedObjectContext *ctx, NSEntityDescription *person) {
    [ctx save:NULL];
    NSFetchRequest *fr = [[NSFetchRequest alloc] init];
    [fr setEntity:person];
    [fr setSortDescriptors:[NSArray arrayWithObjects:
                            [NSSortDescriptor sortDescriptorWithKey:@"name" ascending:YES],
                            [NSSortDescriptor sortDescriptorWithKey:@"age" ascending:YES], nil]];
    NSFetchedResultsController *frc = [[NSFetchedResultsController alloc] initWithFetchRequest:fr
                                                                       managedObjectContext:ctx
                                                                         sectionNameKeyPath:nil
                                                                                  cacheName:nil];
    NSError *err = nil;
    BOOL ok = [frc performFetch:&err];
    ck("G6-01-perform", ok && err == nil);
    cki("G6-02-objects", [[frc fetchedObjects] count], 2);
    cks("G6-03-order-first", [[[frc fetchedObjects] objectAtIndex:0] valueForKey:@"name"], @"Alice");
    cki("G6-04-sections", [[frc sections] count], 1);
    id sec = [[frc sections] objectAtIndex:0];
    cki("G6-05-section-objects", [sec numberOfObjects], 2);
    NSIndexPath *ip = [frc indexPathForObject:[[frc fetchedObjects] objectAtIndex:1]];
    ck("G6-06-indexpath-roundtrip", ip != nil && [frc objectAtIndexPath:ip] == [[frc fetchedObjects] objectAtIndex:1]);

    NSFetchedResultsController *frc2 = [[NSFetchedResultsController alloc] initWithFetchRequest:fr
                                                                        managedObjectContext:ctx
                                                                          sectionNameKeyPath:@"name"
                                                                                   cacheName:nil];
    err = nil;
    ok = [frc2 performFetch:&err];
    ck("G6-07-perform-sectioned", ok && err == nil);
    cki("G6-08-sectioned-count", [[frc2 sections] count], 2);
    cks("G6-09-section0-name", [[[frc2 sections] objectAtIndex:0] name], @"Alice");
    cks("G6-10-section1-name", [[[frc2 sections] objectAtIndex:1] name], @"Bob");
    cki("G6-11-section0-objects", [[[frc2 sections] objectAtIndex:0] numberOfObjects], 1);
    cks("G6-12-section-index-title", [[[frc2 sections] objectAtIndex:0] indexTitle], @"A");
    cki("G6-13-section-index-titles", [[frc2 sectionIndexTitles] count], 2);
    cks("G6-14-section-name-keypath", [frc2 sectionNameKeyPath], @"name");
}


static int gPolicyCalls = 0;

@interface F27Policy : NSEntityMigrationPolicy
@end

@implementation F27Policy
- (BOOL)createDestinationInstancesForSourceInstance:(NSManagedObject *)source entityMapping:(NSEntityMapping *)mapping manager:(NSMigrationManager *)manager error:(NSError **)error {
    gPolicyCalls++;
    return [super createDestinationInstancesForSourceInstance:source entityMapping:mapping manager:manager error:error];
}
@end

static NSManagedObjectModel *buildMigrationModel(int version) {
    NSAttributeDescription *name = attr(@"name", NSStringAttributeType, NO);
    NSAttributeDescription *age = attr(@"age", NSInteger32AttributeType, YES);
    NSEntityDescription *person = [[NSEntityDescription alloc] init];
    [person setName:@"Person"];
    [person setManagedObjectClassName:@"NSManagedObject"];
    NSMutableArray *properties = [NSMutableArray arrayWithObjects:name, age, nil];
    if(version >= 2)
        [properties addObject:attr(@"extra", NSStringAttributeType, YES)];
    [person setProperties:properties];
    NSManagedObjectModel *model = [[NSManagedObjectModel alloc] init];
    [model setEntities:[NSArray arrayWithObject:person]];
    return model;
}

// G7: model versioning, store metadata, compatibility, lightweight migration, mapping/migration.
static void g7_model_metadata_migration(void) {
    NSManagedObjectModel *modelA = buildMigrationModel(1);
    NSManagedObjectModel *modelB = buildMigrationModel(2);
    NSEntityDescription *personA = [[modelA entitiesByName] objectForKey:@"Person"];
    NSEntityDescription *personB = [[modelB entitiesByName] objectForKey:@"Person"];

    cki("G7-01-model-hashes-count", [[modelA entityVersionHashesByName] count], 1);
    ck("G7-02-entity-versionhash", [personA versionHash] != nil && [[personA versionHash] length] == 32);
    ck("G7-03-versionhash-stable", [[[[buildMigrationModel(1) entitiesByName] objectForKey:@"Person"] versionHash] isEqual:[personA versionHash]]);
    ck("G7-04-versionhash-changes", ![[personB versionHash] isEqual:[personA versionHash]]);
    [modelA setVersionIdentifiers:[NSSet setWithObjects:@"v7", @"base", nil]];
    cki("G7-05-versionidentifiers", [[modelA versionIdentifiers] count], 2);

    NSString *path = @"/tmp/F27-g7.sqlite";
    rmrf(path);
    rmrf([path stringByAppendingString:@"-wal"]);
    rmrf([path stringByAppendingString:@"-shm"]);
    NSURL *url = [NSURL fileURLWithPath:path];

    NSPersistentStoreCoordinator *pcA = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:modelA];
    NSError *err = nil;
    NSPersistentStore *storeA = [pcA addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:url options:nil error:&err];
    ck("G7-06-storeA-open", storeA != nil && err == nil);
    NSDictionary *metadata = [NSPersistentStoreCoordinator metadataForPersistentStoreOfType:NSSQLiteStoreType URL:url error:NULL];
    ck("G7-07-metadata-hashes", [metadata objectForKey:NSStoreModelVersionHashesKey] != nil);
    ck("G7-08-metadata-type", [[metadata objectForKey:NSStoreTypeKey] isEqual:NSSQLiteStoreType]);
    ck("G7-09-metadata-identifiers", [[metadata objectForKey:NSStoreModelVersionIdentifiersKey] containsObject:@"v7"]);
    ck("G7-10-compatible-same", [modelA isConfiguration:nil compatibleWithStoreMetadata:metadata]);
    ck("G7-11-compatible-changed", ![modelB isConfiguration:nil compatibleWithStoreMetadata:metadata]);

    NSManagedObjectContext *ctxA = [[NSManagedObjectContext alloc] init];
    [ctxA setPersistentStoreCoordinator:pcA];
    NSManagedObject *row = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctxA];
    [row setValue:@"L" forKey:@"name"];
    [row setValue:[NSNumber numberWithInt:7] forKey:@"age"];
    [ctxA save:NULL];
    [pcA removePersistentStore:storeA error:NULL];

    NSPersistentStoreCoordinator *pcBad = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:modelB];
    err = nil;
    NSPersistentStore *badStore = [pcBad addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:url options:nil error:&err];
    ck("G7-12-incompatible-open", badStore == nil);
    cki("G7-13-incompatible-code", err ? (long)[err code] : -1, 134100);

    NSDictionary *options = [NSDictionary dictionaryWithObjectsAndKeys:
                             [NSNumber numberWithBool:YES], NSMigratePersistentStoresAutomaticallyOption,
                             [NSNumber numberWithBool:YES], NSInferMappingModelAutomaticallyOption, nil];
    NSPersistentStoreCoordinator *pcB = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:modelB];
    err = nil;
    NSPersistentStore *storeB = [pcB addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:url options:options error:&err];
    ck("G7-14-lightweight-open", storeB != nil && err == nil);
    NSManagedObjectContext *ctxB = [[NSManagedObjectContext alloc] init];
    [ctxB setPersistentStoreCoordinator:pcB];
    NSFetchRequest *fr = [[NSFetchRequest alloc] init];
    [fr setEntity:personB];
    NSArray *rows = [ctxB executeFetchRequest:fr error:NULL];
    cki("G7-15-lightweight-count", [rows count], 1);
    cks("G7-16-lightweight-name", [rows count] ? [[rows objectAtIndex:0] valueForKey:@"name"] : nil, @"L");
    cki("G7-17-lightweight-age", [rows count] ? [[[rows objectAtIndex:0] valueForKey:@"age"] intValue] : -1, 7);
    ck("G7-18-lightweight-extra-nil", [rows count] ? [[rows objectAtIndex:0] valueForKey:@"extra"] == nil : NO);
    [pcB removePersistentStore:storeB error:NULL];

    // explicit migration manager
    NSString *path2 = @"/tmp/F27-g7b.sqlite";
    NSString *path3 = @"/tmp/F27-g7c.sqlite";
    rmrf(path2); rmrf(path3);
    rmrf([path2 stringByAppendingString:@"-wal"]);
    rmrf([path3 stringByAppendingString:@"-wal"]);
    NSPersistentStoreCoordinator *pcA2 = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:modelA];
    NSPersistentStore *storeA2 = [pcA2 addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:[NSURL fileURLWithPath:path2] options:nil error:NULL];
    NSManagedObjectContext *ctxA2 = [[NSManagedObjectContext alloc] init];
    [ctxA2 setPersistentStoreCoordinator:pcA2];
    NSManagedObject *row2 = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctxA2];
    [row2 setValue:@"M" forKey:@"name"];
    [row2 setValue:[NSNumber numberWithInt:9] forKey:@"age"];
    [ctxA2 save:NULL];
    [pcA2 removePersistentStore:storeA2 error:NULL];

    err = nil;
    NSMappingModel *mm = [NSMappingModel inferredMappingModelForSourceModel:modelA destinationModel:modelB error:&err];
    ck("G7-19-inferred-mapping", mm != nil && err == nil);
    cki("G7-20-inferred-count", [[mm entityMappings] count], 1);
    NSEntityMapping *em = [[mm entityMappings] count] ? [[mm entityMappings] objectAtIndex:0] : nil;
    cks("G7-21-mapping-source", [em sourceEntityName], @"Person");
    cks("G7-22-mapping-dest", [em destinationEntityName], @"Person");
    [em setEntityMigrationPolicyClassName:@"F27Policy"];

    gPolicyCalls = 0;
    NSMigrationManager *manager = [[NSMigrationManager alloc] initWithSourceModel:modelA destinationModel:modelB];
    [manager setUsesStoreSpecificMigrationManager:NO];
    err = nil;
    BOOL migrated = [manager migrateStoreFromURL:[NSURL fileURLWithPath:path2] type:NSSQLiteStoreType options:nil
                               withMappingModel:mm toDestinationURL:[NSURL fileURLWithPath:path3]
                                destinationType:NSSQLiteStoreType destinationOptions:nil error:&err];
    ck("G7-23-migrate", migrated && err == nil);
    cki("G7-24-policy-calls", gPolicyCalls, 1);

    NSPersistentStoreCoordinator *pcC = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:modelB];
    NSPersistentStore *storeC = [pcC addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:[NSURL fileURLWithPath:path3] options:nil error:NULL];
    ck("G7-25-migrated-open", storeC != nil);
    NSManagedObjectContext *ctxC = [[NSManagedObjectContext alloc] init];
    [ctxC setPersistentStoreCoordinator:pcC];
    [fr setEntity:[[modelB entitiesByName] objectForKey:@"Person"]];
    rows = [ctxC executeFetchRequest:fr error:NULL];
    cki("G7-26-migrated-count", [rows count], 1);
    cks("G7-27-migrated-name", [rows count] ? [[rows objectAtIndex:0] valueForKey:@"name"] : nil, @"M");
    cki("G7-28-migrated-age", [rows count] ? [[[rows objectAtIndex:0] valueForKey:@"age"] intValue] : -1, 9);
    [pcC removePersistentStore:storeC error:NULL];
    rmrf(path); rmrf(path2); rmrf(path3);
}


// G8: batch insert/update/delete requests.
static void g8_batch_requests(void) {
    NSManagedObjectModel *model = buildMigrationModel(1);
    NSEntityDescription *person = [[model entitiesByName] objectForKey:@"Person"];
    NSString *path = @"/tmp/F27-g8.sqlite";
    rmrf(path);
    rmrf([path stringByAppendingString:@"-wal"]);
    rmrf([path stringByAppendingString:@"-shm"]);
    NSPersistentStoreCoordinator *pc = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model];
    NSPersistentStore *store = [pc addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:[NSURL fileURLWithPath:path] options:nil error:NULL];
    ck("G8-01-store", store != nil);
    NSManagedObjectContext *ctx = [[NSManagedObjectContext alloc] init];
    [ctx setPersistentStoreCoordinator:pc];

    NSArray *dicts = [NSArray arrayWithObjects:
        [NSDictionary dictionaryWithObjectsAndKeys:@"B1", @"name", [NSNumber numberWithInt:1], @"age", nil],
        [NSDictionary dictionaryWithObjectsAndKeys:@"B2", @"name", [NSNumber numberWithInt:2], @"age", nil],
        [NSDictionary dictionaryWithObjectsAndKeys:@"B3", @"name", [NSNumber numberWithInt:3], @"age", nil], nil];
    NSBatchInsertRequest *insert = [[NSBatchInsertRequest alloc] initWithEntity:person objects:dicts];
    [insert setResultType:NSBatchInsertRequestResultTypeObjectIDs];
    cki("G8-02-insert-requesttype", [insert requestType], 5);
    cks("G8-03-insert-entityname", [insert entityName], @"Person");
    NSError *err = nil;
    id insertResult = [ctx executeRequest:insert error:&err];
    ck("G8-04-insert-result-class", [insertResult isKindOfClass:[NSBatchInsertResult class]] && err == nil);
    cki("G8-05-insert-resulttype", [insertResult resultType], NSBatchInsertRequestResultTypeObjectIDs);
    cki("G8-06-insert-result-count", [[insertResult result] count], 3);
    ck("G8-07-insert-result-ids", [[[insertResult result] objectAtIndex:0] isKindOfClass:[NSManagedObjectID class]]);

    NSFetchRequest *fr = [[NSFetchRequest alloc] init];
    [fr setEntity:person];
    cki("G8-08-fetch-after-insert", [[ctx executeFetchRequest:fr error:NULL] count], 3);

    NSBatchUpdateRequest *update = [[NSBatchUpdateRequest alloc] initWithEntity:person];
    [update setPredicate:[NSPredicate predicateWithFormat:@"name == 'B1'"]];
    [update setPropertiesToUpdate:[NSDictionary dictionaryWithObject:[NSNumber numberWithInt:99] forKey:@"age"]];
    [update setResultType:NSUpdatedObjectsCountResultType];
    cki("G8-09-update-requesttype", [update requestType], 6);
    err = nil;
    id updateResult = [ctx executeRequest:update error:&err];
    ck("G8-10-update-result-class", [updateResult isKindOfClass:[NSBatchUpdateResult class]] && err == nil);
    cki("G8-11-update-resulttype", [updateResult resultType], NSUpdatedObjectsCountResultType);
    cki("G8-12-update-count", [[updateResult result] intValue], 1);
    [fr setPredicate:[NSPredicate predicateWithFormat:@"age == 99"]];
    cki("G8-13-fetch-after-update", [[ctx executeFetchRequest:fr error:NULL] count], 1);
    [fr setPredicate:nil];

    NSFetchRequest *deleteFetch = [[NSFetchRequest alloc] init];
    [deleteFetch setEntity:person];
    [deleteFetch setPredicate:[NSPredicate predicateWithFormat:@"age > 1"]];
    NSBatchDeleteRequest *deleteReq = [[NSBatchDeleteRequest alloc] initWithFetchRequest:deleteFetch];
    [deleteReq setResultType:NSBatchDeleteResultTypeCount];
    cki("G8-14-delete-requesttype", [deleteReq requestType], 7);
    NSArray *preDelete = [ctx executeFetchRequest:deleteFetch error:NULL];
    NSManagedObjectID *preID = [[preDelete objectAtIndex:0] objectID];
    BOOL storeIsAtomic = [(id)store respondsToSelector:@selector(cacheNodes)];
    id preNode = storeIsAtomic ? [(id)store cacheNodeForObjectID:preID] : nil;
    printf("F27-NOTE preNode=%p id=%p nodeid=%p\n", preNode, preID, preNode ? [preNode objectID] : nil);
    err = nil;
    id deleteResult = [ctx executeRequest:deleteReq error:&err];
    ck("G8-15-delete-result-class", [deleteResult isKindOfClass:[NSBatchDeleteResult class]] && err == nil);
    cki("G8-16-delete-resulttype", [deleteResult resultType], NSBatchDeleteResultTypeCount);
    cki("G8-17-delete-count", [[deleteResult result] intValue], 3);
    printf("F27-NOTE post-delete nodes=%lu cached=%p deleted=%lu\n",
        (unsigned long)(storeIsAtomic ? [[((id)store) cacheNodes] count] : 0),
        storeIsAtomic ? (void *)[((id)store) cacheNodeForObjectID:preID] : nil,
        (unsigned long)[[ctx deletedObjects] count]);
    cki("G8-17a-deleted-opaque", [[ctx deletedObjects] count], 0);
    ck("G8-17b-store-nodes", !storeIsAtomic || [[((id)store) cacheNodes] count] == 0);
    ck("G8-17c-node-gone", !storeIsAtomic || [((id)store) cacheNodeForObjectID:preID] == nil);
    cki("G8-18-fetch-after-delete", [[ctx executeFetchRequest:fr error:NULL] count], 0);

    NSBatchInsertRequest *insert2 = [[NSBatchInsertRequest alloc] initWithEntityName:@"Person"
        objects:[NSArray arrayWithObjects:
                 [NSDictionary dictionaryWithObjectsAndKeys:@"C1", @"name", nil],
                 [NSDictionary dictionaryWithObjectsAndKeys:@"C2", @"name", nil], nil]];
    [ctx executeRequest:insert2 error:NULL];
    cki("G8-18a-fetch-after-reinsert", [[ctx executeFetchRequest:fr error:NULL] count], 2);
    NSBatchUpdateRequest *update2 = [NSBatchUpdateRequest batchUpdateRequestWithEntityName:@"Person"];
    [update2 setPropertiesToUpdate:[NSDictionary dictionaryWithObject:[NSNumber numberWithInt:42] forKey:@"age"]];
    [update2 setResultType:NSUpdatedObjectIDsResultType];
    NSError *update2Error = nil;
    id updateResult2 = [ctx executeRequest:update2 error:&update2Error];
    printf("F27-NOTE update2=%p err=%s result=%s\n", updateResult2,
        update2Error ? [[update2Error description] UTF8String] : "nil",
        updateResult2 ? [[[updateResult2 result] description] UTF8String] : "nil");
    ck("G8-19a-update-error", update2Error == nil);
    cki("G8-19-update-ids-count", [[updateResult2 result] count], 2);

    NSBatchDeleteRequest *deleteReq2 = [[NSBatchDeleteRequest alloc] initWithObjectIDs:[updateResult2 result]];
    [deleteReq2 setResultType:NSBatchDeleteResultTypeObjectIDs];
    NSError *delete2Error = nil;
    id deleteResult2 = [ctx executeRequest:deleteReq2 error:&delete2Error];
    printf("F27-NOTE delete2=%p err=%s result=%s\n", deleteResult2,
        delete2Error ? [[delete2Error description] UTF8String] : "nil",
        deleteResult2 ? [[[deleteResult2 result] description] UTF8String] : "nil");
    ck("G8-20a-delete-error", delete2Error == nil);
    cki("G8-20-delete-ids-count", [[deleteResult2 result] count], 2);
    cki("G8-21-fetch-final", [[ctx executeFetchRequest:fr error:NULL] count], 0);
    [pc removePersistentStore:store error:NULL];
    rmrf(path);
}

// G9: NSPersistentContainer.
static void g9_container(void) {
    NSManagedObjectModel *model = buildMigrationModel(1);
    NSPersistentContainer *container = [[NSPersistentContainer alloc] initWithName:@"F27Container" managedObjectModel:model];
    cks("G9-01-name", [container name], @"F27Container");
    ck("G9-02-viewcontext", [container viewContext] != nil);
    cki("G9-03-default-descriptions", [[container persistentStoreDescriptions] count], 1);
    NSPersistentStoreDescription *defaultDescription = [[container persistentStoreDescriptions] objectAtIndex:0];
    cks("G9-04-default-type", [defaultDescription type], NSSQLiteStoreType);

    NSString *path = @"/tmp/F27-container.sqlite";
    rmrf(path);
    rmrf([path stringByAppendingString:@"-wal"]);
    rmrf([path stringByAppendingString:@"-shm"]);
    NSPersistentStoreDescription *description = [NSPersistentStoreDescription persistentStoreDescriptionWithURL:[NSURL fileURLWithPath:path]];
    cks("G9-05-description-type", [description type], NSSQLiteStoreType);
    [description setOption:[NSNumber numberWithBool:YES] forKey:NSMigratePersistentStoresAutomaticallyOption];
    ck("G9-06-description-option", [[[description options] objectForKey:NSMigratePersistentStoresAutomaticallyOption] boolValue]);
    [container setPersistentStoreDescriptions:[NSArray arrayWithObject:description]];

    __block int callbacks = 0;
    __block NSError *loadError = nil;
    [container loadPersistentStoresWithCompletionHandler:^(NSPersistentStoreDescription *d, NSError *e) {
        callbacks++;
        loadError = [e retain];
    }];
    cki("G9-07-load-callbacks", callbacks, 1);
    ck("G9-08-load-error", loadError == nil);
    cki("G9-09-load-stores", [[[[container viewContext] persistentStoreCoordinator] persistentStores] count], 1);
    NSManagedObjectContext *background = [container newBackgroundContext];
    ck("G9-10-background-context", background != nil &&
       [background persistentStoreCoordinator] == [[container viewContext] persistentStoreCoordinator]);
    ck("G9-11-background-not-view", background != [container viewContext]);
    [background release];
    rmrf(path);
}

// G10: persistent history.
static void g10_history(void) {
    NSManagedObjectModel *model = buildMigrationModel(1);
    NSString *noTrackPath = @"/tmp/F27-g10-notrack.sqlite";
    rmrf(noTrackPath);
    rmrf([noTrackPath stringByAppendingString:@"-wal"]);
    rmrf([noTrackPath stringByAppendingString:@"-shm"]);
    NSPersistentStoreCoordinator *pcNo = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model];
    NSPersistentStore *storeNo = [pcNo addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:[NSURL fileURLWithPath:noTrackPath] options:nil error:NULL];
    ck("G10-01-notrack-token-nil", storeNo != nil && [pcNo currentPersistentHistoryTokenFromStores:nil] == nil);
    [pcNo removePersistentStore:storeNo error:NULL];
    rmrf(noTrackPath);
    rmrf([noTrackPath stringByAppendingString:@"-shm"]);

    NSString *path = @"/tmp/F27-g10.sqlite";
    rmrf(path);
    rmrf([path stringByAppendingString:@"-wal"]);
    rmrf([path stringByAppendingString:@"-shm"]);
    NSDictionary *options = [NSDictionary dictionaryWithObject:[NSNumber numberWithBool:YES] forKey:NSPersistentHistoryTrackingKey];
    NSPersistentStoreCoordinator *pc = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model];
    NSPersistentStore *store = [pc addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:[NSURL fileURLWithPath:path] options:options error:NULL];
    ck("G10-02-store", store != nil);
    NSManagedObjectContext *ctx = [[NSManagedObjectContext alloc] init];
    [ctx setPersistentStoreCoordinator:pc];
    [ctx setName:@"HistCtx"];
    [ctx setTransactionAuthor:@"f27author"];
    ck("G10-03-ctx-name", [[ctx name] isEqualToString:@"HistCtx"]);
    ck("G10-04-ctx-author", [[ctx transactionAuthor] isEqualToString:@"f27author"]);
    NSPersistentHistoryToken *tok0 = [pc currentPersistentHistoryTokenFromStores:nil];
    ck("G10-05-token-before", tok0 != nil);

    NSManagedObject *alice = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [alice setValue:@"Alice" forKey:@"name"];
    [alice setValue:[NSNumber numberWithInt:30] forKey:@"age"];
    [ctx save:NULL];
    NSPersistentHistoryToken *tok1 = [pc currentPersistentHistoryTokenFromStores:nil];
    ck("G10-06-token-changed", tok1 != nil && ![tok1 isEqual:tok0]);
    ck("G10-07-token-copy-equal", [[tok1 copy] autorelease] != nil && [[tok1 copy] isEqual:tok1]);
    ck("G10-08-supports-secure-coding", [NSPersistentHistoryToken supportsSecureCoding]);
    NSError *archiveError = nil;
    NSData *tokenData = [NSKeyedArchiver archivedDataWithRootObject:tok1 requiringSecureCoding:YES error:&archiveError];
    id tokenBack = tokenData != nil ? [NSKeyedUnarchiver unarchivedObjectOfClass:[NSPersistentHistoryToken class] fromData:tokenData error:&archiveError] : nil;
    printf("F27-NOTE tokenData=%lu back=%p backClass=%s archiveErr=%s\n", (unsigned long)[tokenData length], tokenBack, tokenBack ? [[tokenBack className] UTF8String] : "nil", archiveError ? [[archiveError description] UTF8String] : "nil");
    ck("G10-09-archive-roundtrip", tokenBack != nil && [tokenBack isEqual:tok1]);

    [alice setValue:[NSNumber numberWithInt:31] forKey:@"age"];
    [ctx save:NULL];
    NSManagedObject *bob = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [bob setValue:@"Bob" forKey:@"name"];
    [ctx save:NULL];
    [ctx deleteObject:bob];
    [ctx save:NULL];

    NSPersistentHistoryChangeRequest *request = [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tok1];
    cki("G10-10-request-type", [request requestType], 8);
    cki("G10-11-request-default-resulttype", [request resultType], NSPersistentHistoryResultTypeTransactionsAndChanges);
    ck("G10-12-request-token", [[request token] isEqual:tok1]);
    NSError *err = nil;
    id resultObject = [ctx executeRequest:request error:&err];
    ck("G10-13-result-class", [resultObject isKindOfClass:[NSPersistentHistoryResult class]] && err == nil);
    cki("G10-14-result-resulttype", [resultObject resultType], NSPersistentHistoryResultTypeTransactionsAndChanges);
    NSArray *transactions = [resultObject result];
    cki("G10-15-count", [transactions count], 3);
    NSPersistentHistoryTransaction *tx0 = [transactions count] ? [transactions objectAtIndex:0] : nil;
    ck("G10-16-tx-class", [tx0 isKindOfClass:[NSPersistentHistoryTransaction class]]);
    cki("G10-17-tx-number", tx0 ? [tx0 transactionNumber] : -1, 2);
    cki("G10-18-tx-changes-count", tx0 ? [[tx0 changes] count] : -1, 1);
    NSPersistentHistoryChange *change0 = tx0 && [[tx0 changes] count] ? [[tx0 changes] objectAtIndex:0] : nil;
    ck("G10-19-change-class", [change0 isKindOfClass:[NSPersistentHistoryChange class]]);
    cki("G10-20-change-type-update", change0 ? [change0 changeType] : -1, NSPersistentHistoryChangeTypeUpdate);
    cki("G10-21-change-id", change0 ? [change0 changeID] : -1, 2);
    ck("G10-22-change-tx-backref", [change0 transaction] == tx0);
    cki("G10-23-updated-count", change0 ? [[change0 updatedProperties] count] : -1, 1);
    ck("G10-24-updated-name", [[[[change0 updatedProperties] anyObject] name] isEqualToString:@"age"]);
    ck("G10-25-tx-token-kind", [[tx0 token] isKindOfClass:[NSPersistentHistoryToken class]]);
    ck("G10-26-tx-token-differs", ![[tx0 token] isEqual:tok1]);
    ck("G10-27-tx-context-name", [[tx0 contextName] isEqualToString:@"HistCtx"]);
    ck("G10-28-tx-author", [[tx0 author] isEqualToString:@"f27author"]);
    ck("G10-29-tx-store-id", [[tx0 storeID] isEqual:[store identifier]]);
    ck("G10-30-tx-bundle-process", [[tx0 bundleID] isEqual:[tx0 processID]] && [[tx0 bundleID] length] > 0);
    ck("G10-31-tx-timestamp", [[tx0 timestamp] isKindOfClass:[NSDate class]]);
    NSPersistentHistoryTransaction *txInsert = [transactions count] > 1 ? [transactions objectAtIndex:1] : nil;
    NSPersistentHistoryChange *insertChange = txInsert && [[txInsert changes] count] ? [[txInsert changes] objectAtIndex:0] : nil;
    cki("G10-32-insert-type", insertChange ? [insertChange changeType] : -1, NSPersistentHistoryChangeTypeInsert);
    ck("G10-33-insert-updated-nil", [insertChange updatedProperties] == nil);
    ck("G10-34-insert-tombstone-nil", [insertChange tombstone] == nil);
    NSPersistentHistoryTransaction *txDelete = [transactions count] > 2 ? [transactions objectAtIndex:2] : nil;
    NSPersistentHistoryChange *deleteChange = txDelete && [[txDelete changes] count] ? [[txDelete changes] objectAtIndex:0] : nil;
    cki("G10-35-delete-type", deleteChange ? [deleteChange changeType] : -1, NSPersistentHistoryChangeTypeDelete);
    NSNotification *notification = [tx0 objectIDNotification];
    ck("G10-36-notif-name", [[notification name] isEqualToString:@"NSManagedObjectContextDidSaveObjectIDsNotification"]);
    ck("G10-37-notif-updated", [[[notification userInfo] objectForKey:@"updated_objectIDs"] containsObject:[change0 changedObjectID]]);

    NSPersistentHistoryChangeRequest *rt0 = [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tok1];
    [rt0 setResultType:NSPersistentHistoryResultTypeStatusOnly];
    id rt0Result = [[ctx executeRequest:rt0 error:NULL] result];
    cki("G10-38-rt-status-int", [rt0Result intValue], 3);
    NSPersistentHistoryChangeRequest *rt1 = [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tok1];
    [rt1 setResultType:NSPersistentHistoryResultTypeObjectIDs];
    NSDictionary *idDict = [[ctx executeRequest:rt1 error:NULL] result];
    cki("G10-39-rt-ids-keys", [idDict count], 3);
    cki("G10-40-rt-ids-inserted", [[idDict objectForKey:@"inserted_objectIDs"] count], 0);
    cki("G10-41-rt-ids-updated", [[idDict objectForKey:@"updated_objectIDs"] count], 1);
    cki("G10-42-rt-ids-deleted", [[idDict objectForKey:@"deleted_objectIDs"] count], 1);
    NSPersistentHistoryChangeRequest *rt2 = [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tok1];
    [rt2 setResultType:NSPersistentHistoryResultTypeCount];
    cki("G10-43-rt-count", [[[ctx executeRequest:rt2 error:NULL] result] intValue], 3);
    NSPersistentHistoryChangeRequest *rt3 = [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tok1];
    [rt3 setResultType:NSPersistentHistoryResultTypeTransactionsOnly];
    NSArray *rt3Result = [[ctx executeRequest:rt3 error:NULL] result];
    cki("G10-44-rt-txonly-count", [rt3Result count], 3);
    ck("G10-45-rt-txonly-changes-nil", [[rt3Result objectAtIndex:0] changes] == nil);
    NSPersistentHistoryChangeRequest *rt4 = [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tok1];
    [rt4 setResultType:NSPersistentHistoryResultTypeChangesOnly];
    NSArray *rt4Result = [[ctx executeRequest:rt4 error:NULL] result];
    cki("G10-46-rt-changesonly-count", [rt4Result count], 3);
    ck("G10-47-rt-changesonly-class", [[rt4Result objectAtIndex:0] isKindOfClass:[NSPersistentHistoryChange class]]);
    cki("G10-48-rt-changesonly-type", [[rt4Result objectAtIndex:0] changeType], NSPersistentHistoryChangeTypeUpdate);

    NSPersistentHistoryChangeRequest *afterTx = [NSPersistentHistoryChangeRequest fetchHistoryAfterTransaction:tx0];
    ck("G10-49-aftertx-token", [[afterTx token] isEqual:[tx0 token]]);
    cki("G10-50-aftertx-count", [[[ctx executeRequest:afterTx error:NULL] result] count], 2);
    NSPersistentHistoryChangeRequest *afterPast = [NSPersistentHistoryChangeRequest fetchHistoryAfterDate:[NSDate distantPast]];
    cki("G10-51-after-past-count", [[[ctx executeRequest:afterPast error:NULL] result] count], 4);
    NSPersistentHistoryChangeRequest *afterNow = [NSPersistentHistoryChangeRequest fetchHistoryAfterDate:[NSDate date]];
    cki("G10-52-after-now-count", [[[ctx executeRequest:afterNow error:NULL] result] count], 0);

    ck("G10-53-tx-entity-desc-name", [[[NSPersistentHistoryTransaction entityDescriptionWithContext:ctx] name] isEqualToString:@"Transaction"]);
    ck("G10-54-change-entity-desc-name", [[[NSPersistentHistoryChange entityDescriptionWithContext:ctx] name] isEqualToString:@"Change"]);
    NSFetchRequest *historyFetch = [[NSFetchRequest alloc] init];
    [historyFetch setEntity:[NSPersistentHistoryTransaction entityDescriptionWithContext:ctx]];
    [historyFetch setPredicate:[NSPredicate predicateWithFormat:@"transactionNumber > 2"]];
    NSPersistentHistoryChangeRequest *withFetch = [NSPersistentHistoryChangeRequest fetchHistoryWithFetchRequest:historyFetch];
    ck("G10-55-withfetch-request", [withFetch fetchRequest] == historyFetch);
    ck("G10-56-withfetch-token-nil", [withFetch token] == nil);
    cki("G10-57-withfetch-type", [withFetch requestType], 8);
    cki("G10-58-withfetch-count", [[[ctx executeRequest:withFetch error:NULL] result] count], 2);
    [historyFetch release];

    NSPersistentHistoryToken *tok4 = [pc currentPersistentHistoryTokenFromStores:nil];
    NSPersistentHistoryChangeRequest *deleteRequest = [NSPersistentHistoryChangeRequest deleteHistoryBeforeToken:tok4];
    cki("G10-59-delete-default-resulttype", [deleteRequest resultType], NSPersistentHistoryResultTypeStatusOnly);
    err = nil;
    id deleteResult = [ctx executeRequest:deleteRequest error:&err];
    ck("G10-60-delete-result-bool", [[deleteResult result] boolValue] && err == nil);
    cki("G10-61-delete-result-resulttype", [deleteResult resultType], NSPersistentHistoryResultTypeStatusOnly);
    NSPersistentHistoryChangeRequest *expiredRequest = [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tok1];
    err = nil;
    id expiredResult = [ctx executeRequest:expiredRequest error:&err];
    ck("G10-62-expired-nil", expiredResult == nil);
    cki("G10-63-expired-code", [err code], 134301);
    ck("G10-64-expired-domain", [[err domain] isEqual:NSCocoaErrorDomain]);
    NSPersistentHistoryChangeRequest *afterDelete = [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:nil];
    cki("G10-65-after-delete-count", [[[ctx executeRequest:afterDelete error:NULL] result] count], 1);
    NSPersistentHistoryChangeRequest *afterTok4 = [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:tok4];
    cki("G10-66-after-tok4-count", [[[ctx executeRequest:afterTok4 error:NULL] result] count], 0);

    [pc removePersistentStore:store error:NULL];
    NSPersistentStoreCoordinator *pc2 = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model];
    NSPersistentStore *store2 = [pc2 addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:[NSURL fileURLWithPath:path] options:options error:NULL];
    ck("G10-67-reopen-store", store2 != nil);
    ck("G10-68-reopen-token-equal", [[pc2 currentPersistentHistoryTokenFromStores:nil] isEqual:tok4]);
    NSManagedObjectContext *ctx2 = [[NSManagedObjectContext alloc] init];
    [ctx2 setPersistentStoreCoordinator:pc2];
    NSPersistentHistoryChangeRequest *reopenRequest = [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:nil];
    NSArray *reopenResult = [[ctx2 executeRequest:reopenRequest error:NULL] result];
    cki("G10-69-reopen-count", [reopenResult count], 1);
    cki("G10-70-reopen-tx-number", [reopenResult count] ? (long)[[reopenResult objectAtIndex:0] transactionNumber] : -1, 4);
    [pc2 removePersistentStore:store2 error:NULL];
    rmrf(path);
    rmrf([path stringByAppendingString:@"-shm"]);
}

int main(int argc, char **argv) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    gOrder = [NSMutableArray new];
    gResults = [NSMutableDictionary new];

    NSManagedObjectModel *model = buildModel();
    NSEntityDescription *person = [[model entitiesByName] objectForKey:@"Person"];

    NSPersistentStoreCoordinator *pc = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model];
    NSError *err = nil;
    NSPersistentStore *mem = [pc addPersistentStoreWithType:NSInMemoryStoreType configuration:nil URL:nil options:nil error:&err];
    ck("G0-01-memory-store", mem != nil && err == nil);
    NSManagedObjectContext *ctx = [[NSManagedObjectContext alloc] init];
    [ctx setPersistentStoreCoordinator:pc];
    ck("G0-02-context", [ctx persistentStoreCoordinator] == pc);

    g1_fetch_result_types(ctx, person);
    g2_expressions(ctx, person);
    g3_validation(ctx, person);
    g4_relationships();
    g5_merge_policy();
    g6_frc(ctx, person);
    g7_model_metadata_migration();
    g8_batch_requests();
    g9_container();
    g10_history();

    int rc = 0;
    if (argc >= 3 && strcmp(argv[1], "--check") == 0) {
        rc = checkGolden([NSString stringWithUTF8String:argv[2]]);
    } else {
        printf("F27-SUMMARY checks=%d fails=%d\n", (int)[gOrder count], gFail);
        printf("F27-RESULT %s\n", gFail == 0 ? "PASS" : "FAIL");
        rc = gFail == 0 ? 0 : 1;
    }
    [pool release];
    return rc;
}
