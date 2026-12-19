/* SPDX-License-Identifier: MPL-2.0 */
/*
 * EdenOS LDAP.framework — OpenLDAP 2.4 / macOS ABI-compatible LDAP C API.
 */

#include "ldap.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct ldap {
    int protocol_version;
    int deref;
    int sizelimit;
    int timelimit;
    int referrals;
    int restart;
    int last_err;
    char *uri;
    char *host;
    int port;
    char *diag_msg;
    struct timeval timeout;
    struct timeval net_timeout;
    int has_timeout;
    int has_net_timeout;
    int tls_require_cert;
};

struct ldapmsg {
    int msgid;
    int msgtype;
    struct ldapmsg *next;
};

/* --- Memory helpers --- */

void *ldap_memalloc(ber_len_t s) { return ber_memalloc(s); }
void *ldap_memcalloc(ber_len_t n, ber_len_t s) { return ber_memcalloc(n, s); }
void *ldap_memrealloc(void *p, ber_len_t s) { return ber_memrealloc(p, s); }
void ldap_memfree(void *p) { ber_memfree(p); }
void ldap_memvfree(void **v) { ber_memvfree(v); }
char *ldap_strdup(const char *s) { return ber_strdup(s); }

/* --- Error strings (exact OpenLDAP 2.4 / macOS LDAP.framework parity) --- */

char *
ldap_err2string(int err)
{
    switch (err) {
    case LDAP_SUCCESS:                        return "Success";
    case LDAP_OPERATIONS_ERROR:               return "Operations error";
    case LDAP_PROTOCOL_ERROR:                 return "Protocol error";
    case LDAP_TIMELIMIT_EXCEEDED:             return "Time limit exceeded";
    case LDAP_SIZELIMIT_EXCEEDED:             return "Size limit exceeded";
    case LDAP_COMPARE_FALSE:                  return "Compare False";
    case LDAP_COMPARE_TRUE:                   return "Compare True";
    case LDAP_AUTH_METHOD_NOT_SUPPORTED:      return "Authentication method not supported";
    case LDAP_STRONG_AUTH_REQUIRED:           return "Strong(er) authentication required";
    case LDAP_PARTIAL_RESULTS:                return "Partial results and referral received";
    case LDAP_REFERRAL:                       return "Referral";
    case LDAP_ADMINLIMIT_EXCEEDED:            return "Administrative limit exceeded";
    case LDAP_UNAVAILABLE_CRITICAL_EXTENSION: return "Critical extension is unavailable";
    case LDAP_CONFIDENTIALITY_REQUIRED:       return "Confidentiality required";
    case LDAP_SASL_BIND_IN_PROGRESS:          return "SASL bind in progress";
    case LDAP_NO_SUCH_ATTRIBUTE:              return "No such attribute";
    case LDAP_UNDEFINED_TYPE:                 return "Undefined attribute type";
    case LDAP_INAPPROPRIATE_MATCHING:         return "Inappropriate matching";
    case LDAP_CONSTRAINT_VIOLATION:           return "Constraint violation";
    case LDAP_TYPE_OR_VALUE_EXISTS:           return "Type or value exists";
    case LDAP_INVALID_SYNTAX:                 return "Invalid syntax";
    case LDAP_NO_SUCH_OBJECT:                 return "No such object";
    case LDAP_ALIAS_PROBLEM:                  return "Alias problem";
    case LDAP_INVALID_DN_SYNTAX:              return "Invalid DN syntax";
    case LDAP_IS_LEAF:                        return "Entry is a leaf";
    case LDAP_ALIAS_DEREF_PROBLEM:            return "Alias dereferencing problem";
    case LDAP_X_PROXY_AUTHZ_FAILURE:          return "Proxy Authorization Failure";
    case LDAP_INAPPROPRIATE_AUTH:             return "Inappropriate authentication";
    case LDAP_INVALID_CREDENTIALS:            return "Invalid credentials";
    case LDAP_INSUFFICIENT_ACCESS:            return "Insufficient access";
    case LDAP_BUSY:                           return "Server is busy";
    case LDAP_UNAVAILABLE:                    return "Server is unavailable";
    case LDAP_UNWILLING_TO_PERFORM:           return "Server is unwilling to perform";
    case LDAP_LOOP_DETECT:                    return "Loop detected";
    case LDAP_NAMING_VIOLATION:               return "Naming violation";
    case LDAP_OBJECT_CLASS_VIOLATION:         return "Object class violation";
    case LDAP_NOT_ALLOWED_ON_NONLEAF:         return "Operation not allowed on non-leaf";
    case LDAP_NOT_ALLOWED_ON_RDN:             return "Operation not allowed on RDN";
    case LDAP_ALREADY_EXISTS:                 return "Already exists";
    case LDAP_NO_OBJECT_CLASS_MODS:           return "Cannot modify object class";
    case LDAP_RESULTS_TOO_LARGE:              return "Results too large";
    case LDAP_AFFECTS_MULTIPLE_DSAS:          return "Operation affects multiple DSAs";
    case LDAP_OTHER:                          return "Other (e.g., implementation specific) error";
    case LDAP_SERVER_DOWN:                    return "Can't contact LDAP server";
    case LDAP_LOCAL_ERROR:                    return "Local error";
    case LDAP_ENCODING_ERROR:                 return "Encoding error";
    case LDAP_DECODING_ERROR:                 return "Decoding error";
    case LDAP_TIMEOUT:                        return "Timed out";
    case LDAP_AUTH_UNKNOWN:                   return "Unknown authentication method";
    case LDAP_FILTER_ERROR:                   return "Bad search filter";
    case LDAP_USER_CANCELLED:                 return "User cancelled operation";
    case LDAP_PARAM_ERROR:                    return "Bad parameter to an ldap routine";
    case LDAP_NO_MEMORY:                      return "Out of memory";
    case LDAP_CONNECT_ERROR:                  return "Connect error";
    case LDAP_NOT_SUPPORTED:                  return "Not Supported";
    case LDAP_CONTROL_NOT_FOUND:              return "Control not found";
    case LDAP_NO_RESULTS_RETURNED:            return "No results returned";
    case LDAP_MORE_RESULTS_TO_RETURN:         return "More results to return";
    case LDAP_CLIENT_LOOP:                    return "Client Loop";
    case LDAP_REFERRAL_LIMIT_EXCEEDED:        return "Referral Limit Exceeded";
    case LDAP_X_CONNECTING:                   return "Connecting";
    default:                                  return "Unknown error";
    }
}

