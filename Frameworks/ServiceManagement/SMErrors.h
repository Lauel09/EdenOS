/* SPDX-License-Identifier: MPL-2.0 */
#ifndef __SERVICE_MANAGEMENT_ERRORS__
#define __SERVICE_MANAGEMENT_ERRORS__

#include <CoreFoundation/CoreFoundation.h>
#include <sys/cdefs.h>

__BEGIN_DECLS

extern const CFStringRef kSMErrorDomainIPC;
extern const CFStringRef kSMErrorDomainFramework;
extern const CFStringRef kSMErrorDomainLaunchd;

enum {
    kSMErrorInternalFailure      = 2,
    kSMErrorInvalidSignature     = 3,
    kSMErrorAuthorizationFailure = 4,
    kSMErrorToolNotValid         = 5,
    kSMErrorJobNotFound          = 6,
    kSMErrorServiceUnavailable   = 7,
    kSMErrorJobPlistNotFound     = 8,
    kSMErrorJobMustBeEnabled     = 9,
    kSMErrorInvalidPlist         = 10,
    kSMErrorLaunchDeniedByUser   = 11,
    kSMErrorAlreadyRegistered    = 12,
};

__END_DECLS

#endif /* __SERVICE_MANAGEMENT_ERRORS__ */
