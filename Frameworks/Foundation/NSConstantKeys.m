/* ravynOS Foundation constant strings and helpers that macOS binaries
   import from Foundation; values from host probes (tools/tests/diff-cf). */
#import <Foundation/NSData.h>
#import <Foundation/NSError.h>
#import <Foundation/NSGeometry.h>
#import <Foundation/NSString.h>
#import <Foundation/NSFileManager.h>
#include <string.h>

NSString *const NSDebugDescriptionErrorKey = @"NSDebugDescription";
NSString *const NSURLErrorKey = @"NSURL";
NSString *const NSFileExtensionHidden = @"NSFileExtensionHidden";
NSString *const NSKeyedArchiveRootObjectKey = @"root";
NSString *const NSUserActivityTypeBrowsingWeb = @"NSUserActivityTypeBrowsingWeb";
NSString *const NSPresentationIntentAttributeName = @"NSPresentationIntent";
NSString *const NSURLSessionDownloadTaskResumeData = @"NSURLSessionDownloadTaskResumeData";

const NSEdgeInsets NSEdgeInsetsZero = {0, 0, 0, 0};

NSString *NSFileTypeForHFSTypeCode(unsigned int hfsFileTypeCode) {
    char bytes[5];
    bytes[0] = (char)(hfsFileTypeCode >> 24);
    bytes[1] = (char)(hfsFileTypeCode >> 16);
    bytes[2] = (char)(hfsFileTypeCode >> 8);
    bytes[3] = (char)hfsFileTypeCode;
    bytes[4] = 0;
    NSString *content = [[[NSString alloc] initWithBytes:bytes length:strlen(bytes)
        encoding:NSMacOSRomanStringEncoding] autorelease];
    return [NSString stringWithFormat:@"'%@'", content];
}

unsigned int NSHFSTypeCodeFromFileType(NSString *fileTypeString) {
    if (fileTypeString == nil || [fileTypeString length] != 6) {
        return 0;
    }
    if ([fileTypeString characterAtIndex:0] != '\'' ||
        [fileTypeString characterAtIndex:5] != '\'') {
        return 0;
    }
    NSString *inner = [fileTypeString substringWithRange:NSMakeRange(1, 4)];
    NSData *data = [inner dataUsingEncoding:NSMacOSRomanStringEncoding allowLossyConversion:NO];
    if (data == nil || [data length] != 4) {
        return 0;
    }
    const unsigned char *b = (const unsigned char *)[data bytes];
    return ((unsigned int)b[0] << 24) | ((unsigned int)b[1] << 16) | ((unsigned int)b[2] << 8) |
           (unsigned int)b[3];
}