void
ldap_perror(LDAP *ld, const char *s)
{
    int err = ld ? ld->last_err : LDAP_SUCCESS;
    fprintf(stderr, "%s: %s (%d)\n", s ? s : "ldap", ldap_err2string(err), err);
}

/* --- URL helpers (RFC 4516) --- */

static int
strncaseeq(const char *a, const char *b, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i]))
            return 0;
    }
    return 1;
}

int
ldap_is_ldap_url(const char *url)
{
    if (!url)
        return 0;
    return strncaseeq(url, "ldap://", 7) ||
           strncaseeq(url, "ldaps://", 8) ||
           strncaseeq(url, "ldapi://", 8);
}

int
ldap_is_ldaps_url(const char *url)
{
    return url && strncaseeq(url, "ldaps://", 8);
}

int
ldap_is_ldapi_url(const char *url)
{
    return url && strncaseeq(url, "ldapi://", 8);
}

static char *
url_unescape_dup(const char *src, size_t len)
{
    char *out = (char *)malloc(len + 1);
    if (!out)
        return NULL;
    size_t j = 0;
    for (size_t i = 0; i < len; i++) {
        if (src[i] == '%' && i + 2 < len &&
            isxdigit((unsigned char)src[i + 1]) &&
            isxdigit((unsigned char)src[i + 2])) {
            char hex[3] = { src[i + 1], src[i + 2], '\0' };
            out[j++] = (char)strtol(hex, NULL, 16);
            i += 2;
        } else {
            out[j++] = src[i];
        }
    }
    out[j] = '\0';
    return out;
}

