#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDTypes.h>
typedef struct __IOHIDService *IOHIDServiceRef;
#include "IOHIDServicePrivate.h"

CFStringRef IOHIDServiceCopyDescription(IOHIDServiceRef service)
{
    if (!service) {
        return CFStringCreateWithCString(kCFAllocatorDefault,
                                         "<IOHIDService NULL>",
                                         kCFStringEncodingUTF8);
    }
    return CFStringCreateWithFormat(kCFAllocatorDefault, NULL,
                                    CFSTR("<IOHIDService %p>"),
                                    service);
}

void _IOHIDServiceReleasePrivate(IOHIDServiceRef service __unused)
{
}
