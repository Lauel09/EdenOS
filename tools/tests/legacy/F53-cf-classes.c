/* SPDX-License-Identifier: MPL-2.0 */
/* F53 differential probe: every ObjC class the host CoreFoundation exports
 * must resolve from our CoreFoundation, be the same object the ObjC runtime
 * returns, keep its superclass, and respond to the host's selector surface.
 * Usage: F53-cf-classes <class-list>; the host golden is F53-cf-classes.host.txt. */
#include <dlfcn.h>
#include <objc/runtime.h>
#include <stdio.h>
#include <string.h>

#define CF_PATH "/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation"

static const char *surface[] = {
    "__NSFastEnumerationEnumerator|-|dealloc",
    "__NSFastEnumerationEnumerator|-|initWithObject:",
    "__NSFastEnumerationEnumerator|-|nextObject",
    "__NSFastEnumerationEnumerator|+|allocWithZone:",
    "NSBlockInvocation|-|invoke",
    "NSBlockInvocation|-|invokeSuper",
    "NSBlockInvocation|-|invokeUsingIMP:",
    "NSBlockInvocation|-|selector",
    "NSBlockInvocation|-|setSelector:",
    "NSConstantData|-|_copyWillRetain",
    "NSConstantData|-|_isCompact",
    "NSConstantData|-|_isDeallocating",
    "NSConstantData|-|_providesConcreteBacking",
    "NSConstantData|-|_tryRetain",
    "NSConstantData|-|autorelease",
    "NSConstantData|-|bytes",
    "NSConstantData|-|copy",
    "NSConstantData|-|copyWithZone:",
    "NSConstantData|-|dealloc",
    "NSConstantData|-|init",
    "NSConstantData|-|initWithBytes:length:",
    "NSConstantData|-|initWithBytes:length:copy:deallocator:",
    "NSConstantData|-|initWithBytesNoCopy:length:",
    "NSConstantData|-|initWithBytesNoCopy:length:freeWhenDone:",
    "NSConstantData|-|initWithData:",
    "NSConstantData|-|length",
    "NSConstantData|-|release",
    "NSConstantData|-|retain",
    "NSConstantData|-|retainCount",
    "NSConstantData|+|allocWithZone:",
    "NSConstantData|+|automaticallyNotifiesObserversForKey:",
    "NSConstantData|+|new",
    "NSConstantDate|-|_isDeallocating",
    "NSConstantDate|-|_tryRetain",
    "NSConstantDate|-|autorelease",
    "NSConstantDate|-|copy",
    "NSConstantDate|-|copyWithZone:",
    "NSConstantDate|-|dealloc",
    "NSConstantDate|-|init",
    "NSConstantDate|-|release",
    "NSConstantDate|-|retain",
    "NSConstantDate|-|retainCount",
    "NSConstantDate|-|timeIntervalSinceReferenceDate",
    "NSConstantDate|+|allocWithZone:",
    "NSConstantDate|+|automaticallyNotifiesObserversForKey:",
    "NSConstantDate|+|new",
    "NSFileSecurity|-|__sfl_acls",
    "NSFileSecurity|-|__sfl_ownerID",
    "NSFileSecurity|-|_cfTypeID",
    "NSFileSecurity|-|copyWithZone:",
    "NSFileSecurity|-|encodeWithCoder:",
    "NSFileSecurity|-|initWithCoder:",
    "NSFileSecurity|+|allocWithZone:",
    "NSFileSecurity|+|supportsSecureCoding",
    "NSIndirectTaggedPointerString|-|UTF8String",
    "NSIndirectTaggedPointerString|-|_fastCStringContents:",
    "NSIndirectTaggedPointerString|-|_fastCharacterContents",
    "NSIndirectTaggedPointerString|-|_getCString:maxLength:encoding:",
    "NSIndirectTaggedPointerString|-|autorelease",
    "NSIndirectTaggedPointerString|-|cStringUsingEncoding:",
    "NSIndirectTaggedPointerString|-|characterAtIndex:",
    "NSIndirectTaggedPointerString|-|compare:options:range:locale:",
    "NSIndirectTaggedPointerString|-|copy",
    "NSIndirectTaggedPointerString|-|copyWithZone:",
    "NSIndirectTaggedPointerString|-|fastestEncoding",
    "NSIndirectTaggedPointerString|-|getBytes:maxLength:usedLength:encoding:options:range:remainingRange:",
    "NSIndirectTaggedPointerString|-|getCharacters:range:",
    "NSIndirectTaggedPointerString|-|hash",
    "NSIndirectTaggedPointerString|-|isEqual:",
    "NSIndirectTaggedPointerString|-|isEqualToString:",
    "NSIndirectTaggedPointerString|-|isNSString__",
    "NSIndirectTaggedPointerString|-|length",
    "NSIndirectTaggedPointerString|-|release",
    "NSIndirectTaggedPointerString|-|retain",
    "NSIndirectTaggedPointerString|-|retainCount",
    "NSIndirectTaggedPointerString|-|smallestEncoding",
    "NSIndirectTaggedPointerString|-|substringWithRange:",
    "NSIndirectTaggedPointerString|+|allocWithZone:",
    "NSIndirectTaggedPointerString|+|automaticallyNotifiesObserversForKey:",
    "NSIndirectTaggedPointerString|+|newIndirectTaggedNSStringWithConstantNullTerminatedASCIIBytes_:length_:",
    "NSMachPort|-|_cfTypeID",
    "NSMachPort|-|_decreaseRetainCountAndMaybeDeallocWithLock:andPerformWhenZero:",
    "NSMachPort|-|_delegate",
    "NSMachPort|-|_flags",
    "NSMachPort|-|_increaseRetainCountWithLock:",
    "NSMachPort|-|_isDeallocating",
    "NSMachPort|-|_machPort",
    "NSMachPort|-|_retainCount",
    "NSMachPort|-|_setDelegate:",
    "NSMachPort|-|_setFlags:",
    "NSMachPort|-|_setMachPort:",
    "NSMachPort|-|_tryRetain",
    "NSMachPort|-|addConnection:toRunLoop:forMode:",
    "NSMachPort|-|delegate",
    "NSMachPort|-|handlePortMessage:",
    "NSMachPort|-|hash",
    "NSMachPort|-|init",
    "NSMachPort|-|initWithMachPort:",
    "NSMachPort|-|initWithMachPort:options:",
    "NSMachPort|-|invalidate",
    "NSMachPort|-|isEqual:",
    "NSMachPort|-|isKindOfClass:",
    "NSMachPort|-|isMemberOfClass:",
    "NSMachPort|-|isValid",
    "NSMachPort|-|machPort",
    "NSMachPort|-|machPort",
    "NSMachPort|-|release",
    "NSMachPort|-|removeFromRunLoop:forMode:",
    "NSMachPort|-|retain",
    "NSMachPort|-|retainCount",
    "NSMachPort|-|scheduleInRunLoop:forMode:",
    "NSMachPort|-|sendBeforeDate:components:from:reserved:",
    "NSMachPort|-|sendBeforeDate:msgid:components:from:reserved:",
    "NSMachPort|-|sendBeforeTime:streamData:components:from:msgid:",
    "NSMachPort|-|setDelegate:",
    "NSMachPort|+|_fixNSMachPortLeak",
    "NSMachPort|+|parseMachMessage:localPort:remotePort:msgid:components:",
    "NSMachPort|+|port",
    "NSMachPort|+|portWithMachPort:",
    "NSMachPort|+|portWithMachPort:options:",
    "NSMachPort|+|resetAllPorts",
    "NSMachPort|+|sendBeforeTime:streamData:components:to:from:msgid:reserved:",
    "NSSharedKeySet|-|M",
    "NSSharedKeySet|-|allKeys",
    "NSSharedKeySet|-|copyWithZone:",
    "NSSharedKeySet|-|count",
    "NSSharedKeySet|-|countByEnumeratingWithState:objects:count:",
    "NSSharedKeySet|-|dealloc",
    "NSSharedKeySet|-|debugDescription",
    "NSSharedKeySet|-|encodeWithCoder:",
    "NSSharedKeySet|-|factor",
    "NSSharedKeySet|-|g",
    "NSSharedKeySet|-|hash",
    "NSSharedKeySet|-|indexForKey:",
    "NSSharedKeySet|-|init",
    "NSSharedKeySet|-|initWithCoder:",
    "NSSharedKeySet|-|initWithKeys:count:",
    "NSSharedKeySet|-|isEmpty",
    "NSSharedKeySet|-|isEqual:",
    "NSSharedKeySet|-|keyAtIndex:",
    "NSSharedKeySet|-|keySetCount",
    "NSSharedKeySet|-|keys",
    "NSSharedKeySet|-|maximumIndex",
    "NSSharedKeySet|-|numKey",
    "NSSharedKeySet|-|rankTable",
    "NSSharedKeySet|-|seeds",
    "NSSharedKeySet|-|select",
    "NSSharedKeySet|-|setFactor:",
    "NSSharedKeySet|-|setG:",
    "NSSharedKeySet|-|setKeys:",
    "NSSharedKeySet|-|setM:",
    "NSSharedKeySet|-|setNumKey:",
    "NSSharedKeySet|-|setRankTable:",
    "NSSharedKeySet|-|setSeeds:",
    "NSSharedKeySet|-|setSelect:",
    "NSSharedKeySet|-|setSubSharedKeySet:",
    "NSSharedKeySet|-|subSharedKeySet",
    "NSSharedKeySet|+|keySetWithKeys:",
    "NSSharedKeySet|+|supportsSecureCoding",
    "NSTaggedPointerString|-|UTF8String",
    "NSTaggedPointerString|-|_fastCStringContents:",
    "NSTaggedPointerString|-|_fastCharacterContents",
    "NSTaggedPointerString|-|_getCString:maxLength:encoding:",
    "NSTaggedPointerString|-|_isCString",
    "NSTaggedPointerString|-|autorelease",
    "NSTaggedPointerString|-|cStringUsingEncoding:",
    "NSTaggedPointerString|-|characterAtIndex:",
    "NSTaggedPointerString|-|compare:options:range:locale:",
    "NSTaggedPointerString|-|copyWithZone:",
    "NSTaggedPointerString|-|fastestEncoding",
    "NSTaggedPointerString|-|getBytes:maxLength:usedLength:encoding:options:range:remainingRange:",
    "NSTaggedPointerString|-|getCharacters:range:",
    "NSTaggedPointerString|-|hash",
    "NSTaggedPointerString|-|isEqual:",
    "NSTaggedPointerString|-|isEqualToString:",
    "NSTaggedPointerString|-|isNSString__",
    "NSTaggedPointerString|-|length",
    "NSTaggedPointerString|-|lowercaseStringWithLocale:",
    "NSTaggedPointerString|-|release",
    "NSTaggedPointerString|-|retain",
    "NSTaggedPointerString|-|retainCount",
    "NSTaggedPointerString|-|smallestEncoding",
    "NSTaggedPointerString|-|substringWithRange:",
    "NSTaggedPointerString|-|uppercaseStringWithLocale:",
    "NSTaggedPointerString|+|_setAsTaggedStringClass",
    "NSTaggedPointerString|+|allocWithZone:",
    "NSTaggedPointerString|+|automaticallyNotifiesObserversForKey:",
    NULL
};

