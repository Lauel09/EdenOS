/* SPDX-License-Identifier: MPL-2.0 */
#include "gssapi.h"
#include "gssapi_generic.h"
#include "gssapi_krb5.h"
#include "krb5.h"
#include "com_err.h"

#include <ctype.h>
#include <errno.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Exact OID byte sequences matching host macOS Kerberos.framework */
static const uint8_t oid_nt_user_name_bytes[]         = {0x2a,0x86,0x48,0x86,0xf7,0x12,0x01,0x02,0x01,0x01};
static const uint8_t oid_nt_machine_uid_bytes[]       = {0x2a,0x86,0x48,0x86,0xf7,0x12,0x01,0x02,0x01,0x02};
static const uint8_t oid_nt_string_uid_bytes[]        = {0x2a,0x86,0x48,0x86,0xf7,0x12,0x01,0x02,0x01,0x03};
static const uint8_t oid_nt_hostbased_service_bytes[] = {0x2a,0x86,0x48,0x86,0xf7,0x12,0x01,0x02,0x01,0x04};
static const uint8_t oid_nt_hostbased_x_bytes[]       = {0x2b,0x06,0x01,0x05,0x06,0x02};
static const uint8_t oid_nt_anonymous_bytes[]         = {0x2b,0x06,0x01,0x05,0x06,0x03};
static const uint8_t oid_nt_export_name_bytes[]       = {0x2b,0x06,0x01,0x05,0x06,0x04};
static const uint8_t oid_krb5_mech_bytes[]            = {0x2a,0x86,0x48,0x86,0xf7,0x12,0x01,0x02,0x02};
static const uint8_t oid_krb5_old_mech_bytes[]        = {0x2b,0x05,0x01,0x05,0x02};
static const uint8_t oid_krb5_ms_mech_bytes[]         = {0x2a,0x86,0x48,0x82,0xf7,0x12,0x01,0x02,0x02};
static const uint8_t oid_krb5_nt_princ_bytes[]        = {0x2a,0x86,0x48,0x86,0xf7,0x12,0x01,0x02,0x02,0x01};
static const uint8_t oid_krb5_nt_princ_struct_bytes[] = {0x2a,0x86,0x48,0x86,0xf7,0x12,0x01,0x02,0x02,0x02};
static const uint8_t oid_spnego_mech_bytes[]          = {0x2b,0x06,0x01,0x05,0x05,0x02};
static const uint8_t oid_iakerb_mech_bytes[]          = {0x2b,0x06,0x01,0x05,0x02,0x05};

static gss_OID_desc oid_nt_user_name_desc         = { sizeof(oid_nt_user_name_bytes),         (void *)oid_nt_user_name_bytes };
static gss_OID_desc oid_nt_machine_uid_desc       = { sizeof(oid_nt_machine_uid_bytes),       (void *)oid_nt_machine_uid_bytes };
static gss_OID_desc oid_nt_string_uid_desc        = { sizeof(oid_nt_string_uid_bytes),        (void *)oid_nt_string_uid_bytes };
static gss_OID_desc oid_nt_hostbased_service_desc = { sizeof(oid_nt_hostbased_service_bytes), (void *)oid_nt_hostbased_service_bytes };
static gss_OID_desc oid_nt_hostbased_x_desc       = { sizeof(oid_nt_hostbased_x_bytes),       (void *)oid_nt_hostbased_x_bytes };
static gss_OID_desc oid_nt_anonymous_desc         = { sizeof(oid_nt_anonymous_bytes),         (void *)oid_nt_anonymous_bytes };
static gss_OID_desc oid_nt_export_name_desc       = { sizeof(oid_nt_export_name_bytes),       (void *)oid_nt_export_name_bytes };
static gss_OID_desc oid_krb5_mech_desc            = { sizeof(oid_krb5_mech_bytes),            (void *)oid_krb5_mech_bytes };
static gss_OID_desc oid_krb5_old_mech_desc        = { sizeof(oid_krb5_old_mech_bytes),        (void *)oid_krb5_old_mech_bytes };
static gss_OID_desc oid_krb5_nt_princ_desc        = { sizeof(oid_krb5_nt_princ_bytes),        (void *)oid_krb5_nt_princ_bytes };
static gss_OID_desc oid_krb5_nt_princ_struct_desc = { sizeof(oid_krb5_nt_princ_struct_bytes), (void *)oid_krb5_nt_princ_struct_bytes };
static gss_OID_desc oid_spnego_mech_desc          = { sizeof(oid_spnego_mech_bytes),          (void *)oid_spnego_mech_bytes };
static gss_OID_desc oid_iakerb_mech_desc          = { sizeof(oid_iakerb_mech_bytes),          (void *)oid_iakerb_mech_bytes };

static gss_OID_desc krb5_mech_both_elems[3] = {
    { sizeof(oid_krb5_mech_bytes),     (void *)oid_krb5_mech_bytes },
    { sizeof(oid_krb5_old_mech_bytes), (void *)oid_krb5_old_mech_bytes },
    { sizeof(oid_krb5_ms_mech_bytes),  (void *)oid_krb5_ms_mech_bytes },
};

static gss_OID_set_desc krb5_mech_set_desc      = { 1, &oid_krb5_mech_desc };
static gss_OID_set_desc krb5_mech_set_old_desc  = { 1, &oid_krb5_old_mech_desc };
static gss_OID_set_desc krb5_mech_set_both_desc = { 3, krb5_mech_both_elems };

/* Exported OID pointer symbols (exact MIT krb5 / Apple Kerberos.framework ABI) */
gss_OID GSS_C_NT_USER_NAME           = &oid_nt_user_name_desc;
gss_OID GSS_C_NT_MACHINE_UID_NAME    = &oid_nt_machine_uid_desc;
gss_OID GSS_C_NT_STRING_UID_NAME     = &oid_nt_string_uid_desc;
gss_OID GSS_C_NT_HOSTBASED_SERVICE_X = &oid_nt_hostbased_x_desc;
gss_OID GSS_C_NT_HOSTBASED_SERVICE   = &oid_nt_hostbased_service_desc;
gss_OID GSS_C_NT_ANONYMOUS           = &oid_nt_anonymous_desc;
gss_OID GSS_C_NT_EXPORT_NAME         = &oid_nt_export_name_desc;