NSString *const NSXMLParserErrorDomain = @"NSXMLParserErrorDomain";
NSString *const NSUserDefaultsSizeLimitExceededNotification = @"com.apple.CFPreferences.byteCountLimitReached";
NSString *const NSUnionOfSetsKeyValueOperator = @"unionOfSets";
NSString *const NSUnionOfObjectsKeyValueOperator = @"unionOfObjects";
NSString *const NSUnionOfArraysKeyValueOperator = @"unionOfArrays";
NSString *const NSUndoManagerGroupIsDiscardableKey = @"NSUndoManagerGroupIsDiscardableKey";
NSString *const NSUndoManagerDidCloseUndoGroupNotification = @"NSUndoManagerDidCloseUndoGroupNotification";
NSString *const NSUbiquityIdentityDidChangeNotification = @"NSUbiquityIdentityDidChangeNotification";
NSString *const NSUbiquitousKeyValueStoreDidChangeExternallyNotification = @"NSUbiquitousKeyValueStoreDidChangeExternallyNotification";
NSString *const NSUbiquitousKeyValueStoreChangedKeysKey = @"NSUbiquitousKeyValueStoreChangedKeysKey";
NSString *const NSUbiquitousKeyValueStoreChangeReasonKey = @"NSUbiquitousKeyValueStoreChangeReasonKey";
NSString *const NSURLErrorNetworkUnavailableReasonKey = @"NSURLErrorNetworkUnavailableReasonKey";
NSString *const NSURLErrorFailingURLPeerTrustErrorKey = @"NSURLErrorFailingURLPeerTrustErrorKey";
NSString *const NSURLErrorFailingURLErrorKey = @"NSErrorFailingURLKey";
NSString *const NSURLErrorFailingURLStringErrorKey = @"NSErrorFailingURLStringKey";
NSString *const NSURLErrorBackgroundTaskCancelledReasonKey = @"NSURLErrorBackgroundTaskCancelledReasonKey";
NSString *const NSTextCheckingZIPKey = @"ZIP";
NSString *const NSTextCheckingStreetKey = @"Street";
NSString *const NSTextCheckingStateKey = @"State";
NSString *const NSTextCheckingPhoneKey = @"Phone";
NSString *const NSTextCheckingOrganizationKey = @"Organization";
NSString *const NSTextCheckingNameKey = @"Name";
NSString *const NSTextCheckingJobTitleKey = @"JobTitle";
NSString *const NSTextCheckingFlightKey = @"Flight";
NSString *const NSTextCheckingCountryKey = @"Country";
NSString *const NSTextCheckingCityKey = @"City";
NSString *const NSTextCheckingAirlineKey = @"Airline";
NSString *const NSSumKeyValueOperator = @"sum";
NSString *const NSStringEncodingErrorKey = @"NSStringEncoding";
NSString *const NSStringEncodingDetectionUseOnlySuggestedEncodingsKey = @"NSStringEncodingDetectionUseOnlySuggestedEncodingsKey";
NSString *const NSStringEncodingDetectionSuggestedEncodingsKey = @"NSStringEncodingDetectionSuggestedEncodingsKey";
NSString *const NSStringEncodingDetectionLossySubstitutionKey = @"NSStringEncodingDetectionLossySubstitutionKey";
NSString *const NSStringEncodingDetectionLikelyLanguageKey = @"NSStringEncodingDetectionLikelyLanguageKey";
NSString *const NSStringEncodingDetectionFromWindowsKey = @"NSStringEncodingDetectionFromWindowsKey";
NSString *const NSStringEncodingDetectionDisallowedEncodingsKey = @"NSStringEncodingDetectionDisallowedEncodingsKey";
NSString *const NSStringEncodingDetectionAllowLossyKey = @"NSStringEncodingDetectionAllowLossyKey";
NSString *const NSStreamSocketSSLErrorDomain = @"NSStreamSocketSSLErrorDomain";
NSString *const NSStreamSOCKSErrorDomain = @"NSStreamSOCKSErrorDomain";
NSString *const NSStreamNetworkServiceTypeVoice = @"kCFStreamNetworkServiceTypeVoice";
NSString *const NSStreamNetworkServiceTypeVoIP = @"kCFStreamNetworkServiceTypeVoIP";
NSString *const NSStreamNetworkServiceTypeVideo = @"kCFStreamNetworkServiceTypeVideo";
NSString *const NSStreamNetworkServiceTypeCallSignaling = @"kCFStreamNetworkServiceTypeCallSignaling";
NSString *const NSStreamNetworkServiceTypeBackground = @"kCFStreamNetworkServiceTypeBackground";
NSString *const NSStreamNetworkServiceType = @"kCFStreamNetworkServiceType";
NSString *const NSSecureUnarchiveFromDataTransformerName = @"NSSecureUnarchiveFromData";
NSString *const NSProgressThroughputKey = @"NSProgressThroughputKey";
NSString *const NSProgressKindFile = @"NSProgressKindFile";
NSString *const NSProgressFileURLKey = @"NSProgressFileURLKey";
NSString *const NSProgressFileTotalCountKey = @"NSProgressFileTotalCountKey";
NSString *const NSProgressFileOperationKindUploading = @"NSProgressFileOperationKindUploading";
NSString *const NSProgressFileOperationKindReceiving = @"NSProgressFileOperationKindReceiving";
NSString *const NSProgressFileOperationKindKey = @"NSProgressFileOperationKindKey";
NSString *const NSProgressFileOperationKindDuplicating = @"NSProgressFileOperationKindDuplicating";
NSString *const NSProgressFileOperationKindDownloading = @"NSProgressFileOperationKindDownloading";
NSString *const NSProgressFileOperationKindDecompressingAfterDownloading = @"NSProgressFileOperationKindDecompressingAfterDownloading";
NSString *const NSProgressFileOperationKindCopying = @"NSProgressFileOperationKindCopying";
NSString *const NSProgressFileIconKey = @"NSProgressFileIconKey";
NSString *const NSProgressFileCompletedCountKey = @"NSProgressFileCompletedCountKey";
NSString *const NSProgressFileAnimationImageOriginalRectKey = @"NSProgressFileAnimationImageOriginalRectKey";
NSString *const NSProgressFileAnimationImageKey = @"NSProgressFlyToImageKey";
NSString *const NSProgressEstimatedTimeRemainingKey = @"NSProgressEstimatedTimeRemainingKey";
NSString *const NSProcessInfoThermalStateDidChangeNotification = @"NSProcessInfoThermalStateDidChangeNotification";
NSString *const NSProcessInfoPowerStateDidChangeNotification = @"NSProcessInfoPowerStateDidChangeNotification";
NSString *const NSPortTimeoutException = @"NSPortTimeoutException";
NSString *const NSPortSendException = @"NSPortSendException";
NSString *const NSPortReceiveException = @"NSPortReceiveException";
NSString *const NSPersonNameComponentSuffix = @"nameSuffix";
NSString *const NSPersonNameComponentPrefix = @"namePrefix";
NSString *const NSPersonNameComponentNickname = @"nickname";
NSString *const NSPersonNameComponentMiddleName = @"middleName";
NSString *const NSPersonNameComponentKey = @"NSPersonNameComponentKey";
NSString *const NSPersonNameComponentGivenName = @"givenName";
NSString *const NSPersonNameComponentFamilyName = @"familyName";
NSString *const NSPersonNameComponentDelimiter = @"delimiter";
NSString *const NSOperationNotSupportedForKeyException = @"NSOperationNotSupportedForKey";
NSString *const NSOldStyleException = @"NSOldStyleException";
NSString *const NSObjectNotAvailableException = @"NSObjectNotAvailableException";
NSString *const NSObjectInaccessibleException = @"NSObjectInaccessibleException";
NSString *const NSMultipleUnderlyingErrorsKey = @"NSMultipleUnderlyingErrorsKey";
NSString *const NSMinimumKeyValueOperator = @"min";
NSString *const NSMetadataUbiquitousSharedItemRoleParticipant = @"NSMetadataUbiquitousSharedItemRoleParticipant";
NSString *const NSMetadataUbiquitousSharedItemRoleOwner = @"NSMetadataUbiquitousSharedItemRoleOwner";
NSString *const NSMetadataUbiquitousSharedItemPermissionsReadWrite = @"NSMetadataUbiquitousSharedItemPermissionsReadWrite";
NSString *const NSMetadataUbiquitousSharedItemPermissionsReadOnly = @"NSMetadataUbiquitousSharedItemPermissionsReadOnly";
NSString *const NSMetadataUbiquitousSharedItemOwnerNameComponentsKey = @"NSMetadataUbiquitousSharedItemOwnerNameComponentsKey";
NSString *const NSMetadataUbiquitousSharedItemMostRecentEditorNameComponentsKey = @"NSMetadataUbiquitousSharedItemMostRecentEditorNameComponentsKey";
NSString *const NSMetadataUbiquitousSharedItemCurrentUserRoleKey = @"NSMetadataUbiquitousSharedItemCurrentUserRoleKey";
NSString *const NSMetadataUbiquitousSharedItemCurrentUserPermissionsKey = @"NSMetadataUbiquitousSharedItemCurrentUserPermissionsKey";
NSString *const NSMetadataUbiquitousItemUploadingErrorKey = @"NSMetadataUbiquitousItemUploadingErrorKey";
NSString *const NSMetadataUbiquitousItemURLInLocalContainerKey = @"NSMetadataUbiquitousItemURLInLocalContainerKey";
NSString *const NSMetadataUbiquitousItemPercentUploadedKey = @"NSMetadataUbiquitousItemPercentUploadedKey";
NSString *const NSMetadataUbiquitousItemPercentDownloadedKey = @"NSMetadataUbiquitousItemPercentDownloadedKey";
NSString *const NSMetadataUbiquitousItemIsUploadingKey = @"NSMetadataUbiquitousItemIsUploadingKey";
NSString *const NSMetadataUbiquitousItemIsUploadedKey = @"NSMetadataUbiquitousItemIsUploadedKey";
NSString *const NSMetadataUbiquitousItemIsSharedKey = @"NSMetadataUbiquitousItemIsSharedKey";
NSString *const NSMetadataUbiquitousItemIsExternalDocumentKey = @"NSMetadataUbiquitousItemIsExternalDocumentKey";
NSString *const NSMetadataUbiquitousItemIsDownloadingKey = @"NSMetadataUbiquitousItemIsDownloadingKey";
NSString *const NSMetadataUbiquitousItemHasUnresolvedConflictsKey = @"NSMetadataUbiquitousItemHasUnresolvedConflictsKey";
NSString *const NSMetadataUbiquitousItemDownloadingStatusNotDownloaded = @"NSMetadataUbiquitousItemDownloadingStatusNotDownloaded";
NSString *const NSMetadataUbiquitousItemDownloadingStatusKey = @"NSMetadataUbiquitousItemDownloadingStatusKey";
NSString *const NSMetadataUbiquitousItemDownloadingStatusDownloaded = @"NSMetadataUbiquitousItemDownloadingStatusDownloaded";
NSString *const NSMetadataUbiquitousItemDownloadingStatusCurrent = @"NSMetadataUbiquitousItemDownloadingStatusCurrent";
NSString *const NSMetadataUbiquitousItemDownloadingErrorKey = @"NSMetadataUbiquitousItemDownloadingErrorKey";
NSString *const NSMetadataUbiquitousItemDownloadRequestedKey = @"NSMetadataUbiquitousItemDownloadRequestedKey";
NSString *const NSMetadataUbiquitousItemContainerDisplayNameKey = @"NSMetadataUbiquitousItemContainerDisplayNameKey";
NSString *const NSMetadataQueryUserHomeScope = @"kMDQueryScopeHome";
NSString *const NSMetadataQueryUpdateRemovedItemsKey = @"kMDQueryUpdateRemovedItems";
NSString *const NSMetadataQueryUpdateChangedItemsKey = @"kMDQueryUpdateChangedItems";
NSString *const NSMetadataQueryUpdateAddedItemsKey = @"kMDQueryUpdateAddedItems";
NSString *const NSMetadataQueryUbiquitousDocumentsScope = @"NSMetadataQueryUbiquitousDocumentsScope";
NSString *const NSMetadataQueryUbiquitousDataScope = @"NSMetadataQueryUbiquitousDataScope";
NSString *const NSMetadataQueryResultContentRelevanceAttribute = @"NSMetadataQueryResultContentRelevanceAttribute";
NSString *const NSMetadataQueryNetworkScope = @"kMDQueryScopeNetwork";
NSString *const NSMetadataQueryLocalComputerScope = @"kMDQueryScopeComputer";
NSString *const NSMetadataQueryGatheringProgressNotification = @"NSMetadataQueryGatheringProgressNotification";
NSString *const NSMetadataQueryDidUpdateNotification = @"NSMetadataQueryDidUpdateNotification";
NSString *const NSMetadataQueryDidStartGatheringNotification = @"NSMetadataQueryDidStartGatheringNotification";
NSString *const NSMetadataQueryDidFinishGatheringNotification = @"NSMetadataQueryDidFinishGatheringNotification";
NSString *const NSMetadataQueryAccessibleUbiquitousExternalDocumentsScope = @"NSMetadataQueryAccessibleUbiquitousExternalDocumentsScope";
NSString *const NSMetadataItemURLKey = @"kMDItemURL";
NSString *const NSMetadataItemPathKey = @"kMDItemPath";
NSString *const NSMetadataItemIsUbiquitousKey = @"NSMetadataItemIsUbiquitousKey";
NSString *const NSMetadataItemFSSizeKey = @"kMDItemFSSize";
NSString *const NSMetadataItemFSNameKey = @"kMDItemFSName";
NSString *const NSMetadataItemFSCreationDateKey = @"kMDItemFSCreationDate";
NSString *const NSMetadataItemFSContentChangeDateKey = @"kMDItemFSContentChangeDate";
NSString *const NSMetadataItemDisplayNameKey = @"kMDItemDisplayName";
NSString *const NSMetadataItemContentTypeTreeKey = @"kMDItemContentTypeTree";
NSString *const NSMetadataItemContentTypeKey = @"kMDItemContentType";
NSString *const NSMaximumKeyValueOperator = @"max";
NSString *const NSMachErrorDomain = @"NSMachErrorDomain";
NSString *const NSLocalizedFailureErrorKey = @"NSLocalizedFailure";
NSString *const NSItemProviderPreferredImageSizeKey = @"NSItemProviderPreferredImageSize";
NSString *const NSItemProviderErrorDomain = @"NSItemProviderErrorDomain";
NSString *const NSInvalidSendPortException = @"NSInvalidSendPortException";
NSString *const NSInvalidReceivePortException = @"NSInvalidReceivePortException";
NSString *const NSInvalidArchiveOperationException = @"NSInvalidArchiveOperationException";
NSString *const NSInflectionConceptsKey = @"NSContextInflectionConcepts";
NSString *const NSHelpAnchorErrorKey = @"NSHelpAnchor";
NSString *const NSFileSystemNodes = @"NSFileSystemNodes";
NSString *const NSFileSystemFreeNodes = @"NSFileSystemFreeNodes";
NSString *const NSFileSystemFileNumber = @"NSFileSystemFileNumber";
NSString *const NSFileProtectionNone = @"NSFileProtectionNone";
NSString *const NSFileProtectionKey = @"NSFileProtectionKey";
NSString *const NSFileProtectionCompleteWhenUserInactive = @"NSFileProtectionCompleteWhenUserInactive";
NSString *const NSFileProtectionCompleteUntilFirstUserAuthentication = @"NSFileProtectionCompleteUntilFirstUserAuthentication";
NSString *const NSFileProtectionCompleteUnlessOpen = @"NSFileProtectionCompleteUnlessOpen";
NSString *const NSFileProtectionComplete = @"NSFileProtectionComplete";
NSString *const NSFilePathErrorKey = @"NSFilePath";
NSString *const NSFileOwnerAccountID = @"NSFileOwnerAccountID";
NSString *const NSFileManagerUnmountDissentingProcessIdentifierErrorKey = @"NSFileManagerUnmountDissentingProcessIdentifierErrorKey";
NSString *const NSFileImmutable = @"NSFileImmutable";
NSString *const NSFileGroupOwnerAccountID = @"NSFileGroupOwnerAccountID";
NSString *const NSFileBusy = @"NSFileBusy";
NSString *const NSFileAppendOnly = @"NSFileAppendOnly";
NSString *const NSExtensionJavaScriptPreprocessingResultsKey = @"NSExtensionJavaScriptPreprocessingResultsKey";
NSString *const NSExtensionJavaScriptFinalizeArgumentKey = @"NSExtensionJavaScriptFinalizeArgumentKey";
NSString *const NSExtensionItemsAndErrorsKey = @"NSExtensionItemsAndErrorsKey";
NSString *const NSExtensionItemAttributedTitleKey = @"NSExtensionItemAttributedTitleKey";
NSString *const NSExtensionItemAttributedContentTextKey = @"NSExtensionItemAttributedContentTextKey";
NSString *const NSExtensionItemAttachmentsKey = @"NSExtensionItemAttachmentsKey";
NSString *const NSExtensionHostWillResignActiveNotification = @"NSExtensionHostWillResignActiveNotification";
NSString *const NSExtensionHostWillEnterForegroundNotification = @"NSExtensionHostWillEnterForegroundNotification";
NSString *const NSExtensionHostDidEnterBackgroundNotification = @"NSExtensionHostDidEnterBackgroundNotification";
NSString *const NSExtensionHostDidBecomeActiveNotification = @"NSExtensionHostDidBecomeActiveNotification";
NSString *const NSDistinctUnionOfSetsKeyValueOperator = @"distinctUnionOfSets";
NSString *const NSDistinctUnionOfObjectsKeyValueOperator = @"distinctUnionOfObjects";
NSString *const NSDistinctUnionOfArraysKeyValueOperator = @"distinctUnionOfArrays";
NSString *const NSDestinationInvalidException = @"NSDestinationInvalidException";
NSString *const NSCountKeyValueOperator = @"count";
NSString *const NSBundleResourceRequestLowDiskSpaceNotification = @"NSBundleResourceRequestLowDiskSpaceNotification";
const double NSBundleResourceRequestLoadingPriorityUrgent = 1.7976931348623157e+308;
NSString *const NSAverageKeyValueOperator = @"avg";
NSString *const NSAssertionHandlerKey = @"NSAssertionHandler";
NSString *const NSAppleScriptErrorRange = @"NSAppleScriptErrorRange";
NSString *const NSAppleScriptErrorNumber = @"NSAppleScriptErrorNumber";
NSString *const NSAppleScriptErrorMessage = @"NSAppleScriptErrorMessage";
NSString *const NSAppleScriptErrorBriefMessage = @"NSAppleScriptErrorBriefMessage";
NSString *const NSAppleScriptErrorAppName = @"NSAppleScriptErrorAppName";
NSString *const NSAppleEventManagerWillProcessFirstEventNotification = @"NSAppleEventManagerWillProcessFirstEvent";
