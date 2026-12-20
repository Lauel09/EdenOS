#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDTypes.h>
typedef struct __IOHIDSession *IOHIDSessionRef;
#include "IOHIDSessionPrivate.h"

void _IOHIDSessionReleasePrivate(IOHIDSessionRef session __unused)
{
}