const gss_OID_desc * const GSS_KRB5_MECHANISM           = &oid_krb5_mech_desc;
const gss_OID_desc * const GSS_KRB5_NT_PRINCIPAL_NAME   = &oid_krb5_nt_princ_desc;
const gss_OID_desc * const GSS_KRB5_NT_USER_NAME        = &oid_nt_user_name_desc;
const gss_OID_desc * const GSS_KRB5_NT_MACHINE_UID_NAME = &oid_nt_machine_uid_desc;
const gss_OID_desc * const GSS_KRB5_NT_STRING_UID_NAME  = &oid_nt_string_uid_desc;

const gss_OID_desc * const gss_mech_krb5          = &oid_krb5_mech_desc;
const gss_OID_desc * const gss_mech_krb5_old      = &oid_krb5_old_mech_desc;
const gss_OID_set_desc * const gss_mech_set_krb5      = &krb5_mech_set_desc;
const gss_OID_set_desc * const gss_mech_set_krb5_old  = &krb5_mech_set_old_desc;
const gss_OID_set_desc * const gss_mech_set_krb5_both = &krb5_mech_set_both_desc;
const gss_OID_desc * const gss_nt_krb5_name       = &oid_krb5_nt_princ_desc;
const gss_OID_desc * const gss_nt_krb5_principal  = &oid_krb5_nt_princ_struct_desc;

gss_OID gss_nt_user_name        = &oid_nt_user_name_desc;
gss_OID gss_nt_machine_uid_name = &oid_nt_machine_uid_desc;
gss_OID gss_nt_string_uid_name  = &oid_nt_string_uid_desc;
gss_OID gss_nt_service_name_v2  = &oid_nt_hostbased_service_desc;
gss_OID gss_nt_service_name     = &oid_nt_hostbased_service_desc;
gss_OID gss_nt_exported_name    = &oid_nt_export_name_desc;

/* Internal name / cred / context structs */
struct gss_name_struct {
    uint32_t magic;
    char *value;
    size_t length;
    gss_OID_desc name_type;
    gss_OID_desc mech_type; /* set when canonicalized */
};

struct gss_cred_id_struct {
    uint32_t magic;
    gss_name_t name;
    gss_cred_usage_t usage;
    OM_uint32 lifetime;
};

struct gss_ctx_id_struct {
    uint32_t magic;
    gss_name_t target;
    gss_OID_desc mech;
    OM_uint32 flags;
    int established;
};

#define GSS_NAME_MAGIC 0x47534e4du
#define GSS_CRED_MAGIC 0x47534352u
#define GSS_CTX_MAGIC  0x47534358u

static int oid_eq(const gss_OID_desc *a, const gss_OID_desc *b) {
    if (!a || !b) return 0;
    if (a->length != b->length) return 0;
    if (a->length == 0) return 1;
    return memcmp(a->elements, b->elements, a->length) == 0;
}

static int oid_copy_into(gss_OID_desc *dst, const gss_OID_desc *src) {
    dst->length = 0;
    dst->elements = NULL;
    if (!src || src->length == 0 || !src->elements) return 1;
    dst->elements = malloc(src->length);
    if (!dst->elements) return 0;
    memcpy(dst->elements, src->elements, src->length);
    dst->length = src->length;
    return 1;
}

static gss_OID static_oid_for(const gss_OID_desc *oid) {
    if (!oid || !oid->length) return GSS_C_NO_OID;
    if (oid_eq(oid, &oid_nt_user_name_desc)) return GSS_C_NT_USER_NAME;
    if (oid_eq(oid, &oid_nt_machine_uid_desc)) return GSS_C_NT_MACHINE_UID_NAME;
    if (oid_eq(oid, &oid_nt_string_uid_desc)) return GSS_C_NT_STRING_UID_NAME;
    if (oid_eq(oid, &oid_nt_hostbased_service_desc)) return GSS_C_NT_HOSTBASED_SERVICE;
    if (oid_eq(oid, &oid_nt_hostbased_x_desc)) return GSS_C_NT_HOSTBASED_SERVICE_X;
    if (oid_eq(oid, &oid_nt_anonymous_desc)) return GSS_C_NT_ANONYMOUS;
    if (oid_eq(oid, &oid_nt_export_name_desc)) return GSS_C_NT_EXPORT_NAME;
    if (oid_eq(oid, &oid_krb5_nt_princ_desc)) return (gss_OID)&oid_krb5_nt_princ_desc;
    if (oid_eq(oid, &oid_krb5_mech_desc)) return (gss_OID)&oid_krb5_mech_desc;
    if (oid_eq(oid, &oid_spnego_mech_desc)) return (gss_OID)&oid_spnego_mech_desc;
    return GSS_C_NO_OID;
}

static int is_supported_name_type(const gss_OID_desc *nt) {
    if (!nt || nt == GSS_C_NO_OID) return 1;
    return oid_eq(nt, &oid_nt_user_name_desc) ||
           oid_eq(nt, &oid_nt_machine_uid_desc) ||
           oid_eq(nt, &oid_nt_string_uid_desc) ||
           oid_eq(nt, &oid_nt_hostbased_service_desc) ||
           oid_eq(nt, &oid_nt_hostbased_x_desc) ||
           oid_eq(nt, &oid_nt_anonymous_desc) ||
           oid_eq(nt, &oid_nt_export_name_desc) ||
           oid_eq(nt, &oid_krb5_nt_princ_desc);
}

static int is_supported_mech(const gss_OID_desc *mech) {
    if (!mech || mech == GSS_C_NO_OID) return 1;
    return oid_eq(mech, &oid_krb5_mech_desc) ||
           oid_eq(mech, &oid_krb5_old_mech_desc) ||
           oid_eq(mech, &oid_spnego_mech_desc) ||
           oid_eq(mech, &oid_iakerb_mech_desc);
}

