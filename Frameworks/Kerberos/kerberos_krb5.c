/* SPDX-License-Identifier: MPL-2.0 */
#include "krb5.h"
#include "com_err.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>

#define KRB5_CTX_MAGIC   0x4b354358u
#define KRB5_PRINC_MAGIC 0x4b355052u
#define KRB5_CC_MAGIC    0x4b354343u

struct _krb5_context {
    uint32_t magic;
    char *default_realm;
    char *default_cc_name;
    char *err_msg;
    krb5_error_code err_code;
};

struct _krb5_ccache {
    uint32_t magic;
    char *type;
    char *name;
    krb5_principal princ;
};

static char *dup_str(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    char *p = (char *)malloc(n + 1);
    if (p) memcpy(p, s, n + 1);
    return p;
}

/* com_err */

const char *error_message(errcode_t code) {
    switch ((long)code) {
        case 0: return "No error";
        case KRB5_FCC_NOFILE: return "No credentials cache found";
        case KRB5_CC_NOTFOUND: return "Matching credential not found";
        case KRB5_CC_END: return "End of credential cache reached";
        case KRB5_CONFIG_NODEFREALM: return "Configuration file does not specify default realm";
        case KRB5_PARSE_MALFORMED: return "Malformed representation of principal";
        case KRB5_REALM_UNKNOWN: return "Cannot resolve network address for KDC in requested realm";
        default: {
            if (code > 0 && code < 128) return strerror((int)code);
            return "Kerberos error";
        }
    }
}

void com_err_va(const char *whoami, errcode_t code, const char *fmt, va_list ap) {
    if (whoami) fprintf(stderr, "%s: ", whoami);
    if (code) fprintf(stderr, "%s ", error_message(code));
    if (fmt) vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
}

void com_err(const char *whoami, errcode_t code, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    com_err_va(whoami, code, fmt, ap);
    va_end(ap);
}

/* Context lifecycle */

krb5_error_code krb5_init_context(krb5_context *context) {
    if (!context) return EINVAL;
    struct _krb5_context *ctx = (struct _krb5_context *)calloc(1, sizeof(*ctx));
    if (!ctx) return ENOMEM;
    ctx->magic = KRB5_CTX_MAGIC;
    const char *cc = getenv("KRB5CCNAME");
    if (cc && cc[0]) {
        ctx->default_cc_name = dup_str(cc);
    } else {
        char buf[128];
        snprintf(buf, sizeof(buf), "FILE:/tmp/krb5cc_%u", (unsigned)getuid());
        ctx->default_cc_name = dup_str(buf);
    }
    *context = ctx;
    return 0;
}

krb5_error_code krb5_init_secure_context(krb5_context *context) {
    return krb5_init_context(context);
}

void krb5_free_context(krb5_context context) {
    if (!context || context->magic != KRB5_CTX_MAGIC) return;
    context->magic = 0;
    free(context->default_realm);
    free(context->default_cc_name);
    free(context->err_msg);
    free(context);
}

krb5_error_code krb5_set_default_realm(krb5_context context, const char *lrealm) {
    if (!context || context->magic != KRB5_CTX_MAGIC) return EINVAL;
    free(context->default_realm);
    context->default_realm = lrealm ? dup_str(lrealm) : NULL;
    return 0;
}

krb5_error_code krb5_get_default_realm(krb5_context context, char **lrealm) {
    if (!context || context->magic != KRB5_CTX_MAGIC || !lrealm) return EINVAL;
    if (!context->default_realm) {
        *lrealm = NULL;
        return KRB5_CONFIG_NODEFREALM;
    }
    *lrealm = dup_str(context->default_realm);
    return *lrealm ? 0 : ENOMEM;
}

void krb5_free_default_realm(krb5_context context, char *lrealm) {
    (void)context;
    free(lrealm);
}

const char *krb5_get_error_message(krb5_context ctx, krb5_error_code code) {
    if (ctx && ctx->magic == KRB5_CTX_MAGIC && ctx->err_msg && ctx->err_code == code) {
        return dup_str(ctx->err_msg);
    }
    return dup_str(error_message((errcode_t)code));
}

void krb5_free_error_message(krb5_context ctx, const char *msg) {
    (void)ctx;
    free((void *)msg);
}

void krb5_clear_error_message(krb5_context ctx) {
    if (!ctx || ctx->magic != KRB5_CTX_MAGIC) return;
    free(ctx->err_msg);
    ctx->err_msg = NULL;
    ctx->err_code = 0;
}

void krb5_set_error_message(krb5_context ctx, krb5_error_code code, const char *fmt, ...) {
    if (!ctx || ctx->magic != KRB5_CTX_MAGIC || !fmt) return;
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    free(ctx->err_msg);
    ctx->err_msg = dup_str(buf);
    ctx->err_code = code;
}