static char **
split_csv_unescape(const char *s, size_t len)
{
    if (!s || len == 0)
        return NULL;
    size_t count = 1;
    for (size_t i = 0; i < len; i++) {
        if (s[i] == ',')
            count++;
    }
    char **arr = (char **)calloc(count + 1, sizeof(char *));
    if (!arr)
        return NULL;
    size_t idx = 0;
    size_t start = 0;
    for (size_t i = 0; i <= len; i++) {
        if (i == len || s[i] == ',') {
            arr[idx] = url_unescape_dup(s + start, i - start);
            if (!arr[idx]) {
                ber_memvfree((void **)arr);
                return NULL;
            }
            idx++;
            start = i + 1;
        }
    }
    arr[idx] = NULL;
    return arr;
}

void
ldap_free_urldesc(LDAPURLDesc *ludp)
{
    while (ludp) {
        LDAPURLDesc *next = ludp->lud_next;
        free(ludp->lud_scheme);
        free(ludp->lud_host);
        free(ludp->lud_dn);
        ber_memvfree((void **)ludp->lud_attrs);
        free(ludp->lud_filter);
        ber_memvfree((void **)ludp->lud_exts);
        free(ludp);
        ludp = next;
    }
}

int
ldap_url_parse(const char *url, LDAPURLDesc **ludpp)
{
    if (!url || !ludpp)
        return LDAP_URL_ERR_PARAM;
    *ludpp = NULL;

    const char *p = url;
    const char *scheme = NULL;
    int default_port = LDAP_PORT;
    if (strncaseeq(p, "ldap://", 7)) {
        scheme = "ldap";
        default_port = LDAP_PORT;
        p += 7;
    } else if (strncaseeq(p, "ldaps://", 8)) {
        scheme = "ldaps";
        default_port = LDAPS_PORT;
        p += 8;
    } else if (strncaseeq(p, "ldapi://", 8)) {
        scheme = "ldapi";
        default_port = 0;
        p += 8;
    } else {
        return LDAP_URL_ERR_BADSCHEME;
    }

    LDAPURLDesc *lud = (LDAPURLDesc *)calloc(1, sizeof(*lud));
    if (!lud)
        return LDAP_URL_ERR_MEM;
    lud->lud_scheme = ber_strdup(scheme);
    lud->lud_port = default_port;
    lud->lud_scope = LDAP_SCOPE_BASE;

    /* Host[:port] up to '/' or '?' or end */
    const char *slash = strchr(p, '/');
    const char *qmark = strchr(p, '?');
    const char *host_end = p + strlen(p);
    if (slash && slash < host_end)
        host_end = slash;
    if (qmark && qmark < host_end)
        host_end = qmark;

    if (host_end > p) {
        const char *colon = NULL;
        if (*p == '[') {
            const char *rb = memchr(p, ']', (size_t)(host_end - p));
            if (!rb) {
                ldap_free_urldesc(lud);
                return LDAP_URL_ERR_BADHOST;
            }
            lud->lud_host = url_unescape_dup(p + 1, (size_t)(rb - (p + 1)));
            if (rb + 1 < host_end && rb[1] == ':')
                colon = rb + 1;
        } else {
            colon = memchr(p, ':', (size_t)(host_end - p));
            size_t hlen = colon ? (size_t)(colon - p) : (size_t)(host_end - p);
            lud->lud_host = url_unescape_dup(p, hlen);
        }
        if (colon) {
            char *endp = NULL;
            long port = strtol(colon + 1, &endp, 10);
            if (endp != host_end || port < 0 || port > 65535) {
                ldap_free_urldesc(lud);
                return LDAP_URL_ERR_BADHOST;
            }
            lud->lud_port = (int)port;
        }
    }

    p = host_end;
    if (*p == '/') {
        p++;
        const char *dn_end = strchr(p, '?');
        if (!dn_end)
            dn_end = p + strlen(p);
        lud->lud_dn = url_unescape_dup(p, (size_t)(dn_end - p));
        p = dn_end;
    } else {
        lud->lud_dn = ber_strdup("");
    }

    /* ?attrs?scope?filter?exts */
    if (*p == '?') {
        p++;
        const char *e1 = strchr(p, '?');
        size_t l1 = e1 ? (size_t)(e1 - p) : strlen(p);
        if (l1 > 0)
            lud->lud_attrs = split_csv_unescape(p, l1);
        p = e1 ? e1 : (p + l1);
    }
    if (*p == '?') {
        p++;
        const char *e2 = strchr(p, '?');
        size_t l2 = e2 ? (size_t)(e2 - p) : strlen(p);
        if (l2 > 0) {
            if (l2 == 4 && strncaseeq(p, "base", 4))
                lud->lud_scope = LDAP_SCOPE_BASE;
            else if (l2 == 3 && strncaseeq(p, "one", 3))
                lud->lud_scope = LDAP_SCOPE_ONELEVEL;
            else if (l2 == 3 && strncaseeq(p, "sub", 3))
                lud->lud_scope = LDAP_SCOPE_SUBTREE;
            else if (l2 == 8 && strncaseeq(p, "children", 8))
                lud->lud_scope = LDAP_SCOPE_CHILDREN;
            else {
                ldap_free_urldesc(lud);
                return LDAP_URL_ERR_BADSCOPE;
            }
        }
        p = e2 ? e2 : (p + l2);
    }
    if (*p == '?') {
        p++;
        const char *e3 = strchr(p, '?');
        size_t l3 = e3 ? (size_t)(e3 - p) : strlen(p);
        if (l3 > 0)
            lud->lud_filter = url_unescape_dup(p, l3);
        p = e3 ? e3 : (p + l3);
    }
    if (*p == '?') {
        p++;
        size_t l4 = strlen(p);
        if (l4 > 0)
            lud->lud_exts = split_csv_unescape(p, l4);
    }

    *ludpp = lud;
    return LDAP_URL_SUCCESS;
}