static OM_uint32 set_buf_str(gss_buffer_t out, const char *s) {
    if (!out) return GSS_S_CALL_INACCESSIBLE_WRITE;
    size_t len = strlen(s);
    char *p = (char *)malloc(len + 1);
    if (!p) {
        out->length = 0;
        out->value = NULL;
        return GSS_S_FAILURE;
    }
    memcpy(p, s, len + 1);
    out->length = len;
    out->value = p;
    return GSS_S_COMPLETE;
}

/* Buffer & OID set lifecycle */

OM_uint32 gss_release_buffer(OM_uint32 *minor_status, gss_buffer_t buffer) {
    if (minor_status) *minor_status = 0;
    if (buffer) {
        free(buffer->value);
        buffer->value = NULL;
        buffer->length = 0;
    }
    return GSS_S_COMPLETE;
}

OM_uint32 gss_release_oid(OM_uint32 *minor_status, gss_OID *oid) {
    if (minor_status) *minor_status = 0;
    if (!oid || !*oid) return GSS_S_COMPLETE;
    /* Do not free static OIDs */
    if (static_oid_for(*oid) != *oid) {
        free((*oid)->elements);
        free(*oid);
    }
    *oid = GSS_C_NO_OID;
    return GSS_S_COMPLETE;
}

OM_uint32 gss_create_empty_oid_set(OM_uint32 *minor_status, gss_OID_set *oid_set) {
    if (minor_status) *minor_status = 0;
    if (!oid_set) return GSS_S_CALL_INACCESSIBLE_WRITE;
    gss_OID_set s = (gss_OID_set)calloc(1, sizeof(gss_OID_set_desc));
    if (!s) return GSS_S_FAILURE;
    *oid_set = s;
    return GSS_S_COMPLETE;
}

OM_uint32 gss_add_oid_set_member(OM_uint32 *minor_status, gss_OID member_oid, gss_OID_set *oid_set) {
    if (minor_status) *minor_status = 0;
    if (!member_oid || !member_oid->elements || member_oid->length == 0)
        return GSS_S_CALL_INACCESSIBLE_READ;
    if (!oid_set || !*oid_set) return GSS_S_CALL_INACCESSIBLE_WRITE;
    gss_OID_set s = *oid_set;
    for (size_t i = 0; i < s->count; i++) {
        if (oid_eq(&s->elements[i], member_oid)) return GSS_S_COMPLETE;
    }
    gss_OID_desc *nelems = (gss_OID_desc *)realloc(s->elements, (s->count + 1) * sizeof(gss_OID_desc));
    if (!nelems) return GSS_S_FAILURE;
    s->elements = nelems;
    if (!oid_copy_into(&s->elements[s->count], member_oid)) return GSS_S_FAILURE;
    s->count++;
    return GSS_S_COMPLETE;
}

OM_uint32 gss_test_oid_set_member(OM_uint32 *minor_status, gss_OID member, gss_OID_set set, int *present) {
    if (minor_status) *minor_status = 0;
    if (!present) return GSS_S_CALL_INACCESSIBLE_WRITE;
    *present = 0;
    if (!member || !set) return GSS_S_COMPLETE;
    for (size_t i = 0; i < set->count; i++) {
        if (oid_eq(&set->elements[i], member)) {
            *present = 1;
            break;
        }
    }
    return GSS_S_COMPLETE;
}

OM_uint32 gss_release_oid_set(OM_uint32 *minor_status, gss_OID_set *set) {
    if (minor_status) *minor_status = 0;
    if (!set || !*set) return GSS_S_COMPLETE;
    gss_OID_set s = *set;
    if (s != &krb5_mech_set_desc && s != &krb5_mech_set_old_desc && s != &krb5_mech_set_both_desc) {
        for (size_t i = 0; i < s->count; i++) {
            free(s->elements[i].elements);
        }
        free(s->elements);
        free(s);
    }
    *set = GSS_C_NO_OID_SET;
    return GSS_S_COMPLETE;
}

OM_uint32 gss_indicate_mechs(OM_uint32 *minor_status, gss_OID_set *mech_set) {
    if (minor_status) *minor_status = 0;
    if (!mech_set) return GSS_S_CALL_INACCESSIBLE_WRITE;
    OM_uint32 maj = gss_create_empty_oid_set(minor_status, mech_set);
    if (maj != GSS_S_COMPLETE) return maj;
    const gss_OID_desc *mechs[] = {
        &oid_krb5_mech_desc,
        &oid_spnego_mech_desc,
        &oid_iakerb_mech_desc,
    };
    for (size_t i = 0; i < sizeof(mechs) / sizeof(mechs[0]); i++) {
        maj = gss_add_oid_set_member(minor_status, (gss_OID)mechs[i], mech_set);
        if (maj != GSS_S_COMPLETE) {
            gss_release_oid_set(minor_status, mech_set);
            return maj;
        }
    }
    return GSS_S_COMPLETE;
}

OM_uint32 gss_oid_to_str(OM_uint32 *minor_status, gss_OID oid, gss_buffer_t oid_str) {
    if (minor_status) *minor_status = 0;
    if (!oid || !oid->elements || oid->length == 0) return GSS_S_CALL_INACCESSIBLE_READ;
    if (!oid_str) return GSS_S_CALL_INACCESSIBLE_WRITE;
    const uint8_t *p = (const uint8_t *)oid->elements;
    size_t len = oid->length;
    char buf[512];
    size_t pos = 0;
    unsigned int first = p[0];
    unsigned int arc0 = first / 40;
    unsigned int arc1 = first % 40;
    if (arc0 > 2) { arc0 = 2; arc1 = first - 80; }
    pos += (size_t)snprintf(buf + pos, sizeof(buf) - pos, "{ %u %u", arc0, arc1);
    size_t i = 1;
    while (i < len && pos + 16 < sizeof(buf)) {
        unsigned long val = 0;
        while (i < len) {
            uint8_t b = p[i++];
            val = (val << 7) | (b & 0x7fu);
            if ((b & 0x80u) == 0) break;
        }
        pos += (size_t)snprintf(buf + pos, sizeof(buf) - pos, " %lu", val);
    }
    snprintf(buf + pos, sizeof(buf) - pos, " }");
    return set_buf_str(oid_str, buf);
}

