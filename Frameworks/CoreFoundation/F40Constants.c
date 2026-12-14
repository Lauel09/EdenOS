/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * CFString constants that Apple's CoreFoundation exports but this tree did
 * not define yet. Values are host-probed (out/F40/const-host.txt; not guessed).
 */

#include <CoreFoundation/CFBase.h>
#include <CoreFoundation/CFString.h>

const CFStringRef kCFCalendarIdentifierBangla = CFSTR("bangla");
const CFStringRef kCFCalendarIdentifierDangi = CFSTR("dangi");
const CFStringRef kCFCalendarIdentifierGujarati = CFSTR("gujarati");
const CFStringRef kCFCalendarIdentifierKannada = CFSTR("kannada");
const CFStringRef kCFCalendarIdentifierMalayalam = CFSTR("malayalam");
const CFStringRef kCFCalendarIdentifierMarathi = CFSTR("marathi");
const CFStringRef kCFCalendarIdentifierOdia = CFSTR("odia");
const CFStringRef kCFCalendarIdentifierTamil = CFSTR("tamil");
const CFStringRef kCFCalendarIdentifierTelugu = CFSTR("telugu");
const CFStringRef kCFCalendarIdentifierVietnamese = CFSTR("vietnamese");
const CFStringRef kCFCalendarIdentifierVikram = CFSTR("vikram");
const CFStringRef kCFDateFormatterPatternCharacterKey = CFSTR("kCFDateFormatterPatternCharacterKey");
const CFStringRef kCFDateFormatterPatternLiteralKey = CFSTR("kCFDateFormatterPatternLiteralKey");
const CFStringRef kCFDateFormatterPatternRangeKey = CFSTR("kCFDateFormatterPatternRangeKey");
const CFStringRef kCFDateFormatterPatternStringKey = CFSTR("kCFDateFormatterPatternStringKey");
const CFStringRef kCFErrorDomainCoreFoundation = CFSTR("NSCoreFoundationErrorDomain");
const CFStringRef kCFLocaleMeasurementSystemMetric = CFSTR("Metric");
const CFStringRef kCFLocaleMeasurementSystemPreferencesChangedNotification = CFSTR("AppleMeasurementSystemPreferencesChangedNotification");
const CFStringRef kCFLocaleMeasurementSystemUK = CFSTR("U.K.");
const CFStringRef kCFLocaleMeasurementSystemUS = CFSTR("U.S.");
const CFStringRef kCFLocaleTemperatureUnit = CFSTR("kCFLocaleTemperatureUnitKey");
const CFStringRef kCFLocaleTemperatureUnitCelsius = CFSTR("Celsius");
const CFStringRef kCFLocaleTemperatureUnitFahrenheit = CFSTR("Fahrenheit");
const CFStringRef kCFLocaleTemperatureUnitKey = CFSTR("kCFLocaleTemperatureUnitKey");
const CFStringRef kCFLocaleTemperatureUnitPreferencesChangedNotification = CFSTR("AppleTemperatureUnitPreferencesChangedNotification");
const CFStringRef kCFManagedPreferencesMCXNotificationName = CFSTR("com.apple.MCX.preferencesChanged");
const CFStringRef kCFManagedPreferencesMCXObjectName = CFSTR("com.apple.MCX");
const CFStringRef kCFNotificationAnyName = CFSTR("kCFNotificationAnyName");
const CFStringRef kCFNotificationAnyObject = CFSTR("kCFNotificationAnyObject");
const CFStringRef kCFNotificationAnyObserver = CFSTR("kCFNotificationAnyObserver");
const CFStringRef kCFNumberFormatterMinGroupingDigitsKey = CFSTR("kCFNumberFormatterMinGroupingDigitsKey");
const CFStringRef kCFPasteboardFind = CFSTR("Apple CFPasteboard find");
const CFStringRef kCFPasteboardGeneral = CFSTR("Apple CFPasteboard general");
const CFStringRef kCFPasteboardSecurityScopeFlavor = CFSTR("com.apple.security.sandbox-extension-dict");
const CFStringRef kCFPreferencesByteCountLimitReachedNotificationName = CFSTR("com.apple.CFPreferences.byteCountLimitReached");
const CFStringRef kCFPreferencesDidChangeNotificationName = CFSTR("com.apple.CFPreferences._didChange");
const CFStringRef kCFPreferencesDidChangeObject = CFSTR("com.apple.CFPreferences");
const CFStringRef kCFPreferencesWebServicesProviderChangedNotificationName = CFSTR("com.apple.CFPreferences.WebServices._didChange");
const CFStringRef kCFPreferencesWebServicesProviderTypeImageSearch = CFSTR("NSWebServicesProviderImageSearch");
const CFStringRef kCFPreferencesWebServicesProviderTypeMap = CFSTR("NSWebServicesProviderMap");
const CFStringRef kCFPreferencesWebServicesProviderTypeWebSearch = CFSTR("NSWebServicesProviderWebSearch");
const CFStringRef kCFServiceControllerActivateKey = CFSTR("Activate");
const CFStringRef kCFServiceControllerCFPreferencesAppIdentifier = CFSTR("com.apple.ServicesMenu.Services");
const CFStringRef kCFServiceControllerErrorKey = CFSTR("Error");
const CFStringRef kCFServiceControllerMessageKey = CFSTR("Message");
const CFStringRef kCFServiceControllerPasteboardKey = CFSTR("Pasteboard");
const CFStringRef kCFServiceControllerProviderKey = CFSTR("Provider");
const CFStringRef kCFServiceControllerResultKey = CFSTR("Result");
const CFStringRef kCFServiceControllerServicesChangedNotification = CFSTR("NSServicesChangedNotification");
const CFStringRef kCFServiceControllerUserDataKey = CFSTR("UserData");
const CFStringRef kCFStringAffixRuleType = CFSTR("NSStringAffixRuleType");
const CFStringRef kCFStringDeviceSpecificRuleType = CFSTR("NSStringDeviceSpecificRuleType");
const CFStringRef kCFStringDirectRuleType = CFSTR("NSStringDirectRuleType");
const CFStringRef kCFStringEntityFormattingRuleType = CFSTR("NSStringEntityFormattingRuleType");
const CFStringRef kCFStringFormatClassInfoKey = CFSTR("NSStringFormatClassInfoKey");
const CFStringRef kCFStringFormatClassTypeKey = CFSTR("NSStringFormatClassTypeKey");
const CFStringRef kCFStringFormatContainsAttributedMarkupKey = CFSTR("NSStringContainsAttributedMarkup");
const CFStringRef kCFStringFormatDefaultValueKey = CFSTR("default");
const CFStringRef kCFStringFormatFamilyInfoKey = CFSTR("NSStringFormatFamilyInfoKey");
const CFStringRef kCFStringFormatIsMarkdownKey = CFSTR("NSStringFormatIsMarkdownKey");
const CFStringRef kCFStringFormatLocaleInfoKey = CFSTR("NSStringFormatLocaleInfoKey");
const CFStringRef kCFStringFormatLocaleKey = CFSTR("NSStringFormatLocaleKey");
const CFStringRef kCFStringFormatLocalizationKey = CFSTR("NSStringLocalizationKey");
const CFStringRef kCFStringFormatRuleInfoKey = CFSTR("NSStringFormatRuleInfoKey");
const CFStringRef kCFStringFormatSpecTypeKey = CFSTR("NSStringFormatSpecTypeKey");
const CFStringRef kCFStringFormatValueTypeKey = CFSTR("NSStringFormatValueTypeKey");
const CFStringRef kCFStringGenderRuleType = CFSTR("NSStringGenderRuleType");
const CFStringRef kCFStringLocalizedFormatKey = CFSTR("NSStringLocalizedFormatKey");
const CFStringRef kCFStringPluralRuleType = CFSTR("NSStringPluralRuleType");
const CFStringRef kCFStringVariableWidthRuleType = CFSTR("NSStringVariableWidthRuleType");
const CFStringRef kCFStringVerbatimRuleType = CFSTR("NSStringVerbatimRuleType");
const CFStringRef kCFStringVocativeNameFormattingRuleType = CFSTR("NSStringVocativeNameFormattingRuleType");
const CFStringRef kCFThumbnail1024x1024SizeKey = CFSTR("NSThumbnail1024x1024SizeKey");
const CFStringRef kCFURLFileProtectionComplete = CFSTR("NSURLFileProtectionComplete");
const CFStringRef kCFURLFileProtectionCompleteUnlessOpen = CFSTR("NSURLFileProtectionCompleteUnlessOpen");
const CFStringRef kCFURLFileProtectionCompleteUntilFirstUserAuthentication = CFSTR("NSURLFileProtectionCompleteUntilFirstUserAuthentication");
const CFStringRef kCFURLFileProtectionCompleteWhenUserInactive = CFSTR("NSURLFileProtectionCompleteWhenUserInactive");
const CFStringRef kCFURLFileProtectionKey = CFSTR("NSURLFileProtectionKey");
const CFStringRef kCFURLFileProtectionNone = CFSTR("NSURLFileProtectionNone");
const CFStringRef kCFURLUbiquitousSharedItemPermissionsReadOnly = CFSTR("NSURLUbiquitousSharedItemPermissionsReadOnly");
const CFStringRef kCFURLUbiquitousSharedItemPermissionsReadWrite = CFSTR("NSURLUbiquitousSharedItemPermissionsReadWrite");
const CFStringRef kCFURLUbiquitousSharedItemReadOnlyPermissions = CFSTR("NSURLUbiquitousSharedItemReadOnlyPermissions");
const CFStringRef kCFURLUbiquitousSharedItemReadWritePermissions = CFSTR("NSURLUbiquitousSharedItemReadWritePermissions");
const CFStringRef kCFURLUbiquitousSharedItemRoleOwner = CFSTR("NSURLUbiquitousSharedItemRoleOwner");
const CFStringRef kCFURLUbiquitousSharedItemRoleParticipant = CFSTR("NSURLUbiquitousSharedItemRoleParticipant");
const CFStringRef kCFUserNotificationEnsureVisibilityForProcessIDKey = CFSTR("EnsureVisibilityForProcessID");
const CFStringRef kCFUserNotificationHelpAnchorKey = CFSTR("HelpAnchor");
const CFStringRef kCFUserNotificationHelpBookKey = CFSTR("HelpBook");
const CFStringRef kCFUserNotificationHelpBundlePathKey = CFSTR("HelpBundlePath");
const CFStringRef kCFUserNotificationHelpBundleURLKey = CFSTR("HelpBundleURL");
const CFStringRef kCFWebServicesProviderChangedNotificationName = CFSTR("com.apple.CFPreferences.WebServices._didChange");
const CFStringRef kCFWebServicesProviderDefaultDisplayNameKey = CFSTR("NSDefaultDisplayName");
const CFStringRef kCFWebServicesProviderIdentifierKey = CFSTR("NSProviderIdentifier");
const CFStringRef kCFWebServicesTypeImageSearch = CFSTR("NSWebServicesProviderImageSearch");
const CFStringRef kCFWebServicesTypeMap = CFSTR("NSWebServicesProviderMap");
const CFStringRef kCFWebServicesTypeWebSearch = CFSTR("NSWebServicesProviderWebSearch");
