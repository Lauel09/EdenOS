/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Kerberos.framework — Thin Apple/MIT Kerberos ABI glue over upstream
 * Heimdal libkrb5 + libgssapi + libasn1 + libcom_err (BSD-3-Clause).
 */

#include <gssapi/gssapi.h>
#include <gssapi/gssapi_krb5.h>
#include <krb5.h>

#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Heimdal 7.8.0 --disable-pk-init leaves an unreachable reference in init_creds_pw.c. */
__attribute__((visibility("hidden")))
int _krb5_pk_kx_confirm(void *context, void *ctx, void *reply_key, void *as_rep) {
    (void)context; (void)ctx; (void)reply_key; (void)as_rep;
    return 0;
}

/* Heimdal 7.8.0 MIG async-IPC server stub referenced by heim_ipc_asyncServer.o. */
__attribute__((visibility("hidden")))
int mheim_ado_acall_reply(void) {
    return -1;
}

/*
 * MIT / Apple Kerberos.framework GSS-API OID pointer globals.
 * Undefine Heimdal's convenience macros so we export real pointer symbols
 * pointing directly at upstream Heimdal's canonical __gss_*_oid_desc structs
 * (with exact Apple x86_64 #pragma pack(2) / arm64 ABI layout from <gssapi/gssapi.h>).
 */
#undef GSS_C_NT_USER_NAME
#undef GSS_C_NT_MACHINE_UID_NAME
#undef GSS_C_NT_STRING_UID_NAME
#undef GSS_C_NT_HOSTBASED_SERVICE_X
#undef GSS_C_NT_HOSTBASED_SERVICE
#undef GSS_C_NT_ANONYMOUS
#undef GSS_C_NT_EXPORT_NAME
#undef GSS_KRB5_MECHANISM
#undef GSS_KRB5_NT_PRINCIPAL_NAME
#undef GSS_KRB5_NT_USER_NAME
#undef GSS_KRB5_NT_MACHINE_UID_NAME
#undef GSS_KRB5_NT_STRING_UID_NAME
#undef gss_mech_krb5
#undef gss_mech_krb5_old
#undef gss_mech_set_krb5
#undef gss_mech_set_krb5_old
#undef gss_mech_set_krb5_both
#undef gss_nt_user_name
#undef gss_nt_machine_uid_name
#undef gss_nt_string_uid_name
#undef gss_nt_service_name_v2
#undef gss_nt_service_name
#undef gss_nt_exported_name
#undef gss_nt_krb5_name
#undef gss_nt_krb5_principal

gss_OID GSS_C_NT_USER_NAME            = (gss_OID)&__gss_c_nt_user_name_oid_desc;
gss_OID GSS_C_NT_MACHINE_UID_NAME     = (gss_OID)&__gss_c_nt_machine_uid_name_oid_desc;
gss_OID GSS_C_NT_STRING_UID_NAME      = (gss_OID)&__gss_c_nt_string_uid_name_oid_desc;
gss_OID GSS_C_NT_HOSTBASED_SERVICE_X  = (gss_OID)&__gss_c_nt_hostbased_service_x_oid_desc;
gss_OID GSS_C_NT_HOSTBASED_SERVICE    = (gss_OID)&__gss_c_nt_hostbased_service_oid_desc;
gss_OID GSS_C_NT_ANONYMOUS            = (gss_OID)&__gss_c_nt_anonymous_oid_desc;
gss_OID GSS_C_NT_EXPORT_NAME          = (gss_OID)&__gss_c_nt_export_name_oid_desc;

gss_OID GSS_KRB5_MECHANISM            = (gss_OID)&__gss_krb5_mechanism_oid_desc;
gss_OID GSS_KRB5_NT_PRINCIPAL_NAME    = (gss_OID)&__gss_krb5_nt_principal_name_oid_desc;
gss_OID GSS_KRB5_NT_USER_NAME         = (gss_OID)&__gss_c_nt_user_name_oid_desc;
gss_OID GSS_KRB5_NT_MACHINE_UID_NAME  = (gss_OID)&__gss_c_nt_machine_uid_name_oid_desc;
gss_OID GSS_KRB5_NT_STRING_UID_NAME   = (gss_OID)&__gss_c_nt_string_uid_name_oid_desc;

/* Legacy MIT Kerberos.framework OID aliases */
static const uint8_t eden_krb5_old_oid_bytes[5] = { 0x2b, 0x05, 0x01, 0x05, 0x02 };
static gss_OID_desc eden_krb5_old_oid_desc = { 5, (void *)eden_krb5_old_oid_bytes };

static const uint8_t eden_krb5_oid_bytes[9] = { 0x2a, 0x86, 0x48, 0x86, 0xf7, 0x12, 0x01, 0x02, 0x02 };
static gss_OID_desc eden_krb5_mech_set_elems[2] = {
    { 9, (void *)eden_krb5_oid_bytes },
    { 5, (void *)eden_krb5_old_oid_bytes }
};
static gss_OID_set_desc eden_mech_set_krb5_desc      = { 1, &eden_krb5_mech_set_elems[0] };
static gss_OID_set_desc eden_mech_set_krb5_old_desc  = { 1, &eden_krb5_mech_set_elems[1] };
static gss_OID_set_desc eden_mech_set_krb5_both_desc = { 2, &eden_krb5_mech_set_elems[0] };