OM_uint32 gss_str_to_oid(OM_uint32 *minor_status, gss_buffer_t oid_str, gss_OID *oid) {
    if (minor_status) *minor_status = 0;
    if (!oid_str || !oid_str->value || oid_str->length == 0) return GSS_S_CALL_INACCESSIBLE_READ;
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
    if (!out->elements) { free(out); return GSS_S_FAILURE; }
    memcpy(out->elements, der, dlen);
    out->length = (OM_uint32)dlen;
    *oid = out;
    return GSS_S_COMPLETE;
}

/* Name handling */

OM_uint32 gss_import_name(OM_uint32 *minor_status, gss_buffer_t input_name_buffer,
                          gss_OID input_name_type, gss_name_t *output_name) {
    if (minor_status) *minor_status = 0;
    if (!output_name) return GSS_S_CALL_INACCESSIBLE_WRITE;
    *output_name = GSS_C_NO_NAME;
    if (!input_name_buffer || !input_name_buffer->value)
        return GSS_S_CALL_INACCESSIBLE_READ;
    if (!is_supported_name_type(input_name_type))
        return GSS_S_BAD_NAMETYPE;

    const gss_OID_desc *eff_type = input_name_type ? input_name_type : &oid_nt_user_name_desc;
    const uint8_t *raw = (const uint8_t *)input_name_buffer->value;
    size_t raw_len = input_name_buffer->length;

    /* RFC 2743 §3.2 Exported Name Token */
    if (oid_eq(eff_type, &oid_nt_export_name_desc)) {
        if (raw_len < 10 || raw[0] != 0x04 || raw[1] != 0x01)
            return GSS_S_BAD_NAME;
        uint16_t mech_tok_len = (uint16_t)((raw[2] << 8) | raw[3]);
        if (4u + mech_tok_len + 4u > raw_len) return GSS_S_BAD_NAME;
        size_t off = 4u + mech_tok_len;
        uint32_t name_len = ((uint32_t)raw[off] << 24) | ((uint32_t)raw[off+1] << 16) |
                            ((uint32_t)raw[off+2] << 8) | (uint32_t)raw[off+3];
        off += 4;
        if (off + name_len > raw_len) return GSS_S_BAD_NAME;
        raw = raw + off;
        raw_len = name_len;
        eff_type = &oid_krb5_nt_princ_desc;
    } else if (oid_eq(eff_type, &oid_nt_machine_uid_desc)) {
        if (raw_len != sizeof(uid_t)) return GSS_S_BAD_NAME;
        uid_t uid;
        memcpy(&uid, raw, sizeof(uid_t));
        struct passwd *pw = getpwuid(uid);
        char ubuf[64];
        const char *uname = pw ? pw->pw_name : (snprintf(ubuf, sizeof(ubuf), "%u", (unsigned)uid), ubuf);
        struct gss_name_struct *n = (struct gss_name_struct *)calloc(1, sizeof(*n));
        if (!n) return GSS_S_FAILURE;
        n->magic = GSS_NAME_MAGIC;
        n->length = strlen(uname);
        n->value = (char *)malloc(n->length + 1);
        if (!n->value) { free(n); return GSS_S_FAILURE; }
        memcpy(n->value, uname, n->length + 1);
        oid_copy_into(&n->name_type, &oid_nt_user_name_desc);
        *output_name = n;
        return GSS_S_COMPLETE;
    } else if (raw_len == 0 && !oid_eq(eff_type, &oid_nt_anonymous_desc)) {
        return GSS_S_BAD_NAME;
    }

    struct gss_name_struct *n = (struct gss_name_struct *)calloc(1, sizeof(*n));
    if (!n) return GSS_S_FAILURE;
    n->magic = GSS_NAME_MAGIC;
    n->length = raw_len;
    n->value = (char *)malloc(raw_len + 1);
    if (!n->value) { free(n); return GSS_S_FAILURE; }
    if (raw_len) memcpy(n->value, raw, raw_len);
    n->value[raw_len] = '\0';
    if (!oid_copy_into(&n->name_type, eff_type)) {
        free(n->value);
        free(n);
        return GSS_S_FAILURE;
    }
    *output_name = n;
    return GSS_S_COMPLETE;
}

OM_uint32 gss_display_name(OM_uint32 *minor_status, gss_name_t input_name,
                           gss_buffer_t output_name_buffer, gss_OID *output_name_type) {
    if (minor_status) *minor_status = 0;
    if (!input_name || input_name->magic != GSS_NAME_MAGIC) return GSS_S_BAD_NAME;
    if (!output_name_buffer) return GSS_S_CALL_INACCESSIBLE_WRITE;
    char *copy = (char *)malloc(input_name->length + 1);
    if (!copy) return GSS_S_FAILURE;
    if (input_name->length) memcpy(copy, input_name->value, input_name->length);
    copy[input_name->length] = '\0';
    output_name_buffer->length = input_name->length;
    output_name_buffer->value = copy;
    if (output_name_type) {
        gss_OID s = static_oid_for(&input_name->name_type);
        *output_name_type = s ? s : &input_name->name_type;
    }
    return GSS_S_COMPLETE;
}

OM_uint32 gss_compare_name(OM_uint32 *minor_status, gss_name_t name1, gss_name_t name2, int *name_equal) {
    if (minor_status) *minor_status = 0;
    if (!name_equal) return GSS_S_CALL_INACCESSIBLE_WRITE;
    *name_equal = 0;
    if (!name1 || name1->magic != GSS_NAME_MAGIC || !name2 || name2->magic != GSS_NAME_MAGIC)
        return GSS_S_BAD_NAME;
    if (oid_eq(&name1->name_type, &oid_nt_anonymous_desc) ||
        oid_eq(&name2->name_type, &oid_nt_anonymous_desc)) {
        *name_equal = 0;
        return GSS_S_COMPLETE;
    }
    if (name1->length == name2->length &&
        (name1->length == 0 || memcmp(name1->value, name2->value, name1->length) == 0)) {
        *name_equal = 1;
    }
    return GSS_S_COMPLETE;
}

