/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _EDEN_KERBEROS_GSSAPI_GENERIC_H_
#define _EDEN_KERBEROS_GSSAPI_GENERIC_H_

#include "gssapi.h"

#ifdef __cplusplus
extern "C" {
#endif

extern gss_OID gss_nt_user_name;
extern gss_OID gss_nt_machine_uid_name;
extern gss_OID gss_nt_string_uid_name;
extern gss_OID gss_nt_service_name_v2;
extern gss_OID gss_nt_service_name;
extern gss_OID gss_nt_exported_name;

#ifdef __cplusplus
}
#endif

#endif /* _EDEN_KERBEROS_GSSAPI_GENERIC_H_ */
