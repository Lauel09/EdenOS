/* SPDX-License-Identifier: MPL-2.0 */
/* F65 differential probe: CFURLCopyResourcePropertiesForKeys with a NULL keys
 * array must return the standard property dictionary, as macOS 26 does.
 * Run on the macOS host and in the guest; outputs must match line for line.
 * Environment-dependent values (paths, inode data, dates) print as a class. */
#include <CoreFoundation/CoreFoundation.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>

static void printValue(const char *name, CFTypeRef v, int exactString) {
    if (!v) { printf("k %s absent\n", name); return; }
    CFTypeID t = CFGetTypeID(v);
    if (t == CFStringGetTypeID()) {
        char buf[512] = "";
        if (!exactString) { printf("k %s string\n", name); return; }
        CFStringGetCString((CFStringRef)v, buf, sizeof buf, kCFStringEncodingUTF8);
        printf("k %s string %s\n", name, buf);
    } else if (t == CFBooleanGetTypeID()) {
        printf("k %s bool %d\n", name, CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0);
    } else if (t == CFNumberGetTypeID()) {
        long long n = 0;
        CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &n);
        printf("k %s number %lld\n", name, n);
    } else if (t == CFDateGetTypeID()) {
        printf("k %s date\n", name);
    } else if (t == CFDataGetTypeID()) {
        printf("k %s data\n", name);
    } else if (t == CFURLGetTypeID()) {
        printf("k %s url\n", name);
    } else {
        printf("k %s other\n", name);
    }
}

int main(void) {
    char dir[256], path[512];
    snprintf(dir, sizeof dir, "/tmp/f65urlprops.%d", (int)getpid());
    mkdir(dir, 0755);
    snprintf(path, sizeof path, "%s/file.dat", dir);
    int fd = open(path, O_CREAT | O_WRONLY | O_TRUNC, 0644);
    if (fd >= 0) { write(fd, "12345", 5); close(fd); }

const struct { CFStringRef key; const char *name; } keys[] = {
    { kCFURLNameKey, "name" },
    { kCFURLLocalizedNameKey, "localizedName" },
    { kCFURLIsRegularFileKey, "isRegularFile" },
    { kCFURLIsDirectoryKey, "isDirectory" },
    { kCFURLIsSymbolicLinkKey, "isSymbolicLink" },
    { kCFURLIsVolumeKey, "isVolume" },
    { kCFURLIsPackageKey, "isPackage" },
    { kCFURLIsHiddenKey, "isHidden" },
    { kCFURLHasHiddenExtensionKey, "hasHiddenExtension" },
    { kCFURLIsExecutableKey, "isExecutable" },
    { kCFURLIsReadableKey, "isReadable" },
    { kCFURLIsWritableKey, "isWritable" },
    { kCFURLFileSizeKey, "fileSize" },
    { kCFURLTotalFileSizeKey, "totalFileSize" },
    { kCFURLFileAllocatedSizeKey, "fileAllocatedSize" },
    { kCFURLPreferredIOBlockSizeKey, "preferredIOBlockSize" },
    { kCFURLLinkCountKey, "linkCount" },
    { kCFURLTypeIdentifierKey, "typeIdentifier" },
    { kCFURLCreationDateKey, "creationDate" },
    { kCFURLContentModificationDateKey, "contentModificationDate" },
    { kCFURLContentAccessDateKey, "contentAccessDate" },
    { kCFURLAttributeModificationDateKey, "attributeModificationDate" },
    { kCFURLParentDirectoryURLKey, "parentDirectoryURL" },
    { kCFURLVolumeURLKey, "volumeURL" },
    { kCFURLIsSystemImmutableKey, "isSystemImmutable" },
    { kCFURLIsUserImmutableKey, "isUserImmutable" },
    { kCFURLIsExcludedFromBackupKey, "isExcludedFromBackup" },
    { kCFURLFileResourceIdentifierKey, "fileResourceIdentifier" },
    { kCFURLGenerationIdentifierKey, "generationIdentifier" },
    { kCFURLAddedToDirectoryDateKey, "addedToDirectoryDate" },
    { kCFURLLabelNumberKey, "labelNumber" },
};

    CFURLRef url = CFURLCreateFromFileSystemRepresentation(NULL, (const UInt8 *)path, strlen(path), false);
    CFErrorRef err = NULL;
    CFDictionaryRef props = CFURLCopyResourcePropertiesForKeys(url, NULL, &err);
    printf("props.nonnull = %d\n", props != NULL);
    printf("props.err = %d\n", err != NULL);
    if (props) {
        for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++)
            printValue(keys[i].name, CFDictionaryGetValue(props, keys[i].key),
                       keys[i].key == kCFURLNameKey || keys[i].key == kCFURLLocalizedNameKey);
        CFRelease(props);
    }
    if (err) { printf("props.errcode = %d\n", (int)CFErrorGetCode(err)); CFRelease(err); }

    CFArrayRef one = CFArrayCreate(NULL, (const void **)&keys[0].key, 1, &kCFTypeArrayCallBacks);
    err = NULL;
    props = CFURLCopyResourcePropertiesForKeys(url, one, &err);
    printf("one.nonnull = %d\n", props != NULL);
    if (props) {
        printValue("name", CFDictionaryGetValue(props, kCFURLNameKey), 1);
        CFRelease(props);
    }
    if (err) { printf("one.errcode = %d\n", (int)CFErrorGetCode(err)); CFRelease(err); }
    CFRelease(one);
    CFRelease(url);

    CFURLRef missing = CFURLCreateWithFileSystemPath(NULL, CFSTR("/no/such/file/f65"), kCFURLPOSIXPathStyle, false);
    err = NULL;
    props = CFURLCopyResourcePropertiesForKeys(missing, NULL, &err);
    printf("missing.nonnull = %d\n", props != NULL);
    if (props) CFRelease(props);
    printf("missing.err = %d\n", err ? (int)CFErrorGetCode(err) : 0);
    if (err) CFRelease(err);
    CFRelease(missing);

    CFURLRef http = CFURLCreateWithString(NULL, CFSTR("http://example.com/x"), NULL);
    err = NULL;
    props = CFURLCopyResourcePropertiesForKeys(http, NULL, &err);
    printf("http.nonnull = %d\n", props != NULL);
    printf("http.count = %d\n", props ? (int)CFDictionaryGetCount(props) : -1);
    printf("http.err = %d\n", err != NULL);
    if (props) CFRelease(props);
    if (err) CFRelease(err);
    CFRelease(http);

    unlink(path);
    rmdir(dir);
    return 0;
}
