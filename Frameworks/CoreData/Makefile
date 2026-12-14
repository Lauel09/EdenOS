FRAMEWORK=CoreData
SLF = /System/Library/Frameworks
INSTALL_NAME_DIR = ${SLF}/${FRAMEWORK}.framework/Versions/${FMWK_VERSION}
SUBDIR =
MK_WERROR = no

SRCS= \
CoreDataErrors.m \
CoreDataConstants.m \
NSAtomicStore.m \
NSAtomicStoreCacheNode.m \
NSAttributeDescription.m \
NSEntityDescription.m \
NSFetchRequest.m \
NSFetchedPropertyDescription.m \
NSFetchedResultsController.m \
NSExpressionDescription.m \
NSMappingModel.m \
NSBatchRequests.m \
NSAsynchronousFetch.m \
NSEntityMapping.m \
NSEntityMigrationPolicy.m \
NSMigrationManager.m \
NSPropertyMapping.m \
NSInMemoryPersistentStore.m \
NSManagedObject.m \
NSManagedObjectContext.m \
NSManagedObjectID.m \
NSManagedObjectModel.m \
NSManagedObjectMutableSet.m \
NSManagedObjectSet.m \
NSManagedObjectSetEnumerator.m \
NSMergePolicy.m \
NSPersistentStore.m \
NSPersistentContainer.m \
NSPersistentHistoryRequests.m \
NSPersistentHistoryToken.m \
NSPersistentHistoryTransaction.m \
NSPersistentHistoryChange.m \
NSPersistentStoreCoordinator.m \
NSPropertyDescription.m \
NSRelationshipDescription.m \
NSSQLitePersistentStore.m \
NSSaveChangesRequest.m \
NSFetchRequestExpression.m \
NSCompositeAttributeDescription.m \
NSDerivedAttributeDescription.m \
NSFetchIndexDescription.m \
NSFetchIndexElementDescription.m \
NSMigrationStage.m \
NSLightweightMigrationStage.m \
NSStagedMigrationManager.m \
NSQueryGenerationToken.m \
NSIncrementalStoreNode.m \
NSManagedObjectModelReference.m \
NSCustomMigrationStage.m \
NSXMLPersistentStore.m \
sqlite_embed.c

SQLITE=	${.CURDIR:H:H}/contrib/sqlite3

INCS= \
CoreData.h \
CoreDataErrors.h \
CoreDataExports.h \
NSAtomicStore.h \
NSAtomicStoreCacheNode.h \
NSAttributeDescription.h \
NSEntityDescription-Private.h \
NSEntityDescription.h \
NSFetchRequest.h \
NSFetchedPropertyDescription.h \
NSFetchedResultsController.h \
NSExpressionDescription.h \
NSMappingModel.h \
NSBatchDeleteRequest.h \
NSBatchInsertRequest.h \
NSBatchRequests-Private.h \
NSBatchUpdateRequest.h \
NSPersistentStoreRequest.h \
NSPersistentStoreResult.h \
NSEntityMapping.h \
NSEntityMigrationPolicy.h \
NSMigrationManager.h \
NSPropertyMapping.h \
NSInMemoryPersistentStore.h \
NSManagedObject-Private.h \
NSManagedObject.h \
NSManagedObjectContext-Private.h \
NSManagedObjectContext.h \
NSManagedObjectID-Private.h \
NSManagedObjectID.h \
NSManagedObjectModel.h \
NSManagedObjectMutableSet.h \
NSManagedObjectSet.h \
NSManagedObjectSetEnumerator.h \
NSMergePolicy.h \
NSPersistentStore.h \
NSPersistentContainer.h \
NSPersistentHistoryChange.h \
NSPersistentHistoryChangeRequest.h \
NSPersistentHistoryToken.h \
NSPersistentHistoryTransaction.h \
NSPersistentHistory-Private.h \
NSPersistentStoreDescription.h \
NSPersistentStoreCoordinator-Private.h \
NSPersistentStoreCoordinator.h \
NSPropertyDescription.h \
NSRelationshipDescription.h \
NSSQLitePersistentStore.h \
NSSaveChangesRequest.h \
NSFetchRequestExpression.h \
NSCompositeAttributeDescription.h \
NSDerivedAttributeDescription.h \
NSFetchIndexDescription.h \
NSFetchIndexElementDescription.h \
NSMigrationStage.h \
NSLightweightMigrationStage.h \
NSStagedMigrationManager.h \
NSQueryGenerationToken.h \
NSIncrementalStoreNode.h \
NSManagedObjectModelReference.h \
NSCustomMigrationStage.h \
NSXMLPersistentStore.h

RESOURCES=Info.plist English.lproj
CFLAGS+= -I${.CURDIR:H} -I${.CURDIR:H}/Foundation/Headers -I${SQLITE} -fblocks \
	-Wno-implicit-function-declaration -Wno-error -Wno-deprecated-objc-isa-usage
LDFLAGS+= -F${SYSROOT_DIR}/System/Library/Frameworks \
	-framework Foundation -framework CoreFoundation -lobjc -lSystem

fmwk-install-hook:
.for dir in ${RAVYN_SDKROOT}/System/Library/Frameworks/ ${SYSROOT_DIR}/System/Library/Frameworks/
	mkdir -p ${dir}
	rm -rf ${dir}${FRAMEWORK}.framework
	cp -Rf ${.OBJDIR}/${FRAMEWORK}.framework ${dir}
.endfor

.include <rvn.framework.mk>
