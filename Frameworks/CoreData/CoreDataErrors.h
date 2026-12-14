#import <Foundation/NSString.h>
#import <CoreData/CoreDataExports.h>

COREDATA_EXPORT NSString *const NSAffectedStoresErrorKey;
COREDATA_EXPORT NSString *const NSDetailedErrorsKey;
COREDATA_EXPORT NSString *const NSPersistentStoreSaveConflictsErrorKey;
COREDATA_EXPORT NSString *const NSValidationObjectErrorKey;
COREDATA_EXPORT NSString *const NSValidationKeyErrorKey;
COREDATA_EXPORT NSString *const NSValidationPredicateErrorKey;
COREDATA_EXPORT NSString *const NSValidationValueErrorKey;
COREDATA_EXPORT NSString * const NSAffectedObjectsErrorKey;
COREDATA_EXPORT NSString * const NSSQLiteErrorDomain;

enum {
    NSManagedObjectValidationError = 1550,
    NSManagedObjectConstraintValidationError = 1551,
    NSValidationMultipleErrorsError = 1560,
    NSValidationMissingMandatoryPropertyError = 1570,
    NSValidationRelationshipLacksMinimumCountError = 1580,
    NSValidationRelationshipExceedsMaximumCountError = 1590,
    NSValidationRelationshipDeniedDeleteError = 1600,
    NSValidationNumberTooLargeError = 1610,
    NSValidationNumberTooSmallError = 1620,
    NSValidationDateTooLateError = 1630,
    NSValidationDateTooSoonError = 1640,
    NSValidationInvalidDateError = 1650,
    NSValidationStringTooLongError = 1660,
    NSValidationStringTooShortError = 1670,
    NSValidationStringPatternMatchingError = 1680,
    NSValidationInvalidURIError = 1690,
    NSPersistentStoreInvalidTypeError = 134000,
    NSPersistentStoreTypeMismatchError = 134010,
    NSPersistentStoreIncompatibleSchemaError = 134020,
    NSPersistentStoreSaveError = 134030,
    NSPersistentStoreIncompleteSaveError = 134040,
    NSPersistentStoreSaveConflictsError = 134050,
    NSManagedObjectMergeError = 133020,
    NSPersistentStoreOperationError = 134070,
    NSPersistentStoreOpenError = 134080,
    NSPersistentStoreTimeoutError = 134090,
    NSPersistentStoreUnsupportedRequestTypeError = 134091,
    NSPersistentStoreIncompatibleVersionHashError = 134100,
    NSPersistentHistoryTokenExpiredError = 134301,
};