char *
ldap_url_desc2str(LDAPURLDesc *ludp)
{
    if (!ludp || !ludp->lud_scheme)
        return NULL;
    char buf[1024];
    int n = snprintf(buf, sizeof(buf), "%s://%s%s%d/%s",
        ludp->lud_scheme,
        ludp->lud_host ? ludp->lud_host : "",
        ludp->lud_port > 0 ? ":" : "",
        ludp->lud_port > 0 ? ludp->lud_port : 0,
        ludp->lud_dn ? ludp->lud_dn : "");
    if (n < 0)
        return NULL;
    return ber_strdup(buf);
}

/* --- Session lifecycle & options --- */

int
ldap_create(LDAP **ldp)
{
    if (!ldp)
        return LDAP_PARAM_ERROR;
    LDAP *ld = (LDAP *)calloc(1, sizeof(*ld));
    if (!ld)
        return LDAP_NO_MEMORY;
    ld->protocol_version = LDAP_VERSION3;
    ld->referrals = 1;
    ld->port = LDAP_PORT;
    *ldp = ld;
    return LDAP_SUCCESS;
}

int
ldap_initialize(LDAP **ldp, const char *url)
{
    if (!ldp)
        return LDAP_PARAM_ERROR;
    *ldp = NULL;
    LDAP *ld = NULL;
    int rc = ldap_create(&ld);
    if (rc != LDAP_SUCCESS)
        return rc;
    if (url && *url) {
        LDAPURLDesc *lud = NULL;
        if (ldap_url_parse(url, &lud) != LDAP_URL_SUCCESS) {
            free(ld);
            return LDAP_PARAM_ERROR;
        }
        ld->uri = ber_strdup(url);
        if (lud->lud_host)
            ld->host = ber_strdup(lud->lud_host);
        if (lud->lud_port > 0)
            ld->port = lud->lud_port;
        ldap_free_urldesc(lud);
    }
    *ldp = ld;
    return LDAP_SUCCESS;
}

LDAP *
ldap_init(const char *host, int port)
{
    LDAP *ld = NULL;
    if (ldap_create(&ld) != LDAP_SUCCESS)
        return NULL;
    if (host && *host)
        ld->host = ber_strdup(host);
    ld->port = port > 0 ? port : LDAP_PORT;
    return ld;
}

LDAP *
ldap_open(const char *host, int port)
{
    return ldap_init(host, port);
}