int main(int argc, char **argv) {
    if (argc != 2) { printf("usage: %s <class-list>\n", argv[0]); return 2; }
    FILE *f = fopen(argv[1], "r");
    if (!f) { printf("LIST-FAIL %s\n", argv[1]); return 2; }
    void *cf = dlopen(CF_PATH, RTLD_LAZY | RTLD_NOLOAD);
    if (!cf) cf = dlopen(CF_PATH, RTLD_LAZY);
    if (!cf) { printf("DLOPEN-FAIL %s\n", dlerror()); return 2; }
    char line[512];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\n")] = 0;
        if (!line[0] || line[0] == '#') continue;
        char sym[600], msym[600];
        snprintf(sym, sizeof sym, "OBJC_CLASS_$_%s", line);
        snprintf(msym, sizeof msym, "OBJC_METACLASS_$_%s", line);
        void *cs = dlsym(cf, sym), *ms = dlsym(cf, msym);
        Class c = objc_getClass(line);
        printf("%s class=%d meta=%d objc=%d", line, cs ? 1 : 0, ms ? 1 : 0, c ? 1 : 0);
        if (c) {
            Class sc = class_getSuperclass(c);
            printf(" csame=%d msame=%d super=%s",
                   cs && (void *)c == cs,
                   ms && object_getClass((id)c) == (Class)ms,
                   sc ? class_getName(sc) : "-");
        }
        printf("\n");
        if (!c) continue;
        Class mc = object_getClass((id)c);
        for (int i = 0; surface[i]; i++) {
            char entry[512];
            strlcpy(entry, surface[i], sizeof entry);
            char *bar1 = strchr(entry, '|');
            if (!bar1) continue;
            *bar1 = 0;
            if (strcmp(entry, line) != 0) continue;
            char kind = bar1[1];
            const char *sel = bar1 + 3;
            SEL s = sel_registerName(sel);
            int ok = (kind == '-') ? class_respondsToSelector(c, s)
                                   : class_respondsToSelector(mc, s);
            printf("  %c %s=%d\n", kind, sel, ok);
        }
    }
    fclose(f);
    return 0;
}
