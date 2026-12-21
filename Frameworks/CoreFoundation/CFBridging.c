/*
 * Toll-free bridging glue
 * Copyright (C) 2026 Zoe Knox <zoe@pixin.net>
 * 
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#include "CFBridging.h"
#include "CFInternal.h"
#include <Foundation/NSCFTypeID.h>

#define DEBUG 0
#if DEBUG
#define TRACE(...) printf(__VA_ARGS__)
#else
#define TRACE(...) /**/
#endif

/* Apple: NSMakeRange is a Foundation export (SDK Foundation.tbd), not a
 * CoreFoundation export (SDK CoreFoundation.tbd).  CF needs it internally for
 * its ObjC toll-free bridging calls, but exporting a second copy from CF
 * steals the symbol from binaries that link only -framework Foundation.
 * Keep the definition but make it private to the CF dylib. */
__attribute__((visibility("hidden")))
NSRange NSMakeRange(NSUInteger location, NSUInteger length) {
   NSRange range = { location, length };
   return range;
}

CF_EXPORT int _CFRuntimeRegisterObjCClass(CFTypeID typeID, uintptr_t cls)
{
    if (typeID < 0 || typeID >= __CFRuntimeClassTableSize)
        return -1;
    TRACE("Registering ObjC class 0x%lx for type ID %d\n", cls, typeID);
    __CFRuntimeObjCClassTable[typeID] = cls;
    return 0;
}

extern CFTypeID CFDateGetTypeID(void);
extern CFTypeID CFURLGetTypeID(void);
extern CFTypeID CFLocaleGetTypeID(void);
extern CFTypeID CFCalendarGetTypeID(void);
extern CFTypeID CFTimeZoneGetTypeID(void);
extern CFTypeID CFErrorGetTypeID(void);
extern CFTypeID CFCharacterSetGetTypeID(void);
extern CFTypeID CFAttributedStringGetTypeID(void);
extern CFTypeID CFReadStreamGetTypeID(void);
extern CFTypeID CFWriteStreamGetTypeID(void);
extern CFTypeID CFRunLoopTimerGetTypeID(void);

CF_EXPORT void CFSetupFoundationBridging(void)
{
    extern Boolean __CFInitialized;
    TRACE("Setting up bridging\n");
    _CFRuntimeRegisterObjCClass(kNSCFTypeString, (uintptr_t)objc_lookUpClass("NSCFString"));
    /* CF may not be initialized yet (Foundation's libmain constructor can run
     * first), and registering a class then would shift the runtime class
     * table that __CFInitialize memsets.  The boolean mapping is also set when
     * the boolean type registers itself (CFNumber.c), so only refresh it here
     * once CF is initialized. */
    if (__CFInitialized) {
        _CFRuntimeRegisterObjCClass(CFBooleanGetTypeID(), (uintptr_t)objc_lookUpClass("NSNumber_BOOL"));
        _CFRuntimeSetInstanceTypeIDAndIsa((CFTypeRef)kCFBooleanTrue, CFBooleanGetTypeID());
        _CFRuntimeSetInstanceTypeIDAndIsa((CFTypeRef)kCFBooleanFalse, CFBooleanGetTypeID());
        /* Real ObjC faces for CF instances (Foundation/NSCFTypeClasses.m).
         * CF still treats these isas as CF instances (they are in the
         * table), so CF accessors keep reading the CF storage; ObjC
         * messages reach the class methods, which forward to CF. */
        _CFRuntimeRegisterObjCClass(CFArrayGetTypeID(), (uintptr_t)objc_lookUpClass("__NSCFArray"));
        _CFRuntimeRegisterObjCClass(CFDictionaryGetTypeID(), (uintptr_t)objc_lookUpClass("__NSCFDictionary"));
        _CFRuntimeRegisterObjCClass(CFSetGetTypeID(), (uintptr_t)objc_lookUpClass("__NSCFSet"));
        _CFRuntimeRegisterObjCClass(CFDataGetTypeID(), (uintptr_t)objc_lookUpClass("__NSCFData"));
        _CFRuntimeRegisterObjCClass(CFNumberGetTypeID(), (uintptr_t)objc_lookUpClass("__NSCFNumber"));
        _CFRuntimeRegisterObjCClass(CFUUIDGetTypeID(), (uintptr_t)objc_lookUpClass("__NSCFType"));
        /* Remaining 10 canonical Apple toll-free bridged pairs (P8-FND-1). */
        _CFRuntimeRegisterObjCClass(CFDateGetTypeID(), (uintptr_t)objc_lookUpClass("__NSCFDate"));
        _CFRuntimeRegisterObjCClass(CFURLGetTypeID(), (uintptr_t)objc_lookUpClass("__NSCFURL"));
        _CFRuntimeRegisterObjCClass(CFLocaleGetTypeID(), (uintptr_t)objc_lookUpClass("__NSCFLocale"));
        _CFRuntimeRegisterObjCClass(CFCalendarGetTypeID(), (uintptr_t)objc_lookUpClass("__NSCFCalendar"));
        _CFRuntimeRegisterObjCClass(CFTimeZoneGetTypeID(), (uintptr_t)objc_lookUpClass("__NSCFTimeZone"));
        _CFRuntimeRegisterObjCClass(CFErrorGetTypeID(), (uintptr_t)objc_lookUpClass("__NSCFError"));
        _CFRuntimeRegisterObjCClass(CFCharacterSetGetTypeID(), (uintptr_t)objc_lookUpClass("__NSCFCharacterSet"));
        _CFRuntimeRegisterObjCClass(CFAttributedStringGetTypeID(), (uintptr_t)objc_lookUpClass("__NSCFAttributedString"));
        _CFRuntimeRegisterObjCClass(CFReadStreamGetTypeID(), (uintptr_t)objc_lookUpClass("__NSCFInputStream"));
        _CFRuntimeRegisterObjCClass(CFWriteStreamGetTypeID(), (uintptr_t)objc_lookUpClass("__NSCFOutputStream"));
        _CFRuntimeRegisterObjCClass(CFRunLoopTimerGetTypeID(), (uintptr_t)objc_lookUpClass("__NSCFTimer"));
    }
}
