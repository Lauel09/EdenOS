/* SPDX-License-Identifier: MPL-2.0 */
/* F40 differential probe: CoreFoundation constant strings resolved from the
 * CoreFoundation image itself, so the same binary pins the host CF and the
 * EdenOS CF. Host golden: F40-cf-constants.host.txt. */
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <stdio.h>

#define CF_PATH "/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation"

static const char *names[] = {
    "kCFCalendarIdentifierBangla",
    "kCFCalendarIdentifierDangi",
    "kCFCalendarIdentifierGujarati",
    "kCFCalendarIdentifierKannada",
    "kCFCalendarIdentifierMalayalam",
    "kCFCalendarIdentifierMarathi",
    "kCFCalendarIdentifierOdia",
    "kCFCalendarIdentifierTamil",
    "kCFCalendarIdentifierTelugu",
    "kCFCalendarIdentifierVietnamese",
    "kCFCalendarIdentifierVikram",
    "kCFDateFormatterPatternCharacterKey",
    "kCFDateFormatterPatternLiteralKey",
    "kCFDateFormatterPatternRangeKey",
    "kCFDateFormatterPatternStringKey",
    "kCFErrorDomainCoreFoundation",
    "kCFLocaleMeasurementSystemMetric",
    "kCFLocaleMeasurementSystemPreferencesChangedNotification",
    "kCFLocaleMeasurementSystemUK",
    "kCFLocaleMeasurementSystemUS",
    "kCFLocaleTemperatureUnit",
    "kCFLocaleTemperatureUnitCelsius",
    "kCFLocaleTemperatureUnitFahrenheit",
    "kCFLocaleTemperatureUnitKey",
    "kCFLocaleTemperatureUnitPreferencesChangedNotification",
    "kCFManagedPreferencesMCXNotificationName",
    "kCFManagedPreferencesMCXObjectName",
    "kCFNotificationAnyName",
    "kCFNotificationAnyObject",
    "kCFNotificationAnyObserver",
    "kCFNumberFormatterMinGroupingDigitsKey",
    "kCFPasteboardFind",
    "kCFPasteboardGeneral",
    "kCFPasteboardSecurityScopeFlavor",
    "kCFPreferencesByteCountLimitReachedNotificationName",
    "kCFPreferencesDidChangeNotificationName",
    "kCFPreferencesDidChangeObject",
    "kCFPreferencesWebServicesProviderChangedNotificationName",
    "kCFPreferencesWebServicesProviderTypeImageSearch",
    "kCFPreferencesWebServicesProviderTypeMap",
    "kCFPreferencesWebServicesProviderTypeWebSearch",
    "kCFServiceControllerActivateKey",
    "kCFServiceControllerCFPreferencesAppIdentifier",
    "kCFServiceControllerErrorKey",
    "kCFServiceControllerMessageKey",
    "kCFServiceControllerPasteboardKey",
    "kCFServiceControllerProviderKey",
    "kCFServiceControllerResultKey",
    "kCFServiceControllerServicesChangedNotification",
    "kCFServiceControllerUserDataKey",
    "kCFStringAffixRuleType",
    "kCFStringDeviceSpecificRuleType",
    "kCFStringDirectRuleType",
    "kCFStringEntityFormattingRuleType",
    "kCFStringFormatClassInfoKey",
    "kCFStringFormatClassTypeKey",
    "kCFStringFormatContainsAttributedMarkupKey",
    "kCFStringFormatDefaultValueKey",
    "kCFStringFormatFamilyInfoKey",
    "kCFStringFormatIsMarkdownKey",
    "kCFStringFormatLocaleInfoKey",
    "kCFStringFormatLocaleKey",
    "kCFStringFormatLocalizationKey",
    "kCFStringFormatRuleInfoKey",
    "kCFStringFormatSpecTypeKey",
    "kCFStringFormatValueTypeKey",
    "kCFStringGenderRuleType",
    "kCFStringLocalizedFormatKey",
    "kCFStringPluralRuleType",
    "kCFStringVariableWidthRuleType",
    "kCFStringVerbatimRuleType",
    "kCFStringVocativeNameFormattingRuleType",
    "kCFThumbnail1024x1024SizeKey",
    "kCFURLFileProtectionComplete",
    "kCFURLFileProtectionCompleteUnlessOpen",
    "kCFURLFileProtectionCompleteUntilFirstUserAuthentication",
    "kCFURLFileProtectionCompleteWhenUserInactive",
    "kCFURLFileProtectionKey",
    "kCFURLFileProtectionNone",
    "kCFURLUbiquitousSharedItemPermissionsReadOnly",
    "kCFURLUbiquitousSharedItemPermissionsReadWrite",
    "kCFURLUbiquitousSharedItemReadOnlyPermissions",
    "kCFURLUbiquitousSharedItemReadWritePermissions",
    "kCFURLUbiquitousSharedItemRoleOwner",
    "kCFURLUbiquitousSharedItemRoleParticipant",
    "kCFUserNotificationEnsureVisibilityForProcessIDKey",
    "kCFUserNotificationHelpAnchorKey",
    "kCFUserNotificationHelpBookKey",
    "kCFUserNotificationHelpBundlePathKey",
    "kCFUserNotificationHelpBundleURLKey",
    "kCFWebServicesProviderChangedNotificationName",
    "kCFWebServicesProviderDefaultDisplayNameKey",
    "kCFWebServicesProviderIdentifierKey",
    "kCFWebServicesTypeImageSearch",
    "kCFWebServicesTypeMap",
    "kCFWebServicesTypeWebSearch",
};

int main(void) {
    unsigned long i;
    void *cf = dlopen(CF_PATH, RTLD_LAZY | RTLD_NOLOAD);
    if (!cf) cf = dlopen(CF_PATH, RTLD_LAZY);
    if (!cf) { printf("DLOPEN-FAIL %s\n", dlerror()); return 2; }
    for (i = 0; i < sizeof(names)/sizeof(names[0]); i++) {
        void *sym = dlsym(cf, names[i]);
        if (!sym) { printf("%s = ABSENT\n", names[i]); continue; }
        CFStringRef s = *(CFStringRef *)sym;
        if (!s) { printf("%s = NULL\n", names[i]); continue; }
        char buf[1024];
        buf[0] = 0;
        if (CFGetTypeID(s) == CFStringGetTypeID())
            CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8);
        printf("%s = %s\n", names[i], buf);
    }
    return 0;
}