OM_uint32 gss_duplicate_name(OM_uint32 *minor_status, const gss_name_t src_name, gss_name_t *dest_name) {
    if (minor_status) *minor_status = 0;
    if (!dest_name) return GSS_S_CALL_INACCESSIBLE_WRITE;
    *dest_name = GSS_C_NO_NAME;
    if (!src_name || src_name->magic != GSS_NAME_MAGIC) return GSS_S_BAD_NAME;
    struct gss_name_struct *n = (struct gss_name_struct *)calloc(1, sizeof(*n));
    if (!n) return GSS_S_FAILURE;
    n->magic = GSS_NAME_MAGIC;
    n->length = src_name->length;
    n->value = (char *)malloc(n->length + 1);
    if (!n->value) { free(n); return GSS_S_FAILURE; }
    if (n->length) memcpy(n->value, src_name->value, n->length);
    n->value[n->length] = '\0';
    oid_copy_into(&n->name_type, &src_name->name_type);
    oid_copy_into(&n->mech_type, &src_name->mech_type);
    *dest_name = n;
    return GSS_S_COMPLETE;
}

OM_uint32 gss_canonicalize_name(OM_uint32 *minor_status, const gss_name_t input_name,
                                const gss_OID mech_type, gss_name_t *output_name) {
    if (minor_status) *minor_status = 0;
    if (!output_name) return GSS_S_CALL_INACCESSIBLE_WRITE;
    *output_name = GSS_C_NO_NAME;
    if (!input_name || input_name->magic != GSS_NAME_MAGIC) return GSS_S_BAD_NAME;
    if (!is_supported_mech(mech_type)) return GSS_S_BAD_MECH;
    OM_uint32 maj = gss_duplicate_name(minor_status, input_name, output_name);
    if (maj != GSS_S_COMPLETE) return maj;
    const gss_OID_desc *m = mech_type ? mech_type : &oid_krb5_mech_desc;
    free((*output_name)->mech_type.elements);
    oid_copy_into(&(*output_name)->mech_type, m);
    return GSS_S_COMPLETE;
}

OM_uint32 gss_export_name(OM_uint32 *minor_status, const gss_name_t input_name, gss_buffer_t exported_name) {
    if (minor_status) *minor_status = 0;
    if (!exported_name) return GSS_S_CALL_INACCESSIBLE_WRITE;
    exported_name->length = 0;
    exported_name->value = NULL;
    if (!input_name || input_name->magic != GSS_NAME_MAGIC) return GSS_S_BAD_NAME;
    const gss_OID_desc *m = input_name->mech_type.length ? &input_name->mech_type : &oid_krb5_mech_desc;
    /* RFC 2743 §3.2: 0x04 0x01 | mech_oid_der_len(2) | 0x06 oid_len oid_bytes | name_len(4) | name */
    uint16_t mech_der_len = (uint16_t)(2 + m->length);
    size_t total = 4 + mech_der_len + 4 + input_name->length;
    uint8_t *buf = (uint8_t *)malloc(total);
    if (!buf) return GSS_S_FAILURE;
    size_t pos = 0;
    buf[pos++] = 0x04;
    buf[pos++] = 0x01;
    buf[pos++] = (uint8_t)(mech_der_len >> 8);
    buf[pos++] = (uint8_t)(mech_der_len & 0xff);
    buf[pos++] = 0x06;
    buf[pos++] = (uint8_t)m->length;
    memcpy(buf + pos, m->elements, m->length);
    pos += m->length;
    uint32_t nl = (uint32_t)input_name->length;
    buf[pos++] = (uint8_t)(nl >> 24);
    buf[pos++] = (uint8_t)(nl >> 16);
    buf[pos++] = (uint8_t)(nl >> 8);
    buf[pos++] = (uint8_t)(nl & 0xff);
    if (nl) memcpy(buf + pos, input_name->value, nl);
    exported_name->length = total;
    exported_name->value = buf;
    return GSS_S_COMPLETE;
}

OM_uint32 gss_release_name(OM_uint32 *minor_status, gss_name_t *input_name) {
    if (minor_status) *minor_status = 0;
    if (input_name && *input_name) {
        struct gss_name_struct *n = *input_name;
        if (n->magic == GSS_NAME_MAGIC) {
            n->magic = 0;
            free(n->value);
            free(n->name_type.elements);
            free(n->mech_type.elements);
            free(n);
        }
        *input_name = GSS_C_NO_NAME;
    }
    return GSS_S_COMPLETE;
}

OM_uint32 gss_inquire_names_for_mech(OM_uint32 *minor_status, gss_OID mechanism, gss_OID_set *name_types) {
    if (minor_status) *minor_status = 0;
    if (!is_supported_mech(mechanism)) return GSS_S_BAD_MECH;
    OM_uint32 maj = gss_create_empty_oid_set(minor_status, name_types);
    if (maj != GSS_S_COMPLETE) return maj;
    gss_add_oid_set_member(minor_status, GSS_C_NT_USER_NAME, name_types);
    gss_add_oid_set_member(minor_status, GSS_C_NT_HOSTBASED_SERVICE, name_types);
    gss_add_oid_set_member(minor_status, (gss_OID)GSS_KRB5_NT_PRINCIPAL_NAME, name_types);
    gss_add_oid_set_member(minor_status, GSS_C_NT_EXPORT_NAME, name_types);
    return GSS_S_COMPLETE;
}

OM_uint32 gss_inquire_mechs_for_name(OM_uint32 *minor_status, const gss_name_t input_name, gss_OID_set *mech_types) {
    if (minor_status) *minor_status = 0;
    if (!input_name || input_name->magic != GSS_NAME_MAGIC) return GSS_S_BAD_NAME;
    return gss_indicate_mechs(minor_status, mech_types);
}