/* Principal parsing / unparsing */

krb5_error_code krb5_parse_name_flags(krb5_context context, const char *name, int flags, krb5_principal *nprincipal) {
    (void)flags;
    if (!nprincipal) return EINVAL;
    *nprincipal = NULL;
    if (!name || !name[0]) return KRB5_PARSE_MALFORMED;

    const char *at = strchr(name, '@');
    const char *realm = NULL;
    size_t body_len = 0;
    if (at) {
        body_len = (size_t)(at - name);
        realm = at + 1;
        if (!realm[0]) return KRB5_PARSE_MALFORMED;
    } else {
        body_len = strlen(name);
        if (context && context->magic == KRB5_CTX_MAGIC && context->default_realm) {
            realm = context->default_realm;
        } else {
            realm = "LOCAL";
        }
    }
    if (body_len == 0) return KRB5_PARSE_MALFORMED;

    /* Split body on '/' */
    int ncomp = 1;
    for (size_t i = 0; i < body_len; i++) {
        if (name[i] == '/') ncomp++;
    }

    krb5_principal p = (krb5_principal)calloc(1, sizeof(krb5_principal_data));
    if (!p) return ENOMEM;
    p->magic = KRB5_PRINC_MAGIC;
    p->type = KRB5_NT_PRINCIPAL;
    p->realm.data = dup_str(realm);
    p->realm.length = (unsigned int)strlen(realm);
    p->data = (krb5_data *)calloc((size_t)ncomp, sizeof(krb5_data));
    if (!p->realm.data || !p->data) {
        krb5_free_principal(context, p);
        return ENOMEM;
    }
    p->length = ncomp;

    const char *cur = name;
    const char *end = name + body_len;
    for (int i = 0; i < ncomp; i++) {
        const char *slash = (const char *)memchr(cur, '/', (size_t)(end - cur));
        size_t clen = slash ? (size_t)(slash - cur) : (size_t)(end - cur);
        p->data[i].data = (char *)malloc(clen + 1);
        if (!p->data[i].data) {
            krb5_free_principal(context, p);
            return ENOMEM;
        }
        if (clen) memcpy(p->data[i].data, cur, clen);
        p->data[i].data[clen] = '\0';
        p->data[i].length = (unsigned int)clen;
        cur = slash ? slash + 1 : end;
    }
    *nprincipal = p;
    return 0;
}

krb5_error_code krb5_parse_name(krb5_context context, const char *name, krb5_principal *nprincipal) {
    return krb5_parse_name_flags(context, name, 0, nprincipal);
}

krb5_error_code krb5_unparse_name_ext(krb5_context context, krb5_const_principal principal,
                                      char **name, unsigned int *size) {
    (void)context;
    if (!principal || !name) return EINVAL;
    size_t total = 0;
    for (krb5_int32 i = 0; i < principal->length; i++) {
        if (i > 0) total += 1;
        total += principal->data[i].length;
    }
    if (principal->realm.length > 0) total += 1 + principal->realm.length;
    char *out = (char *)malloc(total + 1);
    if (!out) return ENOMEM;
    size_t pos = 0;
    for (krb5_int32 i = 0; i < principal->length; i++) {
        if (i > 0) out[pos++] = '/';
        if (principal->data[i].length) {
            memcpy(out + pos, principal->data[i].data, principal->data[i].length);
            pos += principal->data[i].length;
        }
    }
    if (principal->realm.length > 0) {
        out[pos++] = '@';
        memcpy(out + pos, principal->realm.data, principal->realm.length);
        pos += principal->realm.length;
    }
    out[pos] = '\0';
    *name = out;
    if (size) *size = (unsigned int)(pos + 1);
    return 0;
}

krb5_error_code krb5_unparse_name(krb5_context context, krb5_const_principal principal, char **name) {
    return krb5_unparse_name_ext(context, principal, name, NULL);
}

void krb5_free_principal(krb5_context context, krb5_principal val) {
    (void)context;
    if (!val) return;
    free(val->realm.data);
    if (val->data) {
        for (krb5_int32 i = 0; i < val->length; i++) free(val->data[i].data);
        free(val->data);
    }
    free(val);
}

void krb5_free_unparsed_name(krb5_context context, char *val) {
    (void)context;
    free(val);
}

krb5_error_code krb5_copy_principal(krb5_context context, krb5_const_principal inprinc, krb5_principal *outprinc) {
    if (!inprinc || !outprinc) return EINVAL;
    char *unp = NULL;
    krb5_error_code rc = krb5_unparse_name(context, inprinc, &unp);
    if (rc != 0) return rc;
    rc = krb5_parse_name(context, unp, outprinc);
    free(unp);
    if (rc == 0 && *outprinc) (*outprinc)->type = inprinc->type;
    return rc;
}

