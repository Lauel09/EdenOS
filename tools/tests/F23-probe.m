// SPDX-License-Identifier: MPL-2.0
// F23: CoreData breadth probe. Runs the same checks on the macOS host (golden)
// and in the guest; --check <golden> requires every host check to pass here.
#import <Foundation/Foundation.h>
#import <CoreData/CoreData.h>

static int gFail = 0;
static NSMutableArray *gOrder = nil;
static NSMutableDictionary *gResults = nil;

static void ck(const char *name, BOOL ok) {
    printf("F23-CHECK %s %s\n", name, ok ? "PASS" : "FAIL");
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
        printf("F23-DIFF %s got=%s want=%s\n", name,
               got ? [[got description] UTF8String] : "(nil)",
               want ? [[want description] UTF8String] : "(nil)");
        fflush(stdout);
    }
}

static void cki(const char *name, long got, long want) {
    BOOL ok = (got == want);
    ck(name, ok);
    if (!ok) {
        printf("F23-DIFF %s got=%ld want=%ld\n", name, got, want);
        fflush(stdout);
    }
}

static int checkGolden(NSString *path) {
    NSString *text = [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:NULL];
    if (text == nil) {
        printf("F23-RESULT FAIL (cannot read golden %s)\n", [path UTF8String]);
        return 1;
    }
    int bad = 0, n = 0;
    for (NSString *line in [text componentsSeparatedByString:@"\n"]) {
        if (![line hasPrefix:@"F23-CHECK "]) continue;
        NSArray *parts = [line componentsSeparatedByString:@" "];
        if ([parts count] < 3) continue;
        NSString *name = [parts objectAtIndex:1];
        NSString *want = [parts objectAtIndex:2];
        NSString *got = [gResults objectForKey:name];
        n++;
        if (![want isEqual:@"PASS"]) continue;
        if (got == nil) {
            printf("F23-DIFF %s missing in guest\n", [name UTF8String]);
            bad++;
        } else if (![got isEqual:@"PASS"]) {
            printf("F23-DIFF %s host=PASS guest=%s\n", [name UTF8String], [got UTF8String]);
            bad++;
        }
    }
    printf("F23-GOLDEN checks=%d diffs=%d\n", n, bad);
    if (bad == 0 && gFail == 0) {
        printf("F23-RESULT PASS\n");
        return 0;
    }
    printf("F23-RESULT FAIL\n");
    return 1;
}

static void rmrf(NSString *path) {
    [[NSFileManager defaultManager] removeItemAtPath:path error:NULL];
}