gss_OID gss_mech_krb5          = (gss_OID)&__gss_krb5_mechanism_oid_desc;
gss_OID gss_mech_krb5_old      = &eden_krb5_old_oid_desc;
gss_OID_set gss_mech_set_krb5      = &eden_mech_set_krb5_desc;
gss_OID_set gss_mech_set_krb5_old  = &eden_mech_set_krb5_old_desc;
gss_OID_set gss_mech_set_krb5_both = &eden_mech_set_krb5_both_desc;

gss_OID gss_nt_user_name        = (gss_OID)&__gss_c_nt_user_name_oid_desc;
gss_OID gss_nt_machine_uid_name = (gss_OID)&__gss_c_nt_machine_uid_name_oid_desc;
gss_OID gss_nt_string_uid_name  = (gss_OID)&__gss_c_nt_string_uid_name_oid_desc;
gss_OID gss_nt_service_name_v2  = (gss_OID)&__gss_c_nt_hostbased_service_oid_desc;
gss_OID gss_nt_service_name     = (gss_OID)&__gss_c_nt_hostbased_service_x_oid_desc;
gss_OID gss_nt_exported_name    = (gss_OID)&__gss_c_nt_export_name_oid_desc;
gss_OID gss_nt_krb5_name        = (gss_OID)&__gss_krb5_nt_principal_name_oid_desc;
gss_OID gss_nt_krb5_principal   = (gss_OID)&__gss_krb5_nt_principal_name_oid_desc;

/* MIT-named thin wrappers delegating to upstream Heimdal libkrb5 */
krb5_error_code krb5_init_secure_context(krb5_context *context) {
    return krb5_init_context(context);
}

krb5_error_code krb5_unparse_name_ext(krb5_context context,
                                      krb5_const_principal principal,
                                      char **name,
                                      unsigned int *size) {
    if (!name) return EINVAL;
    char *out = NULL;
    krb5_error_code rc = krb5_unparse_name(context, principal, &out);
    if (rc != 0) return rc;
    size_t len = strlen(out);
    if (*name && size && *size > len) {
        memcpy(*name, out, len + 1);
        krb5_xfree(out);
    } else {
        if (*name) free(*name);
        *name = out;
        if (size) *size = (unsigned int)(len + 1);
    }
    return 0;
}

krb5_error_code krb5_cc_lock(krb5_context context, krb5_ccache ccache) {
    (void)context; (void)ccache;
    return 0;
}

krb5_error_code krb5_cc_unlock(krb5_context context, krb5_ccache ccache) {
    (void)context; (void)ccache;
    return 0;
}

krb5_error_code krb5_cccol_lock(krb5_context context) {
    (void)context;
    return 0;
}

krb5_error_code krb5_cccol_unlock(krb5_context context) {
    (void)context;
    return 0;
}

/* RFC 2744 gss_str_to_oid (exported by Apple Kerberos.framework) */
OM_uint32 gss_str_to_oid(OM_uint32 *minor_status,
                         const gss_buffer_t oid_str,
                         gss_OID *oid) {
    if (minor_status) *minor_status = 0;
    if (!oid_str || !oid_str->value || oid_str->length == 0)
        return GSS_S_CALL_INACCESSIBLE_READ;
    if (!oid) return GSS_S_CALL_INACCESSIBLE_WRITE;
    *oid = GSS_C_NO_OID;

    const char *s = (const char *)oid_str->value;
    const char *end = s + oid_str->length;
    unsigned long arcs[64];
    size_t narcs = 0;
    while (s < end && narcs < 64) {
        while (s < end && !isdigit((unsigned char)*s)) s++;
        if (s >= end) break;
        unsigned long v = 0;
        while (s < end && isdigit((unsigned char)*s)) {
            v = v * 10 + (unsigned long)(*s - '0');
            s++;
        }
        arcs[narcs++] = v;
    }
    if (narcs < 2 || arcs[0] > 2) return GSS_S_FAILURE;

    uint8_t der[256];
    size_t dlen = 0;
    der[dlen++] = (uint8_t)(arcs[0] * 40 + arcs[1]);
    for (size_t i = 2; i < narcs; i++) {
        uint8_t tmp[10];
        size_t tlen = 0;
        unsigned long v = arcs[i];
        tmp[tlen++] = (uint8_t)(v & 0x7fu);
        v >>= 7;
        while (v > 0 && tlen < sizeof(tmp)) {
            tmp[tlen++] = (uint8_t)((v & 0x7fu) | 0x80u);
            v >>= 7;
        }
        if (dlen + tlen > sizeof(der)) return GSS_S_FAILURE;
        for (size_t j = 0; j < tlen; j++) der[dlen++] = tmp[tlen - 1 - j];
    }

    gss_OID out = (gss_OID)calloc(1, sizeof(gss_OID_desc));
    if (!out) return GSS_S_FAILURE;
    out->elements = malloc(dlen);
    if (!out->elements) {
        free(out);
        return GSS_S_FAILURE;
    }
    memcpy(out->elements, der, dlen);
    out->length = (OM_uint32)dlen;
    *oid = out;
    return GSS_S_COMPLETE;
}