krb5_boolean krb5_principal_compare(krb5_context context, krb5_const_principal p1, krb5_const_principal p2) {
    (void)context;
    if (!p1 || !p2) return 0;
    if (p1->length != p2->length) return 0;
    if (p1->realm.length != p2->realm.length) return 0;
    if (p1->realm.length && memcmp(p1->realm.data, p2->realm.data, p1->realm.length) != 0) return 0;
    for (krb5_int32 i = 0; i < p1->length; i++) {
        if (p1->data[i].length != p2->data[i].length) return 0;
        if (p1->data[i].length && memcmp(p1->data[i].data, p2->data[i].data, p1->data[i].length) != 0) return 0;
    }
    return 1;
}

krb5_error_code krb5_build_principal(krb5_context context, krb5_principal *princ,
                                     unsigned int rlen, const char *realm, ...) {
    if (!princ || !realm) return EINVAL;
    char buf[512];
    size_t pos = 0;
    va_list ap;
    va_start(ap, realm);
    const char *comp;
    int first = 1;
    while ((comp = va_arg(ap, const char *)) != NULL) {
        if (!first && pos + 1 < sizeof(buf)) buf[pos++] = '/';
        size_t cl = strlen(comp);
        if (pos + cl + 1 >= sizeof(buf)) { va_end(ap); return ENOMEM; }
        memcpy(buf + pos, comp, cl);
        pos += cl;
        first = 0;
    }
    va_end(ap);
    if (pos + 1 + rlen + 1 >= sizeof(buf)) return ENOMEM;
    buf[pos++] = '@';
    memcpy(buf + pos, realm, rlen);
    pos += rlen;
    buf[pos] = '\0';
    return krb5_parse_name(context, buf, princ);
}

krb5_error_code krb5_sname_to_principal(krb5_context context, const char *hostname, const char *sname,
                                        krb5_int32 type, krb5_principal *ret_princ) {
    char hbuf[256];
    if (!hostname) {
        if (gethostname(hbuf, sizeof(hbuf)) != 0) strcpy(hbuf, "localhost");
        hbuf[sizeof(hbuf) - 1] = '\0';
        hostname = hbuf;
    }
    if (!sname) sname = "host";
    const char *realm = (context && context->magic == KRB5_CTX_MAGIC && context->default_realm)
                        ? context->default_realm : "LOCAL";
    char full[512];
    snprintf(full, sizeof(full), "%s/%s@%s", sname, hostname, realm);
    krb5_error_code rc = krb5_parse_name(context, full, ret_princ);
    if (rc == 0 && *ret_princ) (*ret_princ)->type = type;
    return rc;
}

/* Ccache core */

const char *krb5_cc_default_name(krb5_context context) {
    if (context && context->magic == KRB5_CTX_MAGIC && context->default_cc_name)
        return context->default_cc_name;
    return "FILE:/tmp/krb5cc_0";
}

krb5_error_code krb5_cc_set_default_name(krb5_context context, const char *name) {
    if (!context || context->magic != KRB5_CTX_MAGIC) return EINVAL;
    free(context->default_cc_name);
    context->default_cc_name = name ? dup_str(name) : NULL;
    return 0;
}

krb5_error_code krb5_cc_resolve(krb5_context context, const char *name, krb5_ccache *cache) {
    (void)context;
    if (!name || !cache) return EINVAL;
    struct _krb5_ccache *cc = (struct _krb5_ccache *)calloc(1, sizeof(*cc));
    if (!cc) return ENOMEM;
    cc->magic = KRB5_CC_MAGIC;
    const char *colon = strchr(name, ':');
    if (colon) {
        size_t tlen = (size_t)(colon - name);
        cc->type = (char *)malloc(tlen + 1);
        if (cc->type) { memcpy(cc->type, name, tlen); cc->type[tlen] = '\0'; }
        cc->name = dup_str(colon + 1);
    } else {
        cc->type = dup_str("FILE");
        cc->name = dup_str(name);
    }
    *cache = cc;
    return 0;
}

krb5_error_code krb5_cc_default(krb5_context context, krb5_ccache *ccache) {
    return krb5_cc_resolve(context, krb5_cc_default_name(context), ccache);
}

krb5_error_code krb5_cc_close(krb5_context context, krb5_ccache cache) {
    if (!cache || cache->magic != KRB5_CC_MAGIC) return EINVAL;
    cache->magic = 0;
    free(cache->type);
    free(cache->name);
    if (cache->princ) krb5_free_principal(context, cache->princ);
    free(cache);
    return 0;
}

const char *krb5_cc_get_name(krb5_context context, krb5_ccache cache) {
    (void)context;
    return (cache && cache->magic == KRB5_CC_MAGIC && cache->name) ? cache->name : "";
}

