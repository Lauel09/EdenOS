/*
 * SPDX-License-Identifier: MPL-2.0
 * F58 differential probe: CFURLPriv.h property-key constants exported by CoreFoundation.
 * Host golden: F58-cf-urlconst.host.txt (two identical host runs).
 */
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <stdio.h>

static const char *names[] = {
    "_kCFURLApplicationCategoriesKey",
    "_kCFURLApplicationHighResolutionModeIsMagnifiedKey",
    "_kCFURLApplicationNapIsDisabledKey",
    "_kCFURLBundleIdentifierKey",
    "_kCFURLCanSetApplicationHighResolutionModeIsMagnifiedKey",
    "_kCFURLCanSetApplicationNapIsDisabledKey",
    "_kCFURLCanSetHiddenExtensionKey",
    "_kCFURLCloudDocsPlaceholderDictionaryKey",
    "_kCFURLCloudDocsPlaceholderLogicalNameKey",
    "_kCFURLCompleteMountURLKey",
    "_kCFURLCustomIconImageDataKey",
    "_kCFURLDiskImageBackingURLKey",
    "_kCFURLDistinctLocalizedNameKey",
    "_kCFURLEffectiveIconFlattenedReferenceDataKey",
    "_kCFURLEffectiveIconImageDataKey",
    "_kCFURLFileAllocatedSizeOfResourceForkKey",
    "_kCFURLFileIDKey",
    "_kCFURLFileSecurityKey",
    "_kCFURLFileSizeOfResourceForkKey",
    "_kCFURLFinderInfoKey",
    "_kCFURLGroupIDKey",
    "_kCFURLInodeNumberKey",
    "_kCFURLIsApplicationKey",
    "_kCFURLIsCompressedKey",
    "_kCFURLIsExecutableKey",
    "_kCFURLIsReadableKey",
    "_kCFURLIsWriteableKey",
    "_kCFURLLocalizedNameDictionaryKey",
    "_kCFURLLocalizedTypeDescriptionDictionaryKey",
    "_kCFURLNameExtensionKey",
    "_kCFURLOwnerIDKey",
    "_kCFURLParentDirectoryIDKey",
    "_kCFURLParentDirectoryIsVolumeRootKey",
    "_kCFURLPathKey",
    "_kCFURLResolvedFromBookmarkDataKey",
    "_kCFURLShortVersionStringKey",
    "_kCFURLStatModeKey",
    "_kCFURLTypeBindingKey",
    "_kCFURLUbiquitousItemDownloadRequestedKey",
    "_kCFURLUserCanExecuteKey",
    "_kCFURLUserCanReadKey",
    "_kCFURLUserCanWriteKey",
    "_kCFURLVersionKey",
    "_kCFURLVolumeCreationDateKey",
    "_kCFURLVolumeDontBrowseKey",
    "_kCFURLVolumeiDiskUserNameKey",
    "_kCFURLVolumeIDKey",
    "_kCFURLVolumeIOMediaIconBundleIdentifierKey",
    "_kCFURLVolumeIOMediaIconFamilyNameKey",
    "_kCFURLVolumeIsAutomountKey",
    "_kCFURLVolumeIsCDKey",
    "_kCFURLVolumeIsDeviceFileSystemKey",
    "_kCFURLVolumeIsDiskImageKey",
    "_kCFURLVolumeIsDVDKey",
    "_kCFURLVolumeIsEjectableKey",
    "_kCFURLVolumeIsExternalKey",
    "_kCFURLVolumeIsFileVaultKey",
    "_kCFURLVolumeIsHFSStandardKey",
    "_kCFURLVolumeIsiDiskKey",
    "_kCFURLVolumeIsInternalKey",
    "_kCFURLVolumeIsiPodKey",
    "_kCFURLVolumeIsLocaliDiskMirrorKey",
    "_kCFURLVolumeIsLocalKey",
    "_kCFURLVolumeIsQuarantinedKey",
    "_kCFURLVolumeIsReadOnlyKey",
    "_kCFURLVolumeIsRemovableKey",
    "_kCFURLVolumeMountPointStringKey",
    "_kCFURLVolumeOpenFolderURLKey",
    "_kCFURLVolumeQuarantinePropertiesKey",
    "_kCFURLVolumeRefNumKey",
    "_kCFURLVolumeUUIDStringKey",
    "_kCFURLWriterBundleIdentifierKey",
};

int main(void) {
    for (unsigned i = 0; i < sizeof(names)/sizeof(names[0]); i++) {
        CFStringRef s = *(const CFStringRef *)dlsym(RTLD_DEFAULT, names[i]);
        if (!s) { printf("%s NULL\n", names[i]); continue; }
        char b[256] = "";
        CFStringGetCString(s, b, sizeof b, kCFStringEncodingUTF8);
        printf("%s %s\n", names[i], b);
    }
    return 0;
}