/* Status display (RFC 2744) */

OM_uint32 gss_display_status(OM_uint32 *minor_status, OM_uint32 status_value, int status_type,
                             gss_OID mech_type, OM_uint32 *message_context, gss_buffer_t status_string) {
    (void)mech_type;
    if (minor_status) *minor_status = 0;
    if (!status_string) return GSS_S_CALL_INACCESSIBLE_WRITE;
    if (message_context) *message_context = 0;

    if (status_type == GSS_C_MECH_CODE) {
        const char *m = error_message((errcode_t)(int32_t)status_value);
        return set_buf_str(status_string, m ? m : "Unknown mechanism error");
    }
    if (status_type != GSS_C_GSS_CODE) {
        return GSS_S_BAD_STATUS;
    }

    const char *msg = NULL;
    OM_uint32 routine = status_value & 0x00ff0000u;
    OM_uint32 calling = status_value & 0xff000000u;

    if (calling == GSS_S_CALL_INACCESSIBLE_READ) msg = "A required input parameter could not be read";
    else if (calling == GSS_S_CALL_INACCESSIBLE_WRITE) msg = "A required output parameter could not be written";
    else if (calling == GSS_S_CALL_BAD_STRUCTURE) msg = "A parameter was malformed";
    else switch (routine) {
        case 0: msg = "The routine completed successfully"; break;
        case GSS_S_BAD_MECH: msg = "An unsupported mechanism was requested"; break;
        case GSS_S_BAD_NAME: msg = "An invalid name was supplied"; break;
        case GSS_S_BAD_NAMETYPE: msg = "A supplied name was of an unsupported type"; break;
        case GSS_S_BAD_BINDINGS: msg = "Incorrect channel bindings were supplied"; break;
        case GSS_S_BAD_STATUS: msg = "An invalid status code was supplied"; break;
        case GSS_S_BAD_SIG: msg = "A token had an invalid Message Integrity Check (MIC)"; break;
        case GSS_S_NO_CRED: msg = "No credentials were supplied, or the credentials were unavailable or inaccessible"; break;
        case GSS_S_NO_CONTEXT: msg = "No context has been established"; break;
        case GSS_S_DEFECTIVE_TOKEN: msg = "A token was invalid"; break;
        case GSS_S_DEFECTIVE_CREDENTIAL: msg = "A credential was invalid"; break;
        case GSS_S_CREDENTIALS_EXPIRED: msg = "The referenced credentials have expired"; break;
        case GSS_S_CONTEXT_EXPIRED: msg = "The context has expired"; break;
        case GSS_S_FAILURE: msg = "Miscellaneous failure"; break;
        case GSS_S_BAD_QOP: msg = "The quality-of-protection requested could not be provided"; break;
        case GSS_S_UNAUTHORIZED: msg = "The operation is forbidden by the local security policy"; break;
        case GSS_S_UNAVAILABLE: msg = "The operation or option is not available"; break;
        case GSS_S_DUPLICATE_ELEMENT: msg = "The requested credential element already exists"; break;
        case GSS_S_NAME_NOT_MN: msg = "The provided name was not a mechanism name"; break;
        default: msg = "Unknown GSS-API status code"; break;
    }
    return set_buf_str(status_string, msg);
}

/* Credentials & Security Contexts (clean RFC 2744 returns when no KDC ticket is present) */

OM_uint32 gss_acquire_cred(OM_uint32 *minor_status, gss_name_t desired_name, OM_uint32 time_req,
                           gss_OID_set desired_mechs, gss_cred_usage_t cred_usage,
                           gss_cred_id_t *output_cred_handle, gss_OID_set *actual_mechs, OM_uint32 *time_rec) {
    (void)desired_name; (void)time_req; (void)desired_mechs; (void)cred_usage;
    if (output_cred_handle) *output_cred_handle = GSS_C_NO_CREDENTIAL;
    if (actual_mechs) *actual_mechs = GSS_C_NO_OID_SET;
    if (time_rec) *time_rec = 0;
    if (minor_status) *minor_status = (OM_uint32)KRB5_FCC_NOFILE;
    return GSS_S_NO_CRED;
}

OM_uint32 gss_add_cred(OM_uint32 *minor_status, gss_cred_id_t input_cred_handle, gss_name_t desired_name,
                       gss_OID desired_mech, gss_cred_usage_t cred_usage, OM_uint32 initiator_time_req,
                       OM_uint32 acceptor_time_req, gss_cred_id_t *output_cred_handle,
                       gss_OID_set *actual_mechs, OM_uint32 *initiator_time_rec, OM_uint32 *acceptor_time_rec) {
    (void)input_cred_handle; (void)desired_name; (void)desired_mech; (void)cred_usage;
    (void)initiator_time_req; (void)acceptor_time_req;
    if (output_cred_handle) *output_cred_handle = GSS_C_NO_CREDENTIAL;
    if (actual_mechs) *actual_mechs = GSS_C_NO_OID_SET;
    if (initiator_time_rec) *initiator_time_rec = 0;
    if (acceptor_time_rec) *acceptor_time_rec = 0;
    if (minor_status) *minor_status = (OM_uint32)KRB5_FCC_NOFILE;
    return GSS_S_NO_CRED;
}

OM_uint32 gss_release_cred(OM_uint32 *minor_status, gss_cred_id_t *cred_handle) {
    if (minor_status) *minor_status = 0;
    if (cred_handle && *cred_handle) {
        struct gss_cred_id_struct *c = *cred_handle;
        if (c->magic == GSS_CRED_MAGIC) {
            c->magic = 0;
            if (c->name) gss_release_name(minor_status, &c->name);
            free(c);
        }
        *cred_handle = GSS_C_NO_CREDENTIAL;
    }
    return GSS_S_COMPLETE;
}

