/*
 * SPDX-License-Identifier: MPL-2.0
 */

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

extern NSString *const CNErrorDomain;

typedef NS_ENUM(NSInteger, CNErrorCode) {
    CNErrorCodeCommunicationError = 1,
    CNErrorCodeDataAccessError = 2,
    CNErrorCodeAuthorizationDenied = 100,
    CNErrorCodeNoAccessableWritableContainers = 101,
    CNErrorCodeUnauthorizedKeys = 102,
    CNErrorCodeFeatureDisabledByUser = 103,
    CNErrorCodeFeatureNotAvailable = 104,
    CNErrorCodeRecordDoesNotExist = 200,
    CNErrorCodeInsertedRecordAlreadyExists = 201,
    CNErrorCodeContainmentCycle = 202,
    CNErrorCodeContainmentScope = 203,
    CNErrorCodeParentRecordDoesNotExist = 204,
    CNErrorCodeRecordIdentifierInvalid = 205,
    CNErrorCodeRecordAlreadyExists = 206,
    CNErrorCodeRecordNotWritable = 207,
    CNErrorCodeParentContainerNotWritable = 208,
    CNErrorCodeValidationMultipleErrors = 300,
    CNErrorCodeValidationTypeMismatch = 301,
    CNErrorCodeValidationConfigurationError = 302,
    CNErrorCodePredicateInvalid = 400,
    CNErrorCodePolicyViolation = 500,
    CNErrorCodeClientIdentifierInvalid = 600,
    CNErrorCodeClientIdentifierDoesNotExist = 601,
    CNErrorCodeClientIdentifierCollision = 602,
    CNErrorCodeChangeHistoryExpired = 603,
    CNErrorCodeChangeHistoryInvalidAnchor = 604,
    CNErrorCodeChangeHistoryInvalidFetchRequest = 605,
    CNErrorCodeVCardMalformed = 700,
    CNErrorCodeVCardSummarizationError = 701,
};

NS_ASSUME_NONNULL_END