int
ldap_get_option(LDAP *ld, int option, void *outvalue)
{
    if (!outvalue)
        return LDAP_OPT_ERROR;
    switch (option) {
    case LDAP_OPT_PROTOCOL_VERSION:
        *(int *)outvalue = ld ? ld->protocol_version : LDAP_VERSION3;
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_DEREF:
        *(int *)outvalue = ld ? ld->deref : 0;
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_SIZELIMIT:
        *(int *)outvalue = ld ? ld->sizelimit : 0;
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_TIMELIMIT:
        *(int *)outvalue = ld ? ld->timelimit : 0;
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_REFERRALS:
        *(int *)outvalue = ld ? ld->referrals : 1;
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_RESTART:
        *(int *)outvalue = ld ? ld->restart : 0;
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_RESULT_CODE:
        *(int *)outvalue = ld ? ld->last_err : LDAP_SUCCESS;
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_DIAGNOSTIC_MESSAGE:
        *(char **)outvalue = (ld && ld->diag_msg) ? ber_strdup(ld->diag_msg) : NULL;
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_URI:
        *(char **)outvalue = (ld && ld->uri) ? ber_strdup(ld->uri) : NULL;
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_HOST_NAME:
        *(char **)outvalue = (ld && ld->host) ? ber_strdup(ld->host) : NULL;
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_TIMEOUT:
        if (ld && ld->has_timeout) {
            struct timeval *tv = (struct timeval *)malloc(sizeof(*tv));
            if (!tv)
                return LDAP_OPT_ERROR;
            *tv = ld->timeout;
            *(struct timeval **)outvalue = tv;
        } else {
            *(struct timeval **)outvalue = NULL;
        }
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_NETWORK_TIMEOUT:
        if (ld && ld->has_net_timeout) {
            struct timeval *tv = (struct timeval *)malloc(sizeof(*tv));
            if (!tv)
                return LDAP_OPT_ERROR;
            *tv = ld->net_timeout;
            *(struct timeval **)outvalue = tv;
        } else {
            *(struct timeval **)outvalue = NULL;
        }
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_X_TLS_REQUIRE_CERT:
        *(int *)outvalue = ld ? ld->tls_require_cert : 0;
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_API_INFO: {
        LDAPAPIInfo *info = (LDAPAPIInfo *)outvalue;
        info->ldapai_api_version = 3001;
        info->ldapai_protocol_version = LDAP_VERSION3;
        info->ldapai_extensions = NULL;
        info->ldapai_vendor_name = ber_strdup("EdenOS LDAP");
        info->ldapai_vendor_version = 20428;
        return LDAP_OPT_SUCCESS;
    }
    default:
        return LDAP_OPT_ERROR;
    }
}

int
ldap_set_option(LDAP *ld, int option, const void *invalue)
{
    switch (option) {
    case LDAP_OPT_PROTOCOL_VERSION:
        if (!invalue)
            return LDAP_OPT_ERROR;
        if (ld)
            ld->protocol_version = *(const int *)invalue;
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_DEREF:
        if (ld && invalue)
            ld->deref = *(const int *)invalue;
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_SIZELIMIT:
        if (ld && invalue)
            ld->sizelimit = *(const int *)invalue;
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_TIMELIMIT:
        if (ld && invalue)
            ld->timelimit = *(const int *)invalue;
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_REFERRALS:
        if (ld)
            ld->referrals = (invalue == LDAP_OPT_ON) ? 1 : 0;
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_RESTART:
        if (ld)
            ld->restart = (invalue == LDAP_OPT_ON) ? 1 : 0;
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_RESULT_CODE:
        if (ld && invalue)
            ld->last_err = *(const int *)invalue;
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_DIAGNOSTIC_MESSAGE:
        if (ld) {
            free(ld->diag_msg);
            ld->diag_msg = invalue ? ber_strdup((const char *)invalue) : NULL;
        }
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_URI:
        if (ld) {
            free(ld->uri);
            ld->uri = invalue ? ber_strdup((const char *)invalue) : NULL;
        }
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_HOST_NAME:
        if (ld) {
            free(ld->host);
            ld->host = invalue ? ber_strdup((const char *)invalue) : NULL;
        }
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_TIMEOUT:
        if (ld) {
            if (invalue) {
                ld->timeout = *(const struct timeval *)invalue;
                ld->has_timeout = 1;
            } else {
                ld->has_timeout = 0;
            }
        }
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_NETWORK_TIMEOUT:
        if (ld) {
            if (invalue) {
                ld->net_timeout = *(const struct timeval *)invalue;
                ld->has_net_timeout = 1;
            } else {
                ld->has_net_timeout = 0;
            }
        }
        return LDAP_OPT_SUCCESS;
    case LDAP_OPT_X_TLS_REQUIRE_CERT:
        if (ld && invalue)
            ld->tls_require_cert = *(const int *)invalue;
        return LDAP_OPT_SUCCESS;
    default:
        return LDAP_OPT_SUCCESS;
    }
}

