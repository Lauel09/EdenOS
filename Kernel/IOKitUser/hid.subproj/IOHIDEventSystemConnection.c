#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDTypes.h>
typedef struct __IOHIDEventSystemConnection *IOHIDEventSystemConnectionRef;
#include "IOHIDEventSystemConnectionPrivate.h"

CFStringRef IOHIDEventSystemConnectionCopyDescription(IOHIDEventSystemConnectionRef connection)
{
    if (!connection) {
        return CFStringCreateWithCString(kCFAllocatorDefault,
                                         "<IOHIDEventSystemConnection NULL>",
                                         kCFStringEncodingUTF8);
    }
    return CFStringCreateWithFormat(kCFAllocatorDefault, NULL,
                                    CFSTR("<IOHIDEventSystemConnection %p>"),
                                    connection);
}

void _IOHIDEventSystemConnectionReleasePrivate(IOHIDEventSystemConnectionRef connection __unused)
{
}
