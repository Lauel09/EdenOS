/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _EDEN_KERBEROS_GSSAPI_KRB5_H_
#define _EDEN_KERBEROS_GSSAPI_KRB5_H_

#include "gssapi.h"
#include "krb5.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const gss_OID_desc * const GSS_KRB5_NT_PRINCIPAL_NAME;
extern const gss_OID_desc * const GSS_KRB5_NT_USER_NAME;
extern const gss_OID_desc * const GSS_KRB5_NT_MACHINE_UID_NAME;
extern const gss_OID_desc * const GSS_KRB5_NT_STRING_UID_NAME;
extern const gss_OID_desc * const GSS_KRB5_MECHANISM;

extern const gss_OID_desc * const gss_mech_krb5;
extern const gss_OID_desc * const gss_mech_krb5_old;
extern const gss_OID_set_desc * const gss_mech_set_krb5;
extern const gss_OID_set_desc * const gss_mech_set_krb5_old;
extern const gss_OID_set_desc * const gss_mech_set_krb5_both;
extern const gss_OID_desc * const gss_nt_krb5_name;
extern const gss_OID_desc * const gss_nt_krb5_principal;

#ifdef __cplusplus
}
#endif

#endif /* _EDEN_KERBEROS_GSSAPI_KRB5_H_ */
