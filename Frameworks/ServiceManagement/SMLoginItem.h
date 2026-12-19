/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __SERVICE_MANAGEMENT_LOGIN_ITEM__
#define __SERVICE_MANAGEMENT_LOGIN_ITEM__

#include <CoreFoundation/CoreFoundation.h>
#include <sys/cdefs.h>

__BEGIN_DECLS

extern Boolean
SMLoginItemSetEnabled(CFStringRef identifier, Boolean enabled);

__END_DECLS

#endif /* __SERVICE_MANAGEMENT_LOGIN_ITEM__ */