OM_uint32 gss_inquire_cred(OM_uint32 *minor_status, gss_cred_id_t cred_handle, gss_name_t *name,
                           OM_uint32 *lifetime, gss_cred_usage_t *cred_usage, gss_OID_set *mechanisms) {
    if (name) *name = GSS_C_NO_NAME;
    if (lifetime) *lifetime = 0;
    if (cred_usage) *cred_usage = GSS_C_INITIATE;
    if (mechanisms) *mechanisms = GSS_C_NO_OID_SET;
    if (minor_status) *minor_status = (OM_uint32)KRB5_FCC_NOFILE;
    (void)cred_handle;
    return GSS_S_NO_CRED;
}

OM_uint32 gss_inquire_cred_by_mech(OM_uint32 *minor_status, gss_cred_id_t cred_handle, gss_OID mech_type,
                                   gss_name_t *name, OM_uint32 *initiator_lifetime,
                                   OM_uint32 *acceptor_lifetime, gss_cred_usage_t *cred_usage) {
    (void)cred_handle; (void)mech_type;
    if (name) *name = GSS_C_NO_NAME;
    if (initiator_lifetime) *initiator_lifetime = 0;
    if (acceptor_lifetime) *acceptor_lifetime = 0;
    if (cred_usage) *cred_usage = GSS_C_INITIATE;
    if (minor_status) *minor_status = (OM_uint32)KRB5_FCC_NOFILE;
    return GSS_S_NO_CRED;
}

OM_uint32 gss_init_sec_context(OM_uint32 *minor_status, gss_cred_id_t initiator_cred_handle,
                               gss_ctx_id_t *context_handle, gss_name_t target_name, gss_OID mech_type,
                               OM_uint32 req_flags, OM_uint32 time_req, gss_channel_bindings_t input_chan_bindings,
                               gss_buffer_t input_token, gss_OID *actual_mech_type, gss_buffer_t output_token,
                               OM_uint32 *ret_flags, OM_uint32 *time_rec) {
    (void)initiator_cred_handle; (void)req_flags; (void)time_req; (void)input_chan_bindings; (void)input_token;
    if (output_token) { output_token->length = 0; output_token->value = NULL; }
    if (actual_mech_type) *actual_mech_type = GSS_C_NO_OID;
    if (ret_flags) *ret_flags = 0;
    if (time_rec) *time_rec = 0;
    if (!context_handle) {
        if (minor_status) *minor_status = 0;
        return GSS_S_CALL_INACCESSIBLE_WRITE;
    }
    if (!target_name || target_name->magic != GSS_NAME_MAGIC) {
        if (minor_status) *minor_status = 0;
        return GSS_S_BAD_NAME;
    }
    if (!is_supported_mech(mech_type)) {
        if (minor_status) *minor_status = 0;
        return GSS_S_BAD_MECH;
    }
    /* Match host macOS when no KDC ticket is cached: GSS_S_FAILURE + KRB5_FCC_NOFILE */
    if (minor_status) *minor_status = (OM_uint32)KRB5_FCC_NOFILE;
    return GSS_S_FAILURE;
}

OM_uint32 gss_accept_sec_context(OM_uint32 *minor_status, gss_ctx_id_t *context_handle,
                                 gss_cred_id_t acceptor_cred_handle, gss_buffer_t input_token_buffer,
                                 gss_channel_bindings_t input_chan_bindings, gss_name_t *src_name,
                                 gss_OID *mech_type, gss_buffer_t output_token, OM_uint32 *ret_flags,
                                 OM_uint32 *time_rec, gss_cred_id_t *delegated_cred_handle) {
    (void)context_handle; (void)acceptor_cred_handle; (void)input_token_buffer; (void)input_chan_bindings;
    if (src_name) *src_name = GSS_C_NO_NAME;
    if (mech_type) *mech_type = GSS_C_NO_OID;
    if (output_token) { output_token->length = 0; output_token->value = NULL; }
    if (ret_flags) *ret_flags = 0;
    if (time_rec) *time_rec = 0;
    if (delegated_cred_handle) *delegated_cred_handle = GSS_C_NO_CREDENTIAL;
    if (minor_status) *minor_status = (OM_uint32)KRB5_FCC_NOFILE;
    return GSS_S_NO_CRED;
}

OM_uint32 gss_delete_sec_context(OM_uint32 *minor_status, gss_ctx_id_t *context_handle, gss_buffer_t output_token) {
    if (minor_status) *minor_status = 0;
    if (output_token) { output_token->length = 0; output_token->value = NULL; }
    if (context_handle && *context_handle) {
        struct gss_ctx_id_struct *c = *context_handle;
        if (c->magic == GSS_CTX_MAGIC) {
            c->magic = 0;
            if (c->target) gss_release_name(minor_status, &c->target);
            free(c->mech.elements);
            free(c);
        }
        *context_handle = GSS_C_NO_CONTEXT;
    }
    return GSS_S_COMPLETE;
}

OM_uint32 gss_inquire_context(OM_uint32 *minor_status, gss_ctx_id_t context_handle, gss_name_t *src_name,
                              gss_name_t *targ_name, OM_uint32 *lifetime_rec, gss_OID *mech_type,
                              OM_uint32 *ctx_flags, int *locally_initiated, int *open_ctx) {
    if (minor_status) *minor_status = 0;
    if (src_name) *src_name = GSS_C_NO_NAME;
    if (targ_name) *targ_name = GSS_C_NO_NAME;
    if (lifetime_rec) *lifetime_rec = 0;
    if (mech_type) *mech_type = GSS_C_NO_OID;
    if (ctx_flags) *ctx_flags = 0;
    if (locally_initiated) *locally_initiated = 0;
    if (open_ctx) *open_ctx = 0;
    if (!context_handle || context_handle->magic != GSS_CTX_MAGIC) return GSS_S_NO_CONTEXT;
    return GSS_S_COMPLETE;
}

OM_uint32 gss_context_time(OM_uint32 *minor_status, gss_ctx_id_t context_handle, OM_uint32 *time_rec) {
    if (minor_status) *minor_status = 0;
    if (time_rec) *time_rec = 0;
    if (!context_handle || context_handle->magic != GSS_CTX_MAGIC) return GSS_S_NO_CONTEXT;
    return GSS_S_CONTEXT_EXPIRED;
}

