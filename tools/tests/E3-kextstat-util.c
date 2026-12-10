/* E3 kextstat build glue: the three kext_tools_util.c functions that Apple's
 * kextstat_main.c calls.  Reused verbatim in behaviour from Apple's published
 * kext_tools (kext_tools_util.c: createUTF8CStringForCFString ~line 57,
 * createCFMutableArray ~line 88, tool_log ~line 2019, APSL).  Only the
 * os_log_with_args() side of tool_log is omitted: the ravynOS SDK's os/log.h
 * is unusable under the cross sysroot and kextstat's console output is the
 * vfprintf() part.  No Apple source is edited; this file is not installed in
 * the guest as a library, only linked into the E3 kextstat test binary.
 */
#include "kext_tools_util.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

char * createUTF8CStringForCFString(CFStringRef aString)
{
    char     * result = NULL;
    CFIndex    bufferLength = 0;

    if (!aString) {
        goto finish;
    }
    bufferLength = sizeof('\0') +
        CFStringGetMaximumSizeForEncoding(CFStringGetLength(aString),
        kCFStringEncodingUTF8);
    result = (char *)malloc(bufferLength * sizeof(char));
    if (!result) {
        goto finish;
    }
    if (!CFStringGetCString(aString, result, bufferLength,
        kCFStringEncodingUTF8)) {
        SAFE_FREE_NULL(result);
    }

finish:
    return result;
}

Boolean createCFMutableArray(CFMutableArrayRef * array,
    const CFArrayCallBacks * callbacks)
{
    Boolean result = true;

    *array = CFArrayCreateMutable(kCFAllocatorDefault, 0, callbacks);
    if (!*array) {
        result = false;
    }
    return result;
}

void tool_log(OSKextRef aKext __unused, OSKextLogSpec msgLogSpec __unused,
    const char * format, ...)
{
    va_list ap;

    va_start(ap, format);
    vfprintf(stderr, format, ap);
    va_end(ap);
    fprintf(stderr, "\n");
    fflush(stderr);
}
