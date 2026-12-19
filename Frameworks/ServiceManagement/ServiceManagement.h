/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __SERVICE_MANAGEMENT__
#define __SERVICE_MANAGEMENT__

#include <CoreFoundation/CoreFoundation.h>
#include <sys/cdefs.h>

#include <ServiceManagement/SMErrors.h>
#include <ServiceManagement/SMLoginItem.h>
#include <ServiceManagement/SMAppService.h>

#if defined(__has_include) && __has_include(<Security/Authorization.h>)
#include <Security/Authorization.h>
#else
typedef struct AuthorizationOpaqueRef *AuthorizationRef;
#endif

#define kSMRightBlessPrivilegedHelper "com.apple.ServiceManagement.blesshelper"
#define kSMRightModifySystemDaemons   "com.apple.ServiceManagement.daemons.modify"

__BEGIN_DECLS

extern const CFStringRef kSMDomainSystemLaunchd;
extern const CFStringRef kSMDomainUserLaunchd;
extern const CFStringRef kSMDomainLocalLaunchd;
extern const CFStringRef kSMInfoKeyAuthorizedClients;
extern const CFStringRef kSMInfoKeyPrivilegedExecutables;

extern CFDictionaryRef
SMJobCopyDictionary(CFStringRef domain, CFStringRef jobLabel);

extern CFArrayRef
SMCopyAllJobDictionaries(CFStringRef domain);

extern Boolean
SMJobSubmit(CFStringRef domain, CFDictionaryRef job,
            AuthorizationRef auth, CFErrorRef *outError);

extern Boolean
SMJobRemove(CFStringRef domain, CFStringRef jobLabel,
            AuthorizationRef auth, Boolean wait, CFErrorRef *outError);

extern Boolean
SMJobBless(CFStringRef domain, CFStringRef executableLabel,
           AuthorizationRef auth, CFErrorRef *outError);

extern Boolean
SMJobIsEnabled(CFStringRef domain, CFStringRef jobLabel);

extern Boolean
SMJobSetEnabled(CFStringRef domain, CFStringRef jobLabel, Boolean enabled);

__END_DECLS

#endif /* __SERVICE_MANAGEMENT__ */
