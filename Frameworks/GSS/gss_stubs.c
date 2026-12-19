/* SPDX-License-Identifier: MPL-2.0 */
/*
 * GSS.framework — ABI-parity fallback stubs for secondary/legacy symbols.
 * Returns clean RFC 2744 GSS_S_UNAVAILABLE or NULL/0 as appropriate.
 */

#include <stdint.h>
#include <stddef.h>

#define EDEN_GSS_UNAVAILABLE ((uint32_t)0x00100000u)

void *GSSCheckNTLMReflection(void) { return NULL; }
void *GSSCreateCredentialFromUUID(void) { return NULL; }
void *GSSCredCopyName(void) { return NULL; }
void *GSSCredGetLifetime(void) { return NULL; }
void *GSSCredentialCopyUUID(void) { return NULL; }
void *GSSItemAdd(void) { return NULL; }
void *GSSItemCopyMatching(void) { return NULL; }
void *GSSItemDelete(void) { return NULL; }
void *GSSItemDeleteItem(void) { return NULL; }
void *GSSItemGetTypeID(void) { return NULL; }
void *GSSItemGetValue(void) { return NULL; }
void *GSSItemOperation(void) { return NULL; }
void *GSSItemUpdate(void) { return NULL; }
void *GSSRuleAddMatch(void) { return NULL; }
void *GSSRuleGetMatch(void) { return NULL; }
int32_t __ApplePrivate__gsskrb5_init(void) { return -1; }
int32_t __ApplePrivate_gss_acquire_cred_ex(void) { return -1; }
int32_t __ApplePrivate_gss_acquire_cred_ex_f(void) { return -1; }
int32_t __ApplePrivate_gss_acquire_cred_ext(void) { return -1; }
int32_t __ApplePrivate_gss_context_query_attributes(void) { return -1; }
int32_t __ApplePrivate_gss_cred_hold(void) { return -1; }
int32_t __ApplePrivate_gss_cred_label_get(void) { return -1; }
int32_t __ApplePrivate_gss_cred_label_set(void) { return -1; }
int32_t __ApplePrivate_gss_cred_unhold(void) { return -1; }
int32_t __ApplePrivate_gss_krb5_get_tkt_flags(void) { return -1; }
int32_t __ApplePrivate_gss_krb5_import_cred(void) { return -1; }
int32_t __ApplePrivate_gss_mo_get(void) { return -1; }
int32_t __ApplePrivate_gss_mo_list(void) { return -1; }
int32_t __ApplePrivate_gss_mo_name(void) { return -1; }
int32_t __ApplePrivate_gss_mo_set(void) { return -1; }
int32_t __ApplePrivate_gss_name_to_oid(void) { return -1; }
int32_t __ApplePrivate_gss_oid_to_name(void) { return -1; }
int32_t __ApplePrivate_gss_release_iov_buffer(void) { return -1; }
int32_t __ApplePrivate_gss_unwrap_iov(void) { return -1; }
int32_t __ApplePrivate_gss_wrap_iov(void) { return -1; }
int32_t __ApplePrivate_gss_wrap_iov_length(void) { return -1; }
int32_t __ApplePrivate_gsskrb5_extract_authtime_from_sec_context(void) { return -1; }
int32_t __ApplePrivate_gsskrb5_extract_service_keyblock(void) { return -1; }
int32_t __ApplePrivate_gsskrb5_get_initiator_subkey(void) { return -1; }
int32_t __ApplePrivate_gsskrb5_get_subkey(void) { return -1; }
int32_t __ApplePrivate_gsskrb5_get_time_offset(void) { return -1; }
int32_t __ApplePrivate_gsskrb5_set_default_realm(void) { return -1; }
int32_t __ApplePrivate_gsskrb5_set_dns_canonicalize(void) { return -1; }
int32_t __ApplePrivate_gsskrb5_set_time_offset(void) { return -1; }
int32_t __gss_c_ntlm_force_v1(void) { return -1; }
int32_t __gss_c_ntlm_session_key(void) { return -1; }
int32_t __gss_c_ntlm_support_channelbindings(void) { return -1; }
int32_t __gss_c_ntlm_support_lm2(void) { return -1; }
int32_t __gss_c_ntlm_v1(void) { return -1; }
int32_t __gss_c_ntlm_v2(void) { return -1; }
int32_t __gss_ntlm_is_digest_service(void) { return -1; }
int32_t __kGSSOperationAcquire(void) { return -1; }
int32_t __kGSSOperationChangePassword(void) { return -1; }
int32_t __kGSSOperationCredentialDiagnostics(void) { return -1; }
int32_t __kGSSOperationDestoryTransient(void) { return -1; }
int32_t __kGSSOperationDestroyTransient(void) { return -1; }
int32_t __kGSSOperationGetGSSCredential(void) { return -1; }
int32_t __kGSSOperationRemoveBackingCredential(void) { return -1; }
int32_t __kGSSOperationRenewCredential(void) { return -1; }
int32_t __kGSSOperationSetDefault(void) { return -1; }
uint32_t gss_aapl_change_password(uint32_t *minor_status, ...) {
    if (minor_status) *minor_status = 0;
    return EDEN_GSS_UNAVAILABLE;
}
uint32_t gss_aapl_initial_cred(uint32_t *minor_status, ...) {
    if (minor_status) *minor_status = 0;
    return EDEN_GSS_UNAVAILABLE;
}
uint32_t gss_destroy_cred(uint32_t *minor_status, ...) {
    if (minor_status) *minor_status = 0;
    return EDEN_GSS_UNAVAILABLE;
}
uint32_t gss_iter_creds(uint32_t *minor_status, ...) {
    if (minor_status) *minor_status = 0;
    return EDEN_GSS_UNAVAILABLE;
}
uint32_t gss_iter_creds_f(uint32_t *minor_status, ...) {
    if (minor_status) *minor_status = 0;
    return EDEN_GSS_UNAVAILABLE;
}
uint32_t gss_set_log_function(uint32_t *minor_status, ...) {
    if (minor_status) *minor_status = 0;
    return EDEN_GSS_UNAVAILABLE;
}
