// SPDX-License-Identifier: MPL-2.0
// F59 CoreData differential probe: model, in-memory CRUD, predicates, sort,
// expressions, SQLite persistence, NSPersistentContainer. Deterministic output.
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

static NSArray *names(NSArray *objs, NSString *key) {
    return [[objs valueForKey:key] sortedArrayUsingSelector:@selector(compare:)];
}

static void insertPerson(NSManagedObjectContext *ctx, NSString *n, int age, NSString *city) {
    NSManagedObject *o = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
    [o setValue:n forKey:@"name"];
    [o setValue:@(age) forKey:@"age"];
    if (city) [o setValue:city forKey:@"city"];
}

int main(void) {
    @autoreleasepool {
        NSEntityDescription *person = [[NSEntityDescription alloc] init];
        [person setName:@"Person"];
        [person setManagedObjectClassName:@"NSManagedObject"];
        NSEntityDescription *dept = [[NSEntityDescription alloc] init];
        [dept setName:@"Department"];
        [dept setManagedObjectClassName:@"NSManagedObject"];
        NSRelationshipDescription *department = [[NSRelationshipDescription alloc] init];
        [department setName:@"department"];
        [department setDestinationEntity:dept];
        [department setMinCount:0];
        [department setMaxCount:1];
        [department setDeleteRule:NSNullifyDeleteRule];
        NSRelationshipDescription *people = [[NSRelationshipDescription alloc] init];
        [people setName:@"people"];
        [people setDestinationEntity:person];
        [people setMinCount:0];
        [people setMaxCount:0];
        [people setDeleteRule:NSNullifyDeleteRule];
        [department setInverseRelationship:people];
        [people setInverseRelationship:department];
        [person setProperties:@[
            attr(@"name", NSStringAttributeType, NO),
            attr(@"age", NSInteger32AttributeType, NO),
            attr(@"city", NSStringAttributeType, YES),
            department
        ]];
        [dept setProperties:@[
            attr(@"name", NSStringAttributeType, NO),
            attr(@"code", NSInteger32AttributeType, NO),
            people
        ]];
        NSManagedObjectModel *model = [[NSManagedObjectModel alloc] init];
        [model setEntities:@[person, dept]];
        val("model.entity.count", @([[model entities] count]));
        ck("model.entity.named", [model entitiesByName][@"Person"] != nil);
        val("model.person.props", [[[[person properties] valueForKey:@"name"] sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","]);
        val("model.person.rel.optional", @([[person relationshipsByName][@"department"] isOptional]));

        NSCompositeAttributeDescription *composite = [[NSCompositeAttributeDescription alloc] init];
        [composite setName:@"composite"];
        [composite setElements:@[attr(@"sub", NSStringAttributeType, YES)]];
        val("composite.elements.count", @([[composite elements] count]));
        NSDerivedAttributeDescription *derived = [[NSDerivedAttributeDescription alloc] init];
        [derived setDerivationExpression:[NSExpression expressionForKeyPath:@"age"]];
        val("derived.expr.keypath", [[derived derivationExpression] keyPath]);

        runSection("breadth", ^{
            NSEntityDescription *be = [[NSEntityDescription alloc] init];
            [be setName:@"Breadth"];
            [be setManagedObjectClassName:@"NSManagedObject"];
            NSAttributeDescription *ba = attr(@"bname", NSStringAttributeType, YES);
            NSAttributeDescription *bi = attr(@"bi16", NSInteger16AttributeType, YES);
            [be setProperties:@[ba, bi]];

            NSFetchIndexElementDescription *iel = [[NSFetchIndexElementDescription alloc] initWithProperty:ba collationType:NSFetchIndexElementTypeBinary];
            ck("idxel.prop.same", [iel property] == ba);
            val("idxel.propertyName", [iel propertyName]);
            val("idxel.collation", @([iel collationType]));
            ck("idxel.ascending.default", [iel isAscending]);
            ck("idxel.index.nil", [iel indexDescription] == nil);
            NSFetchIndexDescription *ix = [[NSFetchIndexDescription alloc] initWithName:@"ix" elements:@[iel]];
            val("idx.name", [ix name]);
            val("idx.elements.count", @([[ix elements] count]));
            ck("idx.entity.nil", [ix entity] == nil);
            ck("idx.pred.nil", [ix partialIndexPredicate] == nil);
            ck("idx.el.backlink", [[[ix elements] objectAtIndex:0] indexDescription] == ix);
            NSFetchIndexDescription *ix2 = [ix copy];
            ck("idx.copy.distinct", ix2 != ix);
            ck("idx.copy.el.distinct", [[ix elements] objectAtIndex:0] != [[ix2 elements] objectAtIndex:0]);
            ck("idx.copy.orig.backlink", [[[ix elements] objectAtIndex:0] indexDescription] == ix);
            ck("idx.copy.new.backlink", [[[ix2 elements] objectAtIndex:0] indexDescription] == ix2);
            [be setIndexes:@[ix]];
            ck("idx.entity.backlink", [ix entity] == be);
            ck("idx.el.property.resolved", [[[ix elements] objectAtIndex:0] property] == ba);
            BOOL raised = NO;
            @try { [[[NSFetchIndexElementDescription alloc] initWithProperty:ba collationType:NSFetchIndexElementTypeRTree] release]; }
            @catch (NSException *ex) { raised = YES; }
            ck("idxel.rtree.string.raises", raised);
            raised = NO;
            @try { [[[NSFetchIndexElementDescription alloc] initWithProperty:bi collationType:NSFetchIndexElementTypeRTree] release]; }
            @catch (NSException *ex) { raised = YES; }
            ck("idxel.rtree.i16.ok", !raised);

            NSMigrationStage *ms = [[NSMigrationStage alloc] init];
            val("stage.label.default", [ms label]);
            [ms setLabel:@"L"];
            val("stage.label.set", [ms label]);
            [ms setLabel:nil];
            val("stage.label.reset", [ms label]);
            NSLightweightMigrationStage *lw = [[NSLightweightMigrationStage alloc] initWithVersionChecksums:@[@"A", @"B"]];
            val("lw.checksums", [lw versionChecksums]);

            NSStagedMigrationManager *sm = [[NSStagedMigrationManager alloc] initWithMigrationStages:@[lw]];
            val("sm.stages.count", @([[sm stages] count]));
            ck("sm.container.nil", [sm container] == nil);
            raised = NO;
            @try { [[[NSStagedMigrationManager alloc] initWithMigrationStages:@[lw, lw]] release]; }
            @catch (NSException *ex) { raised = YES; }
            ck("sm.dup.raises", raised);

            NSManagedObjectModelReference *mr = [[NSManagedObjectModelReference alloc] initWithModel:model versionChecksum:@"ck"];
            val("modelref.checksum", [mr versionChecksum]);
            ck("modelref.resolved.nil", [mr resolvedModel] == nil);
            NSManagedObjectModelReference *mr2 = [[NSManagedObjectModelReference alloc] initWithModel:model versionChecksum:@"ck2"];
            NSCustomMigrationStage *cms = [[NSCustomMigrationStage alloc] initWithCurrentModelReference:mr nextModelReference:mr2];
            ck("customstage.current.same", [cms currentModel] == mr);
            ck("customstage.next.same", [cms nextModel] == mr2);
            val("customstage.label", [cms label]);
            ck("customstage.will.nil", [cms willMigrateHandler] == nil);
            __block BOOL handlerRan = NO;
            [cms setWillMigrateHandler:^BOOL(NSStagedMigrationManager *mm, NSCustomMigrationStage *st, NSError **err) { handlerRan = YES; return YES; }];
            ck("customstage.will.set", [cms willMigrateHandler] != nil);
            BOOL (^willHandler)(NSStagedMigrationManager *, NSCustomMigrationStage *, NSError **) = [cms willMigrateHandler];
            val("customstage.will.call", @(willHandler(nil, cms, NULL)));
            ck("customstage.will.ran", handlerRan);
            raised = NO;
            @try { [[[NSCustomMigrationStage alloc] initWithCurrentModelReference:mr nextModelReference:mr] release]; }
            @catch (NSException *ex) { raised = YES; }
            ck("customstage.equal.raises", raised);

            NSQueryGenerationToken *qt = [NSQueryGenerationToken currentQueryGenerationToken];
            ck("qgt.singleton", qt == [NSQueryGenerationToken currentQueryGenerationToken]);
            ck("qgt.kind", [qt isKindOfClass:[NSQueryGenerationToken class]]);
            ck("qgt.copy.same", [qt copy] == qt);
            ck("qgt.equal", [qt isEqual:[NSQueryGenerationToken currentQueryGenerationToken]]);

            NSPersistentStoreCoordinator *bc = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model];
            [bc addPersistentStoreWithType:NSInMemoryStoreType configuration:nil URL:nil options:nil error:NULL];
            NSManagedObjectContext *bctx = [[NSManagedObjectContext alloc] init];
            [bctx setPersistentStoreCoordinator:bc];
            NSManagedObject *bo = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:bctx];
            [bo setValue:@"node" forKey:@"name"];
            NSIncrementalStoreNode *node = [[NSIncrementalStoreNode alloc] initWithObjectID:[bo objectID] withValues:[NSDictionary dictionaryWithObjectsAndKeys:@"v1", @"name", @7, @"age", nil] version:5];
            ck("node.oid.same", [node objectID] == [bo objectID]);
            val("node.version", @([node version]));
            val("node.name", [node valueForPropertyDescription:[[bo entity] attributesByName][@"name"]]);
            val("node.age", [node valueForPropertyDescription:[[bo entity] attributesByName][@"age"]]);
            val("node.rel", [node valueForPropertyDescription:[[bo entity] relationshipsByName][@"department"]]);
            [node updateWithValues:[NSDictionary dictionaryWithObject:@"v2" forKey:@"name"] version:6];
            val("node.name2", [node valueForPropertyDescription:[[bo entity] attributesByName][@"name"]]);
            val("node.age2", [node valueForPropertyDescription:[[bo entity] attributesByName][@"age"]]);
            val("node.version2", @([node version]));

            NSPersistentStoreDescription *sd = [NSPersistentStoreDescription persistentStoreDescriptionWithURL:[NSURL fileURLWithPath:@"/tmp/F59desc.sqlite"]];
            val("desc.type", [sd type]);
            ck("desc.url.set", [sd URL] != nil);
            val("desc.timeout.default", @([sd timeout]));
            val("desc.options.keys", [[[[sd options] allKeys] sortedArrayUsingSelector:@selector(compare:)] componentsJoinedByString:@","]);
            ck("desc.readonly.default", ![sd isReadOnly]);
            ck("desc.async.default", ![sd shouldAddStoreAsynchronously]);
            ck("desc.migrate.default", [sd shouldMigrateStoreAutomatically]);
            ck("desc.infer.default", [sd shouldInferMappingModelAutomatically]);
            ck("desc.pragmas.empty", [[sd sqlitePragmas] count] == 0);
            [sd setConfiguration:@"cfg"];
            [sd setReadOnly:YES];
            [sd setTimeout:12.5];
            [sd setOption:@1 forKey:@"k"];
            [sd setValue:@2 forPragmaNamed:@"pr"];
            NSPersistentStoreDescription *sdc = [sd copy];
            [sd setConfiguration:@"other"];
            [sd setOption:nil forKey:@"k"];
            [sd setValue:nil forPragmaNamed:@"pr"];
            val("desc.copy.config", [sdc configuration]);
            val("desc.copy.option", [[sdc options] objectForKey:@"k"]);
            val("desc.copy.pragma", [[sdc sqlitePragmas] objectForKey:@"pr"]);
            val("desc.copy.timeout", @([sdc timeout]));
            ck("desc.copy.readonly", [sdc isReadOnly]);
            ck("desc.orig.option.gone", [[sd options] objectForKey:@"k"] == nil);
        });

        runSection("context-apis", ^{
            NSError *err = nil;
            NSPersistentStoreCoordinator *c = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model];
            [c addPersistentStoreWithType:NSInMemoryStoreType configuration:nil URL:nil options:nil error:&err];
            NSManagedObjectContext *ctx = [[NSManagedObjectContext alloc] init];
            [ctx setPersistentStoreCoordinator:c];
            NSFetchRequest *fr = [NSFetchRequest fetchRequestWithEntityName:@"Person"];
            val("fr.entityName", [fr entityName]);
            NSManagedObject *o = [NSEntityDescription insertNewObjectForEntityForName:@"Person" inManagedObjectContext:ctx];
            [o setValue:@"q" forKey:@"name"];
            [o setValue:@3 forKey:@"age"];
            ck("existing.by.id.same", [ctx existingObjectWithID:[o objectID] error:&err] == o);
            ck("ctx.save.q", [ctx save:&err]);
            [o setValue:@"changed" forKey:@"name"];
            [ctx refreshAllObjects];
            val("refresh.reverted", [o valueForKey:@"name"]);
            val("qgt.ctx.default", [ctx queryGenerationToken]);
            err = nil;
            BOOL set = [ctx setQueryGenerationFromToken:[NSQueryGenerationToken currentQueryGenerationToken] error:&err];
            ck("qgt.ctx.set.current", set);
            errval("qgt.ctx.set.err", err);
            ck("qgt.ctx.token.is.current", [ctx queryGenerationToken] == [NSQueryGenerationToken currentQueryGenerationToken]);
            __block BOOL ran = NO;
            [c performBlockAndWait:^{ ran = YES; }];
            ck("coord.performBlockAndWait", ran);
        });

        NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:@"F59probe.sqlite"];
        NSString *cpath = [NSTemporaryDirectory() stringByAppendingPathComponent:@"F59container.sqlite"];
        NSString *hpath = [NSTemporaryDirectory() stringByAppendingPathComponent:@"F59history.sqlite"];
        [[NSFileManager defaultManager] removeItemAtPath:path error:NULL];
        [[NSFileManager defaultManager] removeItemAtPath:cpath error:NULL];
        [[NSFileManager defaultManager] removeItemAtPath:hpath error:NULL];

        runSection("memory", ^{
            NSError *err = nil;
            NSPersistentStoreCoordinator *coord = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model];
            NSPersistentStore *mem = [coord addPersistentStoreWithType:NSInMemoryStoreType configuration:nil URL:nil options:nil error:&err];
            ck("mem.add", mem != nil);
            errval("mem.add.err", err);

            NSManagedObjectContext *ctx = [[NSManagedObjectContext alloc] init];
            [ctx setPersistentStoreCoordinator:coord];
            ck("ctx.coordinator", [ctx persistentStoreCoordinator] == coord);

            insertPerson(ctx, @"alice", 31, @"paris");
            insertPerson(ctx, @"bob", 25, @"tokyo");
            insertPerson(ctx, @"carol", 42, @"paris");
            insertPerson(ctx, @"dave", 25, @"lima");
            val("class.NSSaveChangesRequest", @(NSClassFromString(@"NSSaveChangesRequest") != nil));
            for(NSManagedObject *o in [ctx insertedObjects]){
                NSError *ve = nil;
                if(![o validateForInsert:&ve]){
                    val("validate.fail.key", [[ve userInfo] objectForKey:NSValidationKeyErrorKey]);
                    val("validate.fail.code", @([ve code]));
                    break;
                }
            }
            ck("ctx.hasChanges.preSave", [ctx hasChanges]);
            val("ctx.inserted.preSave", @([[ctx insertedObjects] count]));
            ck("ctx.save.insert", [ctx save:&err]);
            errval("ctx.save.insert.err", err);
            val("ctx.save.insert.err.key", [[err userInfo] objectForKey:NSValidationKeyErrorKey]);
            val("ctx.save.insert.err.entity", [[[[err userInfo] objectForKey:NSValidationObjectErrorKey] entity] name]);
            ck("ctx.hasChanges.postSave", ![ctx hasChanges]);

            NSFetchRequest *fr = [[NSFetchRequest alloc] initWithEntityName:@"Person"];
            [fr setSortDescriptors:@[[NSSortDescriptor sortDescriptorWithKey:@"name" ascending:YES]]];
            NSArray *all = [ctx executeFetchRequest:fr error:&err];
            val("fetch.all.count", @(all.count));
            val("fetch.all.names", names(all, @"name"));

            [fr setPredicate:[NSPredicate predicateWithFormat:@"age > 30 AND city == %@", @"paris"]];
            NSArray *p = [ctx executeFetchRequest:fr error:&err];
            val("fetch.pred.count", @(p.count));
            val("fetch.pred.names", names(p, @"name"));

            [fr setPredicate:nil];
            val("count.all", @([ctx countForFetchRequest:fr error:&err]));

            [fr setFetchLimit:2];
            [fr setFetchOffset:1];
            val("fetch.limit.check", @([fr fetchLimit]));
            val("fetch.offset.check", @([fr fetchOffset]));
            val("fetch.limit.names", names([ctx executeFetchRequest:fr error:&err], @"name"));

            [fr setFetchLimit:0];
            [fr setFetchOffset:0];
            [fr setPredicate:[NSPredicate predicateWithFormat:@"(name BEGINSWITH %@ OR age == %@) AND NOT (city == %@)", @"a", @25, @"lima"]];
            [fr setSortDescriptors:@[[NSSortDescriptor sortDescriptorWithKey:@"age" ascending:YES],
                                     [NSSortDescriptor sortDescriptorWithKey:@"name" ascending:YES]]];
            val("fetch.compound.names", names([ctx executeFetchRequest:fr error:&err], @"name"));

            [fr setPredicate:[NSPredicate predicateWithFormat:@"name == %@", @"bob"]];
            [fr setSortDescriptors:nil];
            NSArray *bob = [ctx executeFetchRequest:fr error:&err];
            if (bob.count == 1) [[bob objectAtIndex:0] setValue:@26 forKey:@"age"];
            ck("ctx.save.update", [ctx save:&err]);
            NSFetchRequest *fr2 = [[NSFetchRequest alloc] initWithEntityName:@"Person"];
            [fr2 setPredicate:[NSPredicate predicateWithFormat:@"age == 26"]];
            val("fetch.updated.count", @([[ctx executeFetchRequest:fr2 error:&err] count]));

            if (bob.count == 1) [ctx deleteObject:[bob objectAtIndex:0]];
            ck("ctx.save.delete", [ctx save:&err]);
            val("count.afterDelete", @([ctx countForFetchRequest:fr2 error:&err]));

            NSFetchRequest *ffr = [[NSFetchRequest alloc] initWithEntityName:@"Person"];
            [ffr setSortDescriptors:@[[NSSortDescriptor sortDescriptorWithKey:@"city" ascending:YES],
                                      [NSSortDescriptor sortDescriptorWithKey:@"name" ascending:YES]]];
            NSFetchedResultsController *frc = [[NSFetchedResultsController alloc] initWithFetchRequest:ffr managedObjectContext:ctx sectionNameKeyPath:@"city" cacheName:nil];
            NSError *ferr = nil;
            ck("frc.performFetch", [frc performFetch:&ferr]);
            errval("frc.performFetch.err", ferr);
            val("frc.fetched.count", @([[frc fetchedObjects] count]));
            val("frc.sections.count", @([[frc sections] count]));
            for(id<NSFetchedResultsSectionInfo> section in [frc sections])
                printf("frc.section %s:%lu\n", [[section name] UTF8String], (unsigned long)[section numberOfObjects]);
            val("frc.indexTitles", [frc sectionIndexTitles]);

            NSManagedObject *paris = [NSEntityDescription insertNewObjectForEntityForName:@"Department" inManagedObjectContext:ctx];
            [paris setValue:@"paris" forKey:@"name"];
            [paris setValue:@1 forKey:@"code"];
            NSManagedObject *lima = [NSEntityDescription insertNewObjectForEntityForName:@"Department" inManagedObjectContext:ctx];
            [lima setValue:@"lima" forKey:@"name"];
            [lima setValue:@2 forKey:@"code"];
            NSFetchRequest *allfr = [[NSFetchRequest alloc] initWithEntityName:@"Person"];
            for(NSManagedObject *o in [ctx executeFetchRequest:allfr error:&err]){
                NSString *city=[o valueForKey:@"city"];
                [o setValue:[city isEqualToString:@"lima"]?lima:paris forKey:@"department"];
            }
            ck("ctx.save.relationships", [ctx save:&err]);
            NSFetchRequest *relfr = [[NSFetchRequest alloc] initWithEntityName:@"Person"];
            [relfr setPredicate:[NSPredicate predicateWithFormat:@"department.name == %@", @"paris"]];
            [relfr setSortDescriptors:@[[NSSortDescriptor sortDescriptorWithKey:@"name" ascending:YES]]];
            val("fetch.rel.names", names([ctx executeFetchRequest:relfr error:&err], @"name"));
            val("rel.people.paris", @([[[ctx objectWithID:[paris objectID]] valueForKey:@"people"] count]));
            val("rel.people.lima", @([[[ctx objectWithID:[lima objectID]] valueForKey:@"people"] count]));

            NSSaveChangesRequest *scr = [[NSSaveChangesRequest alloc] initWithInsertedObjects:[ctx insertedObjects] updatedObjects:nil deletedObjects:nil lockedObjects:nil];
            val("savechanges.requestType", @([scr requestType]));
            val("savechanges.inserted.count", @([[scr insertedObjects] count]));
            NSFetchRequestExpression *fe = (NSFetchRequestExpression *)[NSFetchRequestExpression expressionForFetch:[NSExpression expressionForConstantValue:allfr] context:[NSExpression expressionForConstantValue:ctx] countOnly:YES];
            val("fetchreqexpr.countOnly", @([fe isCountOnlyRequest]));
            val("fetchreqexpr.value", [fe expressionValueWithObject:nil context:nil]);
        });

        runSection("sqlite", ^{
            NSError *err = nil;
            NSPersistentStoreCoordinator *c2 = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model];
            NSPersistentStore *sq = [c2 addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:[NSURL fileURLWithPath:path] options:nil error:&err];
            ck("sqlite.add", sq != nil);
            errval("sqlite.add.err", err);
            val("sqlite.type", [sq type]);
            NSManagedObjectContext *ctx2 = [[NSManagedObjectContext alloc] init];
            [ctx2 setPersistentStoreCoordinator:c2];
            insertPerson(ctx2, @"erin", 55, @"oslo");
            insertPerson(ctx2, @"frank", 20, @"rome");
            insertPerson(ctx2, @"gina", 38, @"oslo");
            ck("sqlite.save", [ctx2 save:&err]);
            errval("sqlite.save.err", err);

            NSExpressionDescription *ed = [[NSExpressionDescription alloc] init];
            [ed setName:@"totalAge"];
            [ed setExpression:[NSExpression expressionForFunction:@"sum:" arguments:@[[NSExpression expressionForKeyPath:@"age"]]]];
            [ed setExpressionResultType:NSInteger64AttributeType];
            NSExpressionDescription *edc = [[NSExpressionDescription alloc] init];
            [edc setName:@"people"];
            [edc setExpression:[NSExpression expressionForFunction:@"count:" arguments:@[[NSExpression expressionForKeyPath:@"age"]]]];
            [edc setExpressionResultType:NSInteger64AttributeType];
            NSExpressionDescription *edm = [[NSExpressionDescription alloc] init];
            [edm setName:@"oldest"];
            [edm setExpression:[NSExpression expressionForFunction:@"max:" arguments:@[[NSExpression expressionForKeyPath:@"age"]]]];
            [edm setExpressionResultType:NSInteger64AttributeType];
            NSFetchRequest *agg = [[NSFetchRequest alloc] initWithEntityName:@"Person"];
            [agg setResultType:NSDictionaryResultType];
            [agg setPropertiesToFetch:@[ed, edc, edm]];
            NSArray *aggRes = [ctx2 executeFetchRequest:agg error:&err];
            errval("expr.sum.err", err);
            val("expr.sum", aggRes.count ? [aggRes[0] objectForKey:@"totalAge"] : @"(none)");
            val("expr.count", aggRes.count ? [aggRes[0] objectForKey:@"people"] : @"(none)");
            val("expr.max", aggRes.count ? [aggRes[0] objectForKey:@"oldest"] : @"(none)");

            NSPersistentStoreCoordinator *c3 = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model];
            NSPersistentStore *sq2 = [c3 addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:[NSURL fileURLWithPath:path] options:nil error:&err];
            ck("sqlite.reopen", sq2 != nil);
            errval("sqlite.reopen.err", err);
            NSManagedObjectContext *ctx3 = [[NSManagedObjectContext alloc] init];
            [ctx3 setPersistentStoreCoordinator:c3];
            NSFetchRequest *fr3 = [[NSFetchRequest alloc] initWithEntityName:@"Person"];
            [fr3 setSortDescriptors:@[[NSSortDescriptor sortDescriptorWithKey:@"name" ascending:YES]]];
            [fr3 setPredicate:[NSPredicate predicateWithFormat:@"age >= 30"]];
            val("sqlite.reopen.names", names([ctx3 executeFetchRequest:fr3 error:&err], @"name"));

            NSDictionary *md = [sq2 metadata];
            val("sqlite.metadata.hasType", @([md objectForKey:NSStoreTypeKey] != nil));
            val("sqlite.metadata.hasModelHashes", @([md objectForKey:NSStoreModelVersionHashesKey] != nil));
        });

        runSection("history", ^{
            NSError *err = nil;
            NSDictionary *options = [NSDictionary dictionaryWithObject:[NSNumber numberWithBool:YES] forKey:NSPersistentHistoryTrackingKey];
            NSPersistentStoreCoordinator *hc = [[NSPersistentStoreCoordinator alloc] initWithManagedObjectModel:model];
            NSPersistentStore *hs = [hc addPersistentStoreWithType:NSSQLiteStoreType configuration:nil URL:[NSURL fileURLWithPath:hpath] options:options error:&err];
            ck("history.add", hs != nil);
            errval("history.add.err", err);

            NSManagedObjectContext *hctx = [[NSManagedObjectContext alloc] init];
            [hctx setPersistentStoreCoordinator:hc];
            insertPerson(hctx, @"ivy", 30, @"oslo");
            ck("history.save1", [hctx save:&err]);
            insertPerson(hctx, @"jon", 40, @"oslo");
            ck("history.save2", [hctx save:&err]);

            NSPersistentHistoryChangeRequest *req = [NSPersistentHistoryChangeRequest fetchHistoryAfterToken:nil];
            NSPersistentHistoryResult *res = [hctx executeRequest:req error:&err];
            errval("history.fetch.err", err);
            NSArray *txns = [res result];
            val("history.txns.count", @([txns count]));
            NSUInteger changes = 0;
            for (NSPersistentHistoryTransaction *t in txns)
                changes += [[t changes] count];
            val("history.changes.count", @(changes));
            if ([txns count]) {
                NSPersistentHistoryTransaction *first = [txns objectAtIndex:0];
                NSArray *ch = [first changes];
                val("history.first.changes", @([ch count]));
                if ([ch count]) {
                    NSPersistentHistoryChange *change = [ch objectAtIndex:0];
                    val("history.change.type", @([change changeType]));
                    val("history.change.entity", [[[change changedObjectID] entity] name]);
                }
            }
        });

        runSection("container", ^{
            NSError *err = nil;
            NSPersistentContainer *pc = [NSPersistentContainer persistentContainerWithName:@"Probe" managedObjectModel:model];
            val("container.name", [pc name]);
            NSPersistentStoreDescription *d = [NSPersistentStoreDescription persistentStoreDescriptionWithURL:[NSURL fileURLWithPath:cpath]];
            val("container.desc.type.default", [d type]);
            [d setShouldAddStoreAsynchronously:NO];
            [pc setPersistentStoreDescriptions:@[d]];
            __block BOOL loaded = NO;
            __block NSError *loadErr = nil;
            [pc loadPersistentStoresWithCompletionHandler:^(NSPersistentStoreDescription *desc, NSError *e) {
                loaded = (e == nil);
                loadErr = [e retain];
            }];
            ck("container.loaded", loaded);
            errval("container.load.err", loadErr);
            NSManagedObjectContext *vc = [pc viewContext];
            ck("container.viewContext", vc != nil);
            if (vc) {
                insertPerson(vc, @"hank", 64, @"kyiv");
                ck("container.save", [vc save:&err]);
                NSFetchRequest *cfr = [[NSFetchRequest alloc] initWithEntityName:@"Person"];
                val("container.fetch.count", @([[vc executeFetchRequest:cfr error:&err] count]));
            }
        });

        [[NSFileManager defaultManager] removeItemAtPath:path error:NULL];
        [[NSFileManager defaultManager] removeItemAtPath:cpath error:NULL];
    }
    printf("FAILS %d\n", fails);
    return fails ? 1 : 0;
}
