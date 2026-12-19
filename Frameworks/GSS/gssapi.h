/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _EDEN_GSS_GSSAPI_H_
#define _EDEN_GSS_GSSAPI_H_

#include <stddef.h>
#include <stdint.h>

#if defined(__APPLE__) && (defined(__ppc__) || defined(__ppc64__) || defined(__i386__) || defined(__x86_64__))
#pragma pack(push, 2)
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef uint32_t OM_uint32;
typedef int32_t gss_int32;
typedef uint32_t gss_uint32;

typedef struct gss_OID_desc_struct {
    OM_uint32 length;
    void *elements;
} gss_OID_desc, *gss_OID;

typedef const gss_OID_desc *gss_const_OID;

typedef struct gss_OID_set_desc_struct {
    size_t count;
    gss_OID elements;
} gss_OID_set_desc, *gss_OID_set;

typedef const gss_OID_set_desc *gss_const_OID_set;

typedef struct gss_buffer_desc_struct {
    size_t length;
    void *value;
} gss_buffer_desc, *gss_buffer_t;

typedef const gss_buffer_desc *gss_const_buffer_t;

typedef struct gss_channel_bindings_struct {
    OM_uint32 initiator_addrtype;
    gss_buffer_desc initiator_address;
    OM_uint32 acceptor_addrtype;
    gss_buffer_desc acceptor_address;
    gss_buffer_desc application_data;
} *gss_channel_bindings_t;

struct gss_name_t_desc_struct;
typedef struct gss_name_t_desc_struct *gss_name_t;
typedef const struct gss_name_t_desc_struct *gss_const_name_t;

struct gss_cred_id_t_desc_struct;
typedef struct gss_cred_id_t_desc_struct *gss_cred_id_t;
typedef const struct gss_cred_id_t_desc_struct *gss_const_cred_id_t;

struct gss_ctx_id_t_desc_struct;
typedef struct gss_ctx_id_t_desc_struct *gss_ctx_id_t;
typedef const struct gss_ctx_id_t_desc_struct *gss_const_ctx_id_t;

typedef int gss_cred_usage_t;
typedef OM_uint32 gss_qop_t;

#define GSS_C_DELEG_FLAG        1
#define GSS_C_MUTUAL_FLAG       2
#define GSS_C_REPLAY_FLAG       4
#define GSS_C_SEQUENCE_FLAG     8
#define GSS_C_CONF_FLAG         16
#define GSS_C_INTEG_FLAG        32
#define GSS_C_ANON_FLAG         64
#define GSS_C_PROT_READY_FLAG   128
#define GSS_C_TRANS_FLAG        256
#define GSS_C_DELEG_POLICY_FLAG 32768

#define GSS_C_BOTH     0
#define GSS_C_INITIATE 1
#define GSS_C_ACCEPT   2

#define GSS_C_GSS_CODE  1
#define GSS_C_MECH_CODE 2

#define GSS_C_INDEFINITE ((OM_uint32)0xfffffffful)
#define GSS_C_QOP_DEFAULT 0

#define GSS_C_NO_NAME             ((gss_name_t)0)
#define GSS_C_NO_BUFFER           ((gss_buffer_t)0)
#define GSS_C_NO_OID              ((gss_OID)0)
#define GSS_C_NO_OID_SET          ((gss_OID_set)0)
#define GSS_C_NO_CONTEXT          ((gss_ctx_id_t)0)
#define GSS_C_NO_CREDENTIAL       ((gss_cred_id_t)0)
#define GSS_C_NO_CHANNEL_BINDINGS ((gss_channel_bindings_t)0)
#define GSS_C_EMPTY_BUFFER        {0, NULL}

#define GSS_C_CALLING_ERROR_OFFSET 24
#define GSS_C_ROUTINE_ERROR_OFFSET 16
#define GSS_C_SUPPLEMENTARY_OFFSET 0

