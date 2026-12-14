#ifndef IOSURFACE_BASE_H
#define IOSURFACE_BASE_H 1
#include <CoreFoundation/CoreFoundation.h>
#include <mach/kern_return.h>
#include <mach/mach_types.h>

#ifndef TASK_ID_TOKEN_NULL
typedef mach_port_t task_id_token_t;
#endif
#endif