int main(int argc, char **argv) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    gOrder = [NSMutableArray new];
    gResults = [NSMutableDictionary new];

    NSAttributeDescription *deptName = [[NSAttributeDescription alloc] init];
    [deptName setName:@"name"];
    [deptName setAttributeType:NSStringAttributeType];
    [deptName setOptional:NO];

    NSAttributeDescription *personName = [[NSAttributeDescription alloc] init];
    [personName setName:@"name"];
    [personName setAttributeType:NSStringAttributeType];
    [personName setOptional:NO];

    NSAttributeDescription *personAge = [[NSAttributeDescription alloc] init];
    [personAge setName:@"age"];
    [personAge setAttributeType:NSInteger32AttributeType];
    [personAge setOptional:YES];
    [personAge setDefaultValue:[NSNumber numberWithInt:0]];

    NSEntityDescription *department = [[NSEntityDescription alloc] init];
    [department setName:@"Department"];
    [department setManagedObjectClassName:@"NSManagedObject"];

    NSEntityDescription *person = [[NSEntityDescription alloc] init];
    [person setName:@"Person"];
    [person setManagedObjectClassName:@"NSManagedObject"];

    NSRelationshipDescription *departmentRel = [[NSRelationshipDescription alloc] init];
    [departmentRel setName:@"department"];
    [departmentRel setDestinationEntity:department];
    [departmentRel setMinCount:0];
    [departmentRel setMaxCount:1];
    [departmentRel setOptional:YES];

    NSRelationshipDescription *employeesRel = [[NSRelationshipDescription alloc] init];
    [employeesRel setName:@"employees"];
    [employeesRel setDestinationEntity:person];
    [employeesRel setMinCount:0];
    [employeesRel setMaxCount:0];
    [employeesRel setOptional:YES];

    [departmentRel setInverseRelationship:employeesRel];
    [employeesRel setInverseRelationship:departmentRel];

    [department setProperties:[NSArray arrayWithObjects:deptName, employeesRel, nil]];
    [person setProperties:[NSArray arrayWithObjects:personName, personAge, departmentRel, nil]];

    NSManagedObjectModel *model = [[NSManagedObjectModel alloc] init];
    [model setEntities:[NSArray arrayWithObjects:person, department, nil]];

    cki("01-model-entities", [[model entities] count], 2);
    ck("02-entities-byname", [[model entitiesByName] objectForKey:@"Person"] == person);
    cki("03-person-properties", [[person properties] count], 3);
    cki("04-person-attributes", [[person attributesByName] count], 2);
    cki("05-person-relationships", [[person relationshipsByName] count], 1);
    cki("06-attribute-type", [personName attributeType], NSStringAttributeType);
    ck("07-attribute-default-optional", [[personAge defaultValue] intValue] == 0 && [personAge isOptional]);
    ck("08-relationship-destination", [departmentRel destinationEntity] == department);
    ck("09-relationship-inverse", [departmentRel inverseRelationship] == employeesRel && [employeesRel inverseRelationship] == departmentRel);
    ck("10-relationship-tomany", [employeesRel isToMany] && ![departmentRel isToMany]);
    ck("11-property-entity", [personName entity] == person);
    cks("12-entity-classname", [person managedObjectClassName], @"NSManagedObject");
    cki("13-relationship-minmax", [employeesRel minCount] + [employeesRel maxCount], 0);

    ck("14-config-none", [model entitiesForConfiguration:@"Default"] == nil);
    [model setEntities:[NSArray arrayWithObject:person] forConfiguration:@"Default"];
    cki("15-config-entities", [[model entitiesForConfiguration:@"Default"] count], 1);
    ck("16-config-list", [[model configurations] containsObject:@"Default"]);

    NSFetchRequest *tmpl = [[NSFetchRequest alloc] init];
    [tmpl setEntity:person];
    [model setFetchRequestTemplate:tmpl forName:@"AllPeople"];
    ck("17-fetch-template", [model fetchRequestTemplateForName:@"AllPeople"] == tmpl);

    NSEntityDescription *employee = [[NSEntityDescription alloc] init];
    [employee setName:@"Employee"];
    [person setSubentities:[NSArray arrayWithObject:employee]];
    [model setEntities:[NSArray arrayWithObjects:person, department, employee, nil]];
    ck("18-subentity-super", [employee superentity] == person);
    cki("19-subentity-count", [[person subentities] count], 1);
    ck("20-subentity-byname", [[person subentitiesByName] objectForKey:@"Employee"] == employee);
    printf("F23-INFO employee propertiesByName=%d attributesByName=%d relationshipsByName=%d\n",
           (int)[[employee propertiesByName] count], (int)[[employee attributesByName] count],
           (int)[[employee relationshipsByName] count]);
    cki("21-subentity-properties", [[employee propertiesByName] count], 3);
    ck("21b-subentity-property-value", [[[employee propertiesByName] objectForKey:@"name"] isEqual:personName]);
    cki("22-subentity-attributes", [[employee attributesByName] count], 2);
    cki("22a-subentity-relationships", [[employee relationshipsByName] count], 1);
    cki("22b-model-entities-after-sub", [[model entities] count], 3);

    NSError *err = nil;
    printf("F23-STEP 23-0 in-memory-type=%p\n", NSInMemoryStoreType);
    fflush(stdout);
    id types = [NSPersistentStoreCoordinator registeredStoreTypes];
    printf("F23-STEP 23-1 types=%p count=%d\n", types, (int)[types count]);
    fflush(stdout);
    id memClass = [types objectForKey:NSInMemoryStoreType];
    printf("F23-STEP 23-2 memClass=%p\n", memClass);
    fflush(stdout);
    NSPersistentStoreCoordinator *pc = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model];
    printf("F23-STEP 23-3 pc=%p pcClass=%p\n", pc, [pc class]);
    fflush(stdout);
    if ([memClass respondsToSelector:@selector(alloc)]) {
        id st = [[memClass alloc] initWithPersistentStoreCoordinator:pc configurationName:nil URL:nil options:nil];
        printf("F23-STEP 23-4 st=%p\n", st);
        fflush(stdout);
        printf("F23-STEP 23-5 load=%d\n", [st load:NULL]);
        fflush(stdout);
    }
    NSPersistentStore *mem = [pc addPersistentStoreWithType:NSInMemoryStoreType configuration:nil URL:nil options:nil error:&err];
    ck("23-memory-store-add", mem != nil && err == nil);
    cki("24-memory-store-count", [[pc persistentStores] count], 1);
    ck("25-coordinator-model", [pc managedObjectModel] == model);
    cks("26-memory-store-type", [mem type], NSInMemoryStoreType);

    NSManagedObjectContext *ctx = [[NSManagedObjectContext alloc] init];
    [ctx setPersistentStoreCoordinator:pc];
    ck("27-context-coordinator", [ctx persistentStoreCoordinator] == pc);
    ck("28-entity-for-name", [NSEntityDescription entityForName:@"Person" inManagedObjectContext:ctx] == person);

    NSManagedObject *alice = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    ck("29-insert-new", alice != nil && [alice entity] == person);
    [alice setValue:@"Alice" forKey:@"name"];
    [alice setValue:[NSNumber numberWithInt:30] forKey:@"age"];
    cks("30-kvc-name", [alice valueForKey:@"name"], @"Alice");
    ck("31-inserted-set", [[ctx insertedObjects] containsObject:alice]);

    NSFetchRequest *fr = [[NSFetchRequest alloc] init];
    [fr setEntity:person];
    NSArray *r = [ctx executeFetchRequest:fr error:&err];
    ck("32-fetch-inserted", [r count] == 1 && [r objectAtIndex:0] == alice);
    ck("33-fetch-no-error", err == nil);

    NSManagedObject *bob = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [bob setValue:@"Bob" forKey:@"name"];
    [bob setValue:[NSNumber numberWithInt:25] forKey:@"age"];

    [fr setPredicate:[NSPredicate predicateWithFormat:@"age >= 25"]];
    r = [ctx executeFetchRequest:fr error:&err];
    cki("34-fetch-predicate-ge", [r count], 2);

    [fr setSortDescriptors:[NSArray arrayWithObject:[NSSortDescriptor sortDescriptorWithKey:@"age" ascending:YES]]];
    r = [ctx executeFetchRequest:fr error:&err];
    ck("35-fetch-sort", [r count] == 2 && [[[r objectAtIndex:0] valueForKey:@"name"] isEqual:@"Bob"] && [[[r objectAtIndex:1] valueForKey:@"name"] isEqual:@"Alice"]);

    [fr setPredicate:[NSPredicate predicateWithFormat:@"name == %@", @"Alice"]];
    r = [ctx executeFetchRequest:fr error:&err];
    ck("36-fetch-predicate-eq", [r count] == 1 && [r objectAtIndex:0] == alice);

    [fr setPredicate:[NSPredicate predicateWithFormat:@"name BEGINSWITH 'A'"]];
    r = [ctx executeFetchRequest:fr error:&err];
    cki("37-fetch-predicate-begins", [r count], 1);

    [fr setPredicate:nil];
    [fr setFetchLimit:1];
    r = [ctx executeFetchRequest:fr error:&err];
    ck("38-fetch-limit", [r count] == 1 && [[[r objectAtIndex:0] valueForKey:@"name"] isEqual:@"Bob"]);

    [fr setFetchLimit:10];
    [fr setFetchOffset:1];
    r = [ctx executeFetchRequest:fr error:&err];
    printf("F23-INFO offset-with-limit count=%d first=%s\n", (int)[r count], [r count] ? [[[r objectAtIndex:0] valueForKey:@"name"] UTF8String] : "-");
    cki("39-fetch-offset-pending", [r count], 2);

    [fr setFetchLimit:0];
    r = [ctx executeFetchRequest:fr error:&err];
    printf("F23-INFO offset-no-limit count=%d\n", (int)[r count]);
    cki("39b-fetch-offset-no-limit", [r count], 2);

    [fr setFetchOffset:0];
    [fr setSortDescriptors:nil];
    cki("40-fetch-count", [ctx countForFetchRequest:fr error:&err], 2);

    err = nil;
    ck("41-save", [ctx save:&err] && err == nil);
    cki("42-save-inserted-empty", [[ctx insertedObjects] count], 0);
    cki("43-save-updated-empty", [[ctx updatedObjects] count], 0);
    ck("44-save-no-changes", ![ctx hasChanges]);
    r = [ctx executeFetchRequest:fr error:&err];
    cki("45-fetch-after-save", [r count], 2);

    [fr setSortDescriptors:[NSArray arrayWithObject:[NSSortDescriptor sortDescriptorWithKey:@"age" ascending:YES]]];
    [fr setFetchOffset:1];
    r = [ctx executeFetchRequest:fr error:&err];
    ck("45a-fetch-offset", [r count] == 1 && [[[r objectAtIndex:0] valueForKey:@"name"] isEqual:@"Alice"]);
    [fr setFetchLimit:1];
    r = [ctx executeFetchRequest:fr error:&err];
    ck("45b-fetch-offset-limit", [r count] == 1 && [[[r objectAtIndex:0] valueForKey:@"name"] isEqual:@"Alice"]);
    [fr setFetchOffset:0];
    [fr setFetchLimit:0];
    [fr setSortDescriptors:nil];

    NSManagedObject *carol = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [carol setValue:@"Carol" forKey:@"name"];
    cki("46-rollback-inserted", [[ctx insertedObjects] count], 1);
    [ctx rollback];
    cki("47-rollback-inserted-empty", [[ctx insertedObjects] count], 0);
    [fr setPredicate:[NSPredicate predicateWithFormat:@"name == 'Carol'"]];
    r = [ctx executeFetchRequest:fr error:&err];
    cki("48-rollback-fetch", [r count], 0);

    [alice setValue:@"Alice2" forKey:@"name"];
    cki("49-update-pending", [[ctx updatedObjects] count], 1);
    [ctx rollback];
    cks("50-rollback-revert", [alice valueForKey:@"name"], @"Alice");

    NSFetchRequest *frp = [[NSFetchRequest alloc] init];
    [frp setEntity:person];
    [frp setFetchLimit:5];
    [frp setFetchBatchSize:2];
    [frp setFetchOffset:1];
    [frp setResultType:NSDictionaryResultType];
    [frp setIncludesSubentities:NO];
    [frp setIncludesPendingChanges:NO];
    [frp setReturnsDistinctResults:YES];
    [frp setPropertiesToFetch:[NSArray arrayWithObject:@"name"]];
    ck("51-request-roundtrip", [frp fetchLimit] == 5 && [frp fetchBatchSize] == 2 && [frp fetchOffset] == 1 &&
       [frp resultType] == NSDictionaryResultType && ![frp includesSubentities] &&
       ![frp includesPendingChanges] && [frp returnsDistinctResults] &&
       [[frp propertiesToFetch] count] == 1);
    NSFetchRequest *frc = [frp copy];
    ck("52-request-copy", frc != frp && [frc fetchLimit] == 5 && [frc entity] == person &&
       [[frc propertiesToFetch] isEqual:[frp propertiesToFetch]]);

    ck("53-relationships-to-entity", [[person relationshipsWithDestinationEntity:department] count] == 1);

    NSString *sqlPath = @"/tmp/F23-store.sqlite";
    rmrf(sqlPath);
    rmrf([sqlPath stringByAppendingString:@"-wal"]);
    rmrf([sqlPath stringByAppendingString:@"-shm"]);
    NSURL *sqlURL = [NSURL fileURLWithPath:sqlPath];
    NSPersistentStoreCoordinator *pc2 = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model];
    err = nil;
    NSPersistentStore *sq = [pc2 addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:sqlURL options:nil error:&err];
    ck("54-sqlite-add", sq != nil && err == nil);
    cks("55-sqlite-type", [sq type], NSSQLiteStoreType);
    cks("56-sqlite-metadata-type", [[sq metadata] objectForKey:NSStoreTypeKey], NSSQLiteStoreType);
    ck("57-sqlite-metadata-uuid", [[[sq metadata] objectForKey:NSStoreUUIDKey] length] > 0);
    ck("58-sqlite-file", [[NSFileManager defaultManager] fileExistsAtPath:sqlPath]);

    NSManagedObjectContext *ctx2 = [[NSManagedObjectContext alloc] init];
    [ctx2 setPersistentStoreCoordinator:pc2];
    NSManagedObject *dave = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx2];
    [dave setValue:@"Dave" forKey:@"name"];
    [dave setValue:[NSNumber numberWithInt:40] forKey:@"age"];
    err = nil;
    ck("59-sqlite-save", [ctx2 save:&err] && err == nil);
    err = nil;
    ck("60-sqlite-remove", [pc2 removePersistentStore:sq error:&err] && err == nil);
    cki("61-sqlite-removed-count", [[pc2 persistentStores] count], 0);

    err = nil;
    NSPersistentStore *sq2 = [pc2 addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:sqlURL options:nil error:&err];
    ck("62-sqlite-reopen", sq2 != nil && err == nil);
    NSManagedObjectContext *ctx3 = [[NSManagedObjectContext alloc] init];
    [ctx3 setPersistentStoreCoordinator:pc2];
    NSFetchRequest *fr3 = [[NSFetchRequest alloc] init];
    [fr3 setEntity:person];
    [fr3 setPredicate:[NSPredicate predicateWithFormat:@"name == 'Dave'"]];
    r = [ctx3 executeFetchRequest:fr3 error:&err];
    ck("63-sqlite-reopen-fetch", [r count] == 1 && [[[r objectAtIndex:0] valueForKey:@"age"] intValue] == 40);
    [pc2 removePersistentStore:sq2 error:NULL];

    err = nil;
    NSDictionary *md = [NSPersistentStoreCoordinator metadataForPersistentStoreOfType:NSSQLiteStoreType URL:sqlURL error:&err];
    cks("64-sqlite-class-metadata", [md objectForKey:NSStoreTypeKey], NSSQLiteStoreType);
    NSMutableDictionary *md2 = [NSMutableDictionary dictionaryWithDictionary:md];
    [md2 setObject:@"F23" forKey:@"F23Key"];
    err = nil;
    ck("65-sqlite-class-setmetadata", [NSPersistentStoreCoordinator setMetadata:md2 forPersistentStoreOfType:NSSQLiteStoreType URL:sqlURL error:&err] && err == nil);
    err = nil;
    md = [NSPersistentStoreCoordinator metadataForPersistentStoreOfType:NSSQLiteStoreType URL:sqlURL error:&err];
    cks("66-sqlite-class-metadata-roundtrip", [md objectForKey:@"F23Key"], @"F23");

    NSError *badErr = nil;
    NSPersistentStore *bad = [pc2 addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:[NSURL fileURLWithPath:@"/nonexistent-dir/F23/store.sqlite"] options:nil error:&badErr];
    ck("67-sqlite-bad-url", bad == nil && badErr != nil);

    rmrf(sqlPath);
    rmrf([sqlPath stringByAppendingString:@"-wal"]);
    rmrf([sqlPath stringByAppendingString:@"-shm"]);

    int rc = 0;
    if (argc >= 3 && strcmp(argv[1], "--check") == 0) {
        rc = checkGolden([NSString stringWithUTF8String:argv[2]]);
    } else {
        printf("F23-SUMMARY checks=%d fails=%d\n", (int)[gOrder count], gFail);
        printf("F23-RESULT %s\n", gFail == 0 ? "PASS" : "FAIL");
        rc = gFail == 0 ? 0 : 1;
    }
    [pool release];
    return rc;
}
