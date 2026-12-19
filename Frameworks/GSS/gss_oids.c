/* SPDX-License-Identifier: MPL-2.0 */
/*
 * GSS.framework — Exact OID descriptors, buffer constants, and CFString keys
 * matching Apple macOS GSS.framework ABI.
 */

#include <gssapi/gssapi.h>
#include <CoreFoundation/CoreFoundation.h>

static const uint8_t eden_bytes___gss_appl_lkdc_supported_desc[6] = { 0x2a, 0x85, 0x70, 0x2b, 0x0e, 0x03 };
gss_OID_desc __gss_appl_lkdc_supported_desc = { 6, (void *)eden_bytes___gss_appl_lkdc_supported_desc };
static const uint8_t eden_bytes___gss_appl_lkdc_supported_oid_desc[6] = { 0x2a, 0x85, 0x70, 0x2b, 0x0e, 0x03 };
gss_OID_desc __gss_appl_lkdc_supported_oid_desc = { 6, (void *)eden_bytes___gss_appl_lkdc_supported_oid_desc };
static const uint8_t eden_bytes___gss_c_cred_diag_oid_desc[6] = { 0x2a, 0x85, 0x70, 0x2b, 0x0d, 0x24 };
gss_OID_desc __gss_c_cred_diag_oid_desc = { 6, (void *)eden_bytes___gss_c_cred_diag_oid_desc };
static const uint8_t eden_bytes___gss_c_cred_get_default_oid_desc[6] = { 0x2a, 0x85, 0x70, 0x2b, 0x0d, 0x27 };
gss_OID_desc __gss_c_cred_get_default_oid_desc = { 6, (void *)eden_bytes___gss_c_cred_get_default_oid_desc };
static const uint8_t eden_bytes___gss_c_cred_heimbase_oid_desc[7] = { 0x2a, 0x85, 0x70, 0x2b, 0x0d, 0x81, 0x4b };
gss_OID_desc __gss_c_cred_heimbase_oid_desc = { 7, (void *)eden_bytes___gss_c_cred_heimbase_oid_desc };
static const uint8_t eden_bytes___gss_c_cred_renew_oid_desc[6] = { 0x2a, 0x85, 0x70, 0x2b, 0x0d, 0x28 };
gss_OID_desc __gss_c_cred_renew_oid_desc = { 6, (void *)eden_bytes___gss_c_cred_renew_oid_desc };
static const uint8_t eden_bytes___gss_c_cred_secidentity_oid_desc[7] = { 0x2a, 0x85, 0x70, 0x2b, 0x0d, 0x81, 0x4a };
gss_OID_desc __gss_c_cred_secidentity_oid_desc = { 7, (void *)eden_bytes___gss_c_cred_secidentity_oid_desc };
static const uint8_t eden_bytes___gss_c_cred_set_default_oid_desc[6] = { 0x2a, 0x85, 0x70, 0x2b, 0x0d, 0x26 };
gss_OID_desc __gss_c_cred_set_default_oid_desc = { 6, (void *)eden_bytes___gss_c_cred_set_default_oid_desc };
static const uint8_t eden_bytes___gss_c_cred_validate_oid_desc[6] = { 0x2a, 0x85, 0x70, 0x2b, 0x0d, 0x25 };
gss_OID_desc __gss_c_cred_validate_oid_desc = { 6, (void *)eden_bytes___gss_c_cred_validate_oid_desc };
static const uint8_t eden_bytes___gss_c_ctx_pfs_x_oid_desc[6] = { 0x2a, 0x85, 0x70, 0x2b, 0x0d, 0x29 };
gss_OID_desc __gss_c_ctx_pfs_x_oid_desc = { 6, (void *)eden_bytes___gss_c_ctx_pfs_x_oid_desc };
static const uint8_t eden_bytes___gss_c_nt_uuid_desc[6] = { 0x2a, 0x85, 0x70, 0x2b, 0x0d, 0x1e };
gss_OID_desc __gss_c_nt_uuid_desc = { 6, (void *)eden_bytes___gss_c_nt_uuid_desc };
static const uint8_t eden_bytes___gss_c_nt_uuid_oid_desc[6] = { 0x2a, 0x85, 0x70, 0x2b, 0x0d, 0x1e };
gss_OID_desc __gss_c_nt_uuid_oid_desc = { 6, (void *)eden_bytes___gss_c_nt_uuid_oid_desc };
static const uint8_t eden_bytes___gss_c_ntlm_guest_oid_desc[6] = { 0x2a, 0x85, 0x70, 0x2b, 0x0d, 0x18 };
gss_OID_desc __gss_c_ntlm_guest_oid_desc = { 6, (void *)eden_bytes___gss_c_ntlm_guest_oid_desc };
static const uint8_t eden_bytes___gss_c_ntlm_reset_keys_oid_desc[6] = { 0x2a, 0x85, 0x70, 0x2b, 0x0d, 0x23 };
gss_OID_desc __gss_c_ntlm_reset_keys_oid_desc = { 6, (void *)eden_bytes___gss_c_ntlm_reset_keys_oid_desc };
static const uint8_t eden_bytes___gss_c_ntlm_support_channelbindings_oid_desc[6] = { 0x2a, 0x85, 0x70, 0x2b, 0x0d, 0x1f };
gss_OID_desc __gss_c_ntlm_support_channelbindings_oid_desc = { 6, (void *)eden_bytes___gss_c_ntlm_support_channelbindings_oid_desc };
static const uint8_t eden_bytes___gss_c_ntlm_support_lm2_oid_desc[6] = { 0x2a, 0x85, 0x70, 0x2b, 0x0d, 0x20 };
gss_OID_desc __gss_c_ntlm_support_lm2_oid_desc = { 6, (void *)eden_bytes___gss_c_ntlm_support_lm2_oid_desc };
static const uint8_t eden_bytes___gss_iakerb_mechanism_oid_desc[6] = { 0x2b, 0x06, 0x01, 0x05, 0x02, 0x05 };
gss_OID_desc __gss_iakerb_mechanism_oid_desc = { 6, (void *)eden_bytes___gss_iakerb_mechanism_oid_desc };
static const uint8_t eden_bytes___gss_krb5_nt_principal_oid_desc[10] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x12, 0x01, 0x02, 0x02, 0x02 };
gss_OID_desc __gss_krb5_nt_principal_oid_desc = { 10, (void *)eden_bytes___gss_krb5_nt_principal_oid_desc };
static const uint8_t eden_bytes___gss_pku2u_mechanism_oid_desc[6] = { 0x2b, 0x06, 0x01, 0x05, 0x02, 0x07 };
gss_OID_desc __gss_pku2u_mechanism_oid_desc = { 6, (void *)eden_bytes___gss_pku2u_mechanism_oid_desc };
static const uint8_t eden_bytes___gss_scram_mechanism_oid_desc[6] = { 0x2b, 0x06, 0x01, 0x05, 0x05, 0x0e };
gss_OID_desc __gss_scram_mechanism_oid_desc = { 6, (void *)eden_bytes___gss_scram_mechanism_oid_desc };


