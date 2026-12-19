/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _EDEN_GSS_GSSAPI_APPLE_H_
#define _EDEN_GSS_GSSAPI_APPLE_H_

#include <CoreFoundation/CoreFoundation.h>
#include "gssapi.h"

#ifdef __cplusplus
extern "C" {
#endif

gss_name_t GSSCreateName(CFTypeRef name, gss_const_OID name_type, CFErrorRef *error);
CFStringRef GSSNameCreateDisplayString(gss_name_t name);
CFErrorRef GSSCreateError(gss_const_OID mech, OM_uint32 major_status, OM_uint32 minor_status);
gss_name_t GSSCredentialCopyName(gss_cred_id_t cred);
OM_uint32 GSSCredentialGetLifetime(gss_cred_id_t cred);

#ifdef __cplusplus
}
#endif

#endif /* _EDEN_GSS_GSSAPI_APPLE_H_ */