#define GSS_S_COMPLETE            0
#define GSS_S_CONTINUE_NEEDED     (1UL << (GSS_C_SUPPLEMENTARY_OFFSET + 0))
#define GSS_S_DUPLICATE_TOKEN     (1UL << (GSS_C_SUPPLEMENTARY_OFFSET + 1))
#define GSS_S_OLD_TOKEN           (1UL << (GSS_C_SUPPLEMENTARY_OFFSET + 2))
#define GSS_S_UNSEQ_TOKEN         (1UL << (GSS_C_SUPPLEMENTARY_OFFSET + 3))
#define GSS_S_GAP_TOKEN           (1UL << (GSS_C_SUPPLEMENTARY_OFFSET + 4))

#define GSS_S_CALL_INACCESSIBLE_READ  (1UL << GSS_C_CALLING_ERROR_OFFSET)
#define GSS_S_CALL_INACCESSIBLE_WRITE (2UL << GSS_C_CALLING_ERROR_OFFSET)
#define GSS_S_CALL_BAD_STRUCTURE      (3UL << GSS_C_CALLING_ERROR_OFFSET)

#define GSS_S_BAD_MECH             (1UL << GSS_C_ROUTINE_ERROR_OFFSET)
#define GSS_S_BAD_NAME             (2UL << GSS_C_ROUTINE_ERROR_OFFSET)
#define GSS_S_BAD_NAMETYPE         (3UL << GSS_C_ROUTINE_ERROR_OFFSET)
#define GSS_S_BAD_BINDINGS         (4UL << GSS_C_ROUTINE_ERROR_OFFSET)
#define GSS_S_BAD_STATUS           (5UL << GSS_C_ROUTINE_ERROR_OFFSET)
#define GSS_S_BAD_SIG              (6UL << GSS_C_ROUTINE_ERROR_OFFSET)
#define GSS_S_NO_CRED              (7UL << GSS_C_ROUTINE_ERROR_OFFSET)
#define GSS_S_NO_CONTEXT           (8UL << GSS_C_ROUTINE_ERROR_OFFSET)
#define GSS_S_DEFECTIVE_TOKEN      (9UL << GSS_C_ROUTINE_ERROR_OFFSET)
#define GSS_S_DEFECTIVE_CREDENTIAL (10UL << GSS_C_ROUTINE_ERROR_OFFSET)
#define GSS_S_CREDENTIALS_EXPIRED  (11UL << GSS_C_ROUTINE_ERROR_OFFSET)
#define GSS_S_CONTEXT_EXPIRED      (12UL << GSS_C_ROUTINE_ERROR_OFFSET)
#define GSS_S_FAILURE              (13UL << GSS_C_ROUTINE_ERROR_OFFSET)
#define GSS_S_BAD_QOP              (14UL << GSS_C_ROUTINE_ERROR_OFFSET)
#define GSS_S_UNAUTHORIZED         (15UL << GSS_C_ROUTINE_ERROR_OFFSET)
#define GSS_S_UNAVAILABLE          (16UL << GSS_C_ROUTINE_ERROR_OFFSET)
#define GSS_S_DUPLICATE_ELEMENT    (17UL << GSS_C_ROUTINE_ERROR_OFFSET)
#define GSS_S_NAME_NOT_MN          (18UL << GSS_C_ROUTINE_ERROR_OFFSET)

#define GSS_ERROR(x) ((x) & 0xffff0000UL)

extern gss_OID_desc __gss_c_nt_user_name_oid_desc;
extern gss_OID_desc __gss_c_nt_machine_uid_name_oid_desc;
extern gss_OID_desc __gss_c_nt_string_uid_name_oid_desc;
extern gss_OID_desc __gss_c_nt_hostbased_service_x_oid_desc;
extern gss_OID_desc __gss_c_nt_hostbased_service_oid_desc;
extern gss_OID_desc __gss_c_nt_anonymous_oid_desc;
extern gss_OID_desc __gss_c_nt_export_name_oid_desc;
extern gss_OID_desc __gss_krb5_mechanism_oid_desc;
extern gss_OID_desc __gss_spnego_mechanism_oid_desc;
extern gss_OID_desc __gss_ntlm_mechanism_oid_desc;
extern gss_OID_desc __gss_iakerb_mechanism_oid_desc;
extern gss_OID_desc __gss_krb5_nt_principal_name_oid_desc;
extern gss_OID_desc __gss_krb5_nt_principal_oid_desc;