/* --- Bind / Search / Unbind --- */

int
ldap_simple_bind(LDAP *ld, const char *who, const char *passwd)
{
    (void)who;
    (void)passwd;
    if (!ld)
        return -1;
    ld->last_err = LDAP_SERVER_DOWN;
    return -1;
}

int
ldap_simple_bind_s(LDAP *ld, const char *who, const char *passwd)
{
    (void)who;
    (void)passwd;
    if (!ld)
        return LDAP_PARAM_ERROR;
    ld->last_err = LDAP_SERVER_DOWN;
    return LDAP_SERVER_DOWN;
}

int
ldap_bind(LDAP *ld, const char *who, const char *cred, int method)
{
    (void)method;
    return ldap_simple_bind(ld, who, cred);
}

int
ldap_bind_s(LDAP *ld, const char *who, const char *cred, int method)
{
    (void)method;
    return ldap_simple_bind_s(ld, who, cred);
}

int
ldap_sasl_bind(LDAP *ld, const char *dn, const char *mechanism,
    struct berval *cred, LDAPControl **sctrls, LDAPControl **cctrls, int *msgidp)
{
    (void)dn; (void)mechanism; (void)cred; (void)sctrls; (void)cctrls;
    if (msgidp)
        *msgidp = -1;
    if (!ld)
        return LDAP_PARAM_ERROR;
    ld->last_err = LDAP_SERVER_DOWN;
    return LDAP_SERVER_DOWN;
}

int
ldap_sasl_bind_s(LDAP *ld, const char *dn, const char *mechanism,
    struct berval *cred, LDAPControl **sctrls, LDAPControl **cctrls,
    struct berval **servercredp)
{
    (void)dn; (void)mechanism; (void)cred; (void)sctrls; (void)cctrls;
    if (servercredp)
        *servercredp = NULL;
    if (!ld)
        return LDAP_PARAM_ERROR;
    ld->last_err = LDAP_SERVER_DOWN;
    return LDAP_SERVER_DOWN;
}

int
ldap_start_tls_s(LDAP *ld, LDAPControl **serverctrls, LDAPControl **clientctrls)
{
    (void)serverctrls; (void)clientctrls;
    if (!ld)
        return LDAP_PARAM_ERROR;
    ld->last_err = LDAP_SERVER_DOWN;
    return LDAP_SERVER_DOWN;
}

int
ldap_search_ext(LDAP *ld, const char *base, int scope, const char *filter,
    char **attrs, int attrsonly, LDAPControl **serverctrls, LDAPControl **clientctrls,
    struct timeval *timeout, int sizelimit, int *msgidp)
{
    (void)base; (void)scope; (void)filter; (void)attrs; (void)attrsonly;
    (void)serverctrls; (void)clientctrls; (void)timeout; (void)sizelimit;
    if (msgidp)
        *msgidp = -1;
    if (!ld)
        return LDAP_PARAM_ERROR;
    ld->last_err = LDAP_SERVER_DOWN;
    return LDAP_SERVER_DOWN;
}

int
ldap_search_ext_s(LDAP *ld, const char *base, int scope, const char *filter,
    char **attrs, int attrsonly, LDAPControl **serverctrls, LDAPControl **clientctrls,
    struct timeval *timeout, int sizelimit, LDAPMessage **res)
{
    (void)base; (void)scope; (void)filter; (void)attrs; (void)attrsonly;
    (void)serverctrls; (void)clientctrls; (void)timeout; (void)sizelimit;
    if (res)
        *res = NULL;
    if (!ld)
        return LDAP_PARAM_ERROR;
    ld->last_err = LDAP_SERVER_DOWN;
    return LDAP_SERVER_DOWN;
}

int
ldap_search(LDAP *ld, const char *base, int scope, const char *filter,
    char **attrs, int attrsonly)
{
    int msgid = -1;
    int rc = ldap_search_ext(ld, base, scope, filter, attrs, attrsonly, NULL, NULL, NULL, 0, &msgid);
    return rc == LDAP_SUCCESS ? msgid : -1;
}

