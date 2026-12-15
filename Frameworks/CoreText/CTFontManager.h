/* SPDX-License-Identifier: MPL-2.0 */
#ifndef CORETEXT_CTFONTMANAGER_H
#define CORETEXT_CTFONTMANAGER_H

#import <CoreText/CoreTextExport.h>
#import <CoreText/CTFontDescriptor.h>
#import <CoreFoundation/CFArray.h>
#import <CoreFoundation/CFError.h>
#import <CoreFoundation/CFRunLoop.h>
#import <CoreFoundation/CFURL.h>
#include <stdbool.h>

typedef CF_ENUM(uint32_t, CTFontManagerScope) {
    kCTFontManagerScopeNone = 0,
    kCTFontManagerScopeProcess = 1,
    kCTFontManagerScopePersistent = 2,
    kCTFontManagerScopeSession = 3,
    kCTFontManagerScopeUser = 2,
};

typedef CF_ENUM(CFIndex, CTFontManagerError) {
    kCTFontManagerErrorFileNotFound = 101,
    kCTFontManagerErrorInsufficientPermissions = 102,
    kCTFontManagerErrorUnrecognizedFormat = 103,
    kCTFontManagerErrorInvalidFontData = 104,
    kCTFontManagerErrorAlreadyRegistered = 105,
    kCTFontManagerErrorExceededResourceLimit = 106,
    kCTFontManagerErrorAssetNotFound = 107,
    kCTFontManagerErrorNotRegistered = 201,
    kCTFontManagerErrorInUse = 202,
    kCTFontManagerErrorSystemRequired = 203,
    kCTFontManagerErrorRegistrationFailed = 301,
    kCTFontManagerErrorMissingEntitlement = 302,
    kCTFontManagerErrorInsufficientInfo = 303,
    kCTFontManagerErrorCancelledByUser = 304,
    kCTFontManagerErrorDuplicatedName = 305,
    kCTFontManagerErrorInvalidFilePath = 306,
    kCTFontManagerErrorUnsupportedScope = 307,
};

typedef CF_ENUM(uint32_t, CTFontManagerAutoActivationSetting) {
    kCTFontManagerAutoActivationDefault = 0,
    kCTFontManagerAutoActivationDisabled = 1,
    kCTFontManagerAutoActivationEnabled = 2,
    kCTFontManagerAutoActivationPromptUser = 3,
};

CORETEXT_EXPORT const CFStringRef kCTFontManagerBundleIdentifier;
CORETEXT_EXPORT const CFStringRef kCTFontManagerErrorDomain;
CORETEXT_EXPORT const CFStringRef kCTFontManagerErrorFontURLsKey;
CORETEXT_EXPORT const CFStringRef kCTFontManagerRegisteredFontsChangedNotification;

CORETEXT_EXPORT
CFArrayRef CTFontManagerCopyAvailablePostScriptNames(void);

CORETEXT_EXPORT
CFArrayRef CTFontManagerCopyAvailableFontFamilyNames(void);

CORETEXT_EXPORT
CFArrayRef CTFontManagerCopyAvailableFontURLs(void);

CORETEXT_EXPORT
CFComparisonResult CTFontManagerCompareFontFamilyNames(CFStringRef family1, CFStringRef family2, void *context);

CORETEXT_EXPORT
CFArrayRef CTFontManagerCreateFontDescriptorsFromURL(CFURLRef url);

CORETEXT_EXPORT
CTFontDescriptorRef CTFontManagerCreateFontDescriptorFromData(CFDataRef data);

CORETEXT_EXPORT
CFArrayRef CTFontManagerCreateFontDescriptorsFromData(CFDataRef data);

CORETEXT_EXPORT
bool CTFontManagerRegisterFontsForURL(CFURLRef fontURL, CTFontManagerScope scope, CFErrorRef *error);

CORETEXT_EXPORT
bool CTFontManagerUnregisterFontsForURL(CFURLRef fontURL, CTFontManagerScope scope, CFErrorRef *error);

CORETEXT_EXPORT
bool CTFontManagerRegisterFontsForURLs(CFArrayRef fontURLs, CTFontManagerScope scope, CFArrayRef *errors);

CORETEXT_EXPORT
bool CTFontManagerUnregisterFontsForURLs(CFArrayRef fontURLs, CTFontManagerScope scope, CFArrayRef *errors);

#if defined(__BLOCKS__)
CORETEXT_EXPORT
void CTFontManagerRegisterFontURLs(CFArrayRef fontURLs, CTFontManagerScope scope, bool enabled, bool (^registrationHandler)(CFArrayRef errors, bool done));

CORETEXT_EXPORT
void CTFontManagerUnregisterFontURLs(CFArrayRef fontURLs, CTFontManagerScope scope, bool (^registrationHandler)(CFArrayRef errors, bool done));

CORETEXT_EXPORT
void CTFontManagerRegisterFontDescriptors(CFArrayRef fontDescriptors, CTFontManagerScope scope, bool enabled, bool (^registrationHandler)(CFArrayRef errors, bool done));

CORETEXT_EXPORT
void CTFontManagerUnregisterFontDescriptors(CFArrayRef fontDescriptors, CTFontManagerScope scope, bool (^registrationHandler)(CFArrayRef errors, bool done));
#endif

CORETEXT_EXPORT
bool CTFontManagerRegisterGraphicsFont(CGFontRef font, CFErrorRef *error);

CORETEXT_EXPORT
bool CTFontManagerUnregisterGraphicsFont(CGFontRef font, CFErrorRef *error);

CORETEXT_EXPORT
void CTFontManagerEnableFontDescriptors(CFArrayRef descriptors, bool enable);

CORETEXT_EXPORT
CTFontManagerScope CTFontManagerGetScopeForURL(CFURLRef fontURL);

CORETEXT_EXPORT
bool CTFontManagerIsSupportedFont(CFURLRef fontURL);

CORETEXT_EXPORT
void CTFontManagerSetAutoActivationSetting(CFStringRef bundleIdentifier, CTFontManagerAutoActivationSetting setting);

CORETEXT_EXPORT
CTFontManagerAutoActivationSetting CTFontManagerGetAutoActivationSetting(CFStringRef bundleIdentifier);

CORETEXT_EXPORT const CFStringRef kCTFontManagerAvailableFontURLsAddedKey;
CORETEXT_EXPORT const CFStringRef kCTFontManagerAvailableFontURLsRemovedKey;
CORETEXT_EXPORT const CFStringRef kCTFontManagerErrorFontAssetNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontManagerErrorFontDescriptorsKey;

CORETEXT_EXPORT void CTFontManagerEnableSystemVisibleFonts(bool enable);
CORETEXT_EXPORT bool CTFontManagerSystemVisibleFontsEnabled(void);

#endif