#define GSS_C_NT_USER_NAME           (&__gss_c_nt_user_name_oid_desc)
#define GSS_C_NT_MACHINE_UID_NAME    (&__gss_c_nt_machine_uid_name_oid_desc)
#define GSS_C_NT_STRING_UID_NAME     (&__gss_c_nt_string_uid_name_oid_desc)
#define GSS_C_NT_HOSTBASED_SERVICE_X (&__gss_c_nt_hostbased_service_x_oid_desc)
#define GSS_C_NT_HOSTBASED_SERVICE   (&__gss_c_nt_hostbased_service_oid_desc)
#define GSS_C_NT_ANONYMOUS           (&__gss_c_nt_anonymous_oid_desc)
#define GSS_C_NT_EXPORT_NAME         (&__gss_c_nt_export_name_oid_desc)
#define GSS_KRB5_MECHANISM           (&__gss_krb5_mechanism_oid_desc)
#define GSS_SPNEGO_MECHANISM         (&__gss_spnego_mechanism_oid_desc)
#define GSS_NTLM_MECHANISM           (&__gss_ntlm_mechanism_oid_desc)
#define GSS_IAKERB_MECHANISM         (&__gss_iakerb_mechanism_oid_desc)
#define GSS_KRB5_NT_PRINCIPAL_NAME   (&__gss_krb5_nt_principal_name_oid_desc)
#define GSS_KRB5_NT_PRINCIPAL        (&__gss_krb5_nt_principal_oid_desc)