int
ldap_search_s(LDAP *ld, const char *base, int scope, const char *filter,
    char **attrs, int attrsonly, LDAPMessage **res)
{
    return ldap_search_ext_s(ld, base, scope, filter, attrs, attrsonly, NULL, NULL, NULL, 0, res);
}

int
ldap_search_st(LDAP *ld, const char *base, int scope, const char *filter,
    char **attrs, int attrsonly, struct timeval *timeout, LDAPMessage **res)
{
    return ldap_search_ext_s(ld, base, scope, filter, attrs, attrsonly, NULL, NULL, timeout, 0, res);
}

int
ldap_unbind_ext_s(LDAP *ld, LDAPControl **sctrls, LDAPControl **cctrls)
{
    (void)sctrls; (void)cctrls;
    if (!ld)
        return LDAP_PARAM_ERROR;
    free(ld->uri);
    free(ld->host);
    free(ld->diag_msg);
    free(ld);
    return LDAP_SUCCESS;
}

int
ldap_unbind_ext(LDAP *ld, LDAPControl **sctrls, LDAPControl **cctrls)
{
    return ldap_unbind_ext_s(ld, sctrls, cctrls);
}

int
ldap_unbind_s(LDAP *ld)
{
    return ldap_unbind_ext_s(ld, NULL, NULL);
}

int
ldap_unbind(LDAP *ld)
{
    return ldap_unbind_ext_s(ld, NULL, NULL);
}

/* --- Entries, attributes, values, messages, controls --- */

LDAPMessage *ldap_first_entry(LDAP *ld, LDAPMessage *chain) { (void)ld; return chain; }
LDAPMessage *ldap_next_entry(LDAP *ld, LDAPMessage *entry) { (void)ld; return entry ? entry->next : NULL; }

int
ldap_count_entries(LDAP *ld, LDAPMessage *chain)
{
    (void)ld;
    int n = 0;
    for (LDAPMessage *m = chain; m; m = m->next)
        n++;
    return n;
}

char *
ldap_first_attribute(LDAP *ld, LDAPMessage *entry, BerElement **ber)
{
    (void)ld; (void)entry;
    if (ber)
        *ber = NULL;
    return NULL;
}

char *
ldap_next_attribute(LDAP *ld, LDAPMessage *entry, BerElement *ber)
{
    (void)ld; (void)entry; (void)ber;
    return NULL;
}

char *
ldap_get_dn(LDAP *ld, LDAPMessage *entry)
{
    (void)ld; (void)entry;
    return NULL;
}

char **
ldap_get_values(LDAP *ld, LDAPMessage *entry, const char *target)
{
    (void)ld; (void)entry; (void)target;
    return NULL;
}

struct berval **
ldap_get_values_len(LDAP *ld, LDAPMessage *entry, const char *target)
{
    (void)ld; (void)entry; (void)target;
    return NULL;
}

int
ldap_count_values(char **vals)
{
    if (!vals)
        return 0;
    int n = 0;
    while (vals[n])
        n++;
    return n;
}

int
ldap_count_values_len(struct berval **vals)
{
    if (!vals)
        return 0;
    int n = 0;
    while (vals[n])
        n++;
    return n;
}

void ldap_value_free(char **vals) { ber_memvfree((void **)vals); }
void ldap_value_free_len(struct berval **vals) { ber_bvecfree(vals); }

int
ldap_msgfree(LDAPMessage *lm)
{
    int type = 0;
    while (lm) {
        LDAPMessage *next = lm->next;
        type = lm->msgtype;
        free(lm);
        lm = next;
    }
    return type;
}

int ldap_msgtype(LDAPMessage *lm) { return lm ? lm->msgtype : -1; }
int ldap_msgid(LDAPMessage *lm) { return lm ? lm->msgid : -1; }

void
ldap_control_free(LDAPControl *ctrl)
{
    if (!ctrl)
        return;
    free(ctrl->ldctl_oid);
    free(ctrl->ldctl_value.bv_val);
    free(ctrl);
}

void
ldap_controls_free(LDAPControl **ctrls)
{
    if (!ctrls)
        return;
    for (size_t i = 0; ctrls[i]; i++)
        ldap_control_free(ctrls[i]);
    free(ctrls);
}