const char *krb5_cc_get_type(krb5_context context, krb5_ccache cache) {
    (void)context;
    return (cache && cache->magic == KRB5_CC_MAGIC && cache->type) ? cache->type : "FILE";
}

krb5_error_code krb5_cc_get_principal(krb5_context context, krb5_ccache cache, krb5_principal *principal) {
    if (principal) *principal = NULL;
    if (!cache || cache->magic != KRB5_CC_MAGIC || !principal) return EINVAL;
    if (!cache->princ) return KRB5_FCC_NOFILE;
    return krb5_copy_principal(context, cache->princ, principal);
}

krb5_error_code krb5_cc_initialize(krb5_context context, krb5_ccache cache, krb5_principal principal) {
    if (!cache || cache->magic != KRB5_CC_MAGIC || !principal) return EINVAL;
    if (cache->princ) krb5_free_principal(context, cache->princ);
    return krb5_copy_principal(context, principal, &cache->princ);
}

krb5_error_code krb5_cc_destroy(krb5_context context, krb5_ccache cache) {
    return krb5_cc_close(context, cache);
}

krb5_error_code krb5_cc_store_cred(krb5_context context, krb5_ccache cache, krb5_creds *creds) {
    (void)context; (void)creds;
    if (!cache || cache->magic != KRB5_CC_MAGIC) return EINVAL;
    return 0;
}

krb5_error_code krb5_cc_start_seq_get(krb5_context context, krb5_ccache cache, krb5_cc_cursor *cursor) {
    (void)context;
    if (!cache || cache->magic != KRB5_CC_MAGIC || !cursor) return EINVAL;
    if (!cache->princ) return KRB5_FCC_NOFILE;
    *cursor = (krb5_cc_cursor)1;
    return 0;
}

krb5_error_code krb5_cc_next_cred(krb5_context context, krb5_ccache cache, krb5_cc_cursor *cursor, krb5_creds *creds) {
    (void)context; (void)cache; (void)cursor; (void)creds;
    return KRB5_CC_END;
}

krb5_error_code krb5_cc_end_seq_get(krb5_context context, krb5_ccache cache, krb5_cc_cursor *cursor) {
    (void)context; (void)cache;
    if (cursor) *cursor = NULL;
    return 0;
}

/* Data / creds / time helpers */

void krb5_free_data_contents(krb5_context context, krb5_data *val) {
    (void)context;
    if (val) { free(val->data); val->data = NULL; val->length = 0; }
}

void krb5_free_data(krb5_context context, krb5_data *val) {
    if (val) { krb5_free_data_contents(context, val); free(val); }
}

krb5_error_code krb5_copy_data(krb5_context context, const krb5_data *indata, krb5_data **outdata) {
    (void)context;
    if (!indata || !outdata) return EINVAL;
    krb5_data *d = (krb5_data *)calloc(1, sizeof(krb5_data));
    if (!d) return ENOMEM;
    d->length = indata->length;
    if (indata->length) {
        d->data = (char *)malloc(indata->length);
        if (!d->data) { free(d); return ENOMEM; }
        memcpy(d->data, indata->data, indata->length);
    }
    *outdata = d;
    return 0;
}

void krb5_free_keyblock_contents(krb5_context context, krb5_keyblock *key) {
    (void)context;
    if (key) { free(key->contents); key->contents = NULL; key->length = 0; }
}

void krb5_free_keyblock(krb5_context context, krb5_keyblock *val) {
    if (val) { krb5_free_keyblock_contents(context, val); free(val); }
}

void krb5_free_cred_contents(krb5_context context, krb5_creds *val) {
    if (!val) return;
    krb5_free_principal(context, val->client);
    krb5_free_principal(context, val->server);
    krb5_free_keyblock_contents(context, &val->keyblock);
    krb5_free_data_contents(context, &val->ticket);
    krb5_free_data_contents(context, &val->second_ticket);
    memset(val, 0, sizeof(*val));
}

void krb5_free_creds(krb5_context context, krb5_creds *val) {
    if (val) { krb5_free_cred_contents(context, val); free(val); }
}

krb5_error_code krb5_timeofday(krb5_context context, krb5_timestamp *timeret) {
    (void)context;
    if (!timeret) return EINVAL;
    struct timeval tv;
    gettimeofday(&tv, NULL);
    *timeret = (krb5_timestamp)tv.tv_sec;
    return 0;
}

krb5_error_code krb5_us_timeofday(krb5_context context, krb5_timestamp *seconds, krb5_int32 *microseconds) {
    (void)context;
    struct timeval tv;
    gettimeofday(&tv, NULL);
    if (seconds) *seconds = (krb5_timestamp)tv.tv_sec;
    if (microseconds) *microseconds = (krb5_int32)tv.tv_usec;
    return 0;
}