int gss_oid_equal(gss_const_OID a, gss_const_OID b);
OM_uint32 gss_acquire_cred(OM_uint32 *, gss_const_name_t, OM_uint32, gss_const_OID_set, gss_cred_usage_t, gss_cred_id_t *, gss_OID_set *, OM_uint32 *);
OM_uint32 gss_release_cred(OM_uint32 *, gss_cred_id_t *);
OM_uint32 gss_init_sec_context(OM_uint32 *, gss_const_cred_id_t, gss_ctx_id_t *, gss_const_name_t, gss_const_OID, OM_uint32, OM_uint32, gss_channel_bindings_t, gss_const_buffer_t, gss_OID *, gss_buffer_t, OM_uint32 *, OM_uint32 *);
OM_uint32 gss_accept_sec_context(OM_uint32 *, gss_ctx_id_t *, gss_const_cred_id_t, gss_const_buffer_t, gss_channel_bindings_t, gss_name_t *, gss_OID *, gss_buffer_t, OM_uint32 *, OM_uint32 *, gss_cred_id_t *);
OM_uint32 gss_process_context_token(OM_uint32 *, gss_const_ctx_id_t, gss_const_buffer_t);
OM_uint32 gss_delete_sec_context(OM_uint32 *, gss_ctx_id_t *, gss_buffer_t);
OM_uint32 gss_context_time(OM_uint32 *, gss_const_ctx_id_t, OM_uint32 *);
OM_uint32 gss_get_mic(OM_uint32 *, gss_const_ctx_id_t, gss_qop_t, gss_const_buffer_t, gss_buffer_t);
OM_uint32 gss_verify_mic(OM_uint32 *, gss_const_ctx_id_t, gss_const_buffer_t, gss_const_buffer_t, gss_qop_t *);
OM_uint32 gss_wrap(OM_uint32 *, gss_const_ctx_id_t, int, gss_qop_t, gss_const_buffer_t, int *, gss_buffer_t);
OM_uint32 gss_unwrap(OM_uint32 *, gss_const_ctx_id_t, gss_const_buffer_t, gss_buffer_t, int *, gss_qop_t *);
OM_uint32 gss_display_status(OM_uint32 *, OM_uint32, int, gss_const_OID, OM_uint32 *, gss_buffer_t);
OM_uint32 gss_indicate_mechs(OM_uint32 *, gss_OID_set *);
OM_uint32 gss_compare_name(OM_uint32 *, gss_const_name_t, gss_const_name_t, int *);
OM_uint32 gss_display_name(OM_uint32 *, gss_const_name_t, gss_buffer_t, gss_OID *);
OM_uint32 gss_import_name(OM_uint32 *, gss_const_buffer_t, gss_const_OID, gss_name_t *);
OM_uint32 gss_release_name(OM_uint32 *, gss_name_t *);
OM_uint32 gss_release_buffer(OM_uint32 *, gss_buffer_t);
OM_uint32 gss_release_oid_set(OM_uint32 *, gss_OID_set *);
OM_uint32 gss_inquire_cred(OM_uint32 *, gss_const_cred_id_t, gss_name_t *, OM_uint32 *, gss_cred_usage_t *, gss_OID_set *);
OM_uint32 gss_inquire_context(OM_uint32 *, gss_const_ctx_id_t, gss_name_t *, gss_name_t *, OM_uint32 *, gss_OID *, OM_uint32 *, int *, int *);
OM_uint32 gss_wrap_size_limit(OM_uint32 *, gss_const_ctx_id_t, int, gss_qop_t, OM_uint32, OM_uint32 *);
OM_uint32 gss_add_cred(OM_uint32 *, gss_const_cred_id_t, gss_const_name_t, gss_const_OID, gss_cred_usage_t, OM_uint32, OM_uint32, gss_cred_id_t *, gss_OID_set *, OM_uint32 *, OM_uint32 *);
OM_uint32 gss_inquire_cred_by_mech(OM_uint32 *, gss_const_cred_id_t, gss_const_OID, gss_name_t *, OM_uint32 *, OM_uint32 *, gss_cred_usage_t *);
OM_uint32 gss_export_sec_context(OM_uint32 *, gss_ctx_id_t *, gss_buffer_t);
OM_uint32 gss_import_sec_context(OM_uint32 *, gss_const_buffer_t, gss_ctx_id_t *);
OM_uint32 gss_release_oid(OM_uint32 *, gss_OID *);
OM_uint32 gss_create_empty_oid_set(OM_uint32 *, gss_OID_set *);
OM_uint32 gss_add_oid_set_member(OM_uint32 *, gss_const_OID, gss_OID_set *);
OM_uint32 gss_test_oid_set_member(OM_uint32 *, gss_const_OID, gss_const_OID_set, int *);
OM_uint32 gss_oid_to_str(OM_uint32 *, gss_const_OID, gss_buffer_t);
OM_uint32 gss_str_to_oid(OM_uint32 *, gss_const_buffer_t, gss_OID *);
OM_uint32 gss_inquire_names_for_mech(OM_uint32 *, gss_const_OID, gss_OID_set *);
OM_uint32 gss_inquire_mechs_for_name(OM_uint32 *, gss_const_name_t, gss_OID_set *);
OM_uint32 gss_canonicalize_name(OM_uint32 *, gss_const_name_t, gss_const_OID, gss_name_t *);
OM_uint32 gss_export_name(OM_uint32 *, gss_const_name_t, gss_buffer_t);
OM_uint32 gss_duplicate_name(OM_uint32 *, gss_const_name_t, gss_name_t *);
OM_uint32 gss_duplicate_oid(OM_uint32 *, gss_const_OID, gss_OID *);
gss_const_OID gss_name_to_oid(const char *name);
const char *gss_oid_to_name(gss_const_OID oid);

#ifdef __cplusplus
}
#endif

#if defined(__APPLE__) && (defined(__ppc__) || defined(__ppc64__) || defined(__i386__) || defined(__x86_64__))
#pragma pack(pop)
#endif

#endif /* _EDEN_GSS_GSSAPI_H_ */