OM_uint32 gss_wrap(OM_uint32 *minor_status, gss_ctx_id_t context_handle, int conf_req_flag,
                   gss_qop_t qop_req, gss_buffer_t input_message_buffer, int *conf_state,
                   gss_buffer_t output_message_buffer) {
    (void)conf_req_flag; (void)qop_req; (void)input_message_buffer;
    if (minor_status) *minor_status = 0;
    if (conf_state) *conf_state = 0;
    if (output_message_buffer) { output_message_buffer->length = 0; output_message_buffer->value = NULL; }
    if (!context_handle || context_handle->magic != GSS_CTX_MAGIC) return GSS_S_NO_CONTEXT;
    return GSS_S_UNAVAILABLE;
}

OM_uint32 gss_unwrap(OM_uint32 *minor_status, gss_ctx_id_t context_handle, gss_buffer_t input_message_buffer,
                     gss_buffer_t output_message_buffer, int *conf_state, gss_qop_t *qop_state) {
    (void)input_message_buffer;
    if (minor_status) *minor_status = 0;
    if (conf_state) *conf_state = 0;
    if (qop_state) *qop_state = 0;
    if (output_message_buffer) { output_message_buffer->length = 0; output_message_buffer->value = NULL; }
    if (!context_handle || context_handle->magic != GSS_CTX_MAGIC) return GSS_S_NO_CONTEXT;
    return GSS_S_UNAVAILABLE;
}

OM_uint32 gss_get_mic(OM_uint32 *minor_status, gss_ctx_id_t context_handle, gss_qop_t qop_req,
                      gss_buffer_t message_buffer, gss_buffer_t message_token) {
    (void)qop_req; (void)message_buffer;
    if (minor_status) *minor_status = 0;
    if (message_token) { message_token->length = 0; message_token->value = NULL; }
    if (!context_handle || context_handle->magic != GSS_CTX_MAGIC) return GSS_S_NO_CONTEXT;
    return GSS_S_UNAVAILABLE;
}

OM_uint32 gss_verify_mic(OM_uint32 *minor_status, gss_ctx_id_t context_handle, gss_buffer_t message_buffer,
                         gss_buffer_t token_buffer, gss_qop_t *qop_state) {
    (void)message_buffer; (void)token_buffer;
    if (minor_status) *minor_status = 0;
    if (qop_state) *qop_state = 0;
    if (!context_handle || context_handle->magic != GSS_CTX_MAGIC) return GSS_S_NO_CONTEXT;
    return GSS_S_UNAVAILABLE;
}

OM_uint32 gss_wrap_size_limit(OM_uint32 *minor_status, gss_ctx_id_t context_handle, int conf_req_flag,
                              gss_qop_t qop_req, OM_uint32 req_output_size, OM_uint32 *max_input_size) {
    (void)conf_req_flag; (void)qop_req; (void)req_output_size;
    if (minor_status) *minor_status = 0;
    if (max_input_size) *max_input_size = 0;
    if (!context_handle || context_handle->magic != GSS_CTX_MAGIC) return GSS_S_NO_CONTEXT;
    return GSS_S_UNAVAILABLE;
}

OM_uint32 gss_process_context_token(OM_uint32 *minor_status, gss_ctx_id_t context_handle, gss_buffer_t token_buffer) {
    (void)token_buffer;
    if (minor_status) *minor_status = 0;
    if (!context_handle || context_handle->magic != GSS_CTX_MAGIC) return GSS_S_NO_CONTEXT;
    return GSS_S_DEFECTIVE_TOKEN;
}

OM_uint32 gss_export_sec_context(OM_uint32 *minor_status, gss_ctx_id_t *context_handle, gss_buffer_t interprocess_token) {
    if (minor_status) *minor_status = 0;
    if (interprocess_token) { interprocess_token->length = 0; interprocess_token->value = NULL; }
    if (!context_handle || !*context_handle || (*context_handle)->magic != GSS_CTX_MAGIC) return GSS_S_NO_CONTEXT;
    return GSS_S_UNAVAILABLE;
}

OM_uint32 gss_import_sec_context(OM_uint32 *minor_status, gss_buffer_t interprocess_token, gss_ctx_id_t *context_handle) {
    (void)interprocess_token;
    if (minor_status) *minor_status = 0;
    if (context_handle) *context_handle = GSS_C_NO_CONTEXT;
    return GSS_S_DEFECTIVE_TOKEN;
}

OM_uint32 gss_sign(OM_uint32 *minor_status, gss_ctx_id_t context_handle, int qop_req,
                   gss_buffer_t message_buffer, gss_buffer_t msg_token) {
    return gss_get_mic(minor_status, context_handle, (gss_qop_t)qop_req, message_buffer, msg_token);
}

OM_uint32 gss_verify(OM_uint32 *minor_status, gss_ctx_id_t context_handle, gss_buffer_t message_buffer,
                     gss_buffer_t token_buffer, int *qop_state) {
    gss_qop_t q = 0;
    OM_uint32 r = gss_verify_mic(minor_status, context_handle, message_buffer, token_buffer, &q);
    if (qop_state) *qop_state = (int)q;
    return r;
}

OM_uint32 gss_seal(OM_uint32 *minor_status, gss_ctx_id_t context_handle, int conf_req_flag, int qop_req,
                   gss_buffer_t input_message_buffer, int *conf_state, gss_buffer_t output_message_buffer) {
    return gss_wrap(minor_status, context_handle, conf_req_flag, (gss_qop_t)qop_req,
                    input_message_buffer, conf_state, output_message_buffer);
}

OM_uint32 gss_unseal(OM_uint32 *minor_status, gss_ctx_id_t context_handle, gss_buffer_t input_message_buffer,
                     gss_buffer_t output_message_buffer, int *conf_state, int *qop_state) {
    gss_qop_t q = 0;
    OM_uint32 r = gss_unwrap(minor_status, context_handle, input_message_buffer, output_message_buffer, conf_state, &q);
    if (qop_state) *qop_state = (int)q;
    return r;
}