const CFStringRef kGSSAttrClass = CFSTR("kGSSAttrClass");
const CFStringRef kGSSAttrClassIAKerb = CFSTR("kGSSAttrClassIAKerb");
const CFStringRef kGSSAttrClassKerberos = CFSTR("kGSSAttrClassKerberos");
const CFStringRef kGSSAttrClassNTLM = CFSTR("kGSSAttrClassNTLM");
const CFStringRef kGSSAttrCredentialExists = CFSTR("kGSSAttrCredentialExists");
const CFStringRef kGSSAttrCredentialPassword = CFSTR("kGSSAttrCredentialPassword");
const CFStringRef kGSSAttrCredentialSecIdentity = CFSTR("kGSSAttrCredentialSecIdentity");
const CFStringRef kGSSAttrCredentialStore = CFSTR("kGSSAttrCredentialStore");
const CFStringRef kGSSAttrName = CFSTR("kGSSAttrName");
const CFStringRef kGSSAttrNameDisplay = CFSTR("kGSSAttrNameDisplay");
const CFStringRef kGSSAttrNameType = CFSTR("kGSSAttrNameType");
const CFStringRef kGSSAttrNameTypeGSSExportedName = CFSTR("kGSSAttrNameTypeGSSExportedName");
const CFStringRef kGSSAttrNameTypeGSSHostBasedService = CFSTR("kGSSAttrNameTypeGSSHostBasedService");
const CFStringRef kGSSAttrNameTypeGSSUsername = CFSTR("kGSSAttrNameTypeGSSUsername");
const CFStringRef kGSSAttrStatusAutoAcquire = CFSTR("kGSSAttrStatusAutoAcquire");
const CFStringRef kGSSAttrStatusAutoAcquireStatus = CFSTR("kGSSAttrStatusAutoAcquireStatus");
const CFStringRef kGSSAttrStatusPersistant = CFSTR("kGSSAttrStatusPersistant");
const CFStringRef kGSSAttrStatusTransient = CFSTR("kGSSAttrStatusTransient");
const CFStringRef kGSSAttrSupportGSSCredential = CFSTR("kGSSAttrSupportGSSCredential");
const CFStringRef kGSSAttrTransientDefaultInClass = CFSTR("kGSSAttrTransientDefaultInClass");
const CFStringRef kGSSAttrTransientExpire = CFSTR("kGSSAttrTransientExpire");
const CFStringRef kGSSAttrUUID = CFSTR("kGSSAttrUUID");
const CFStringRef kGSSOperationChangePasswordNewPassword = CFSTR("kGSSOperationChangePasswordNewPassword");
const CFStringRef kGSSOperationChangePasswordOldPassword = CFSTR("kGSSOperationChangePasswordOldPassword");
