/* SPDX-License-Identifier: MPL-2.0 */
/*
 * EdenOS LDAP.framework — OpenLDAP 2.4 / macOS ABI-compatible LDAP C header.
 */

#ifndef _EDEN_LDAP_H
#define _EDEN_LDAP_H

#include "lber.h"
#include <sys/time.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LDAP_PORT       389
#define LDAPS_PORT      636

#define LDAP_VERSION1   1
#define LDAP_VERSION2   2
#define LDAP_VERSION3   3
#define LDAP_VERSION_MIN LDAP_VERSION2
#define LDAP_VERSION    LDAP_VERSION2
#define LDAP_VERSION_MAX LDAP_VERSION3

#define LDAP_OPT_API_INFO           0x0000
#define LDAP_OPT_DEREF              0x0002
#define LDAP_OPT_SIZELIMIT          0x0003
#define LDAP_OPT_TIMELIMIT          0x0004
#define LDAP_OPT_REFERRALS          0x0008
#define LDAP_OPT_RESTART            0x0009
#define LDAP_OPT_PROTOCOL_VERSION   0x0011
#define LDAP_OPT_SERVER_CONTROLS    0x0012
#define LDAP_OPT_CLIENT_CONTROLS    0x0013
#define LDAP_OPT_API_FEATURE_INFO   0x0015
#define LDAP_OPT_HOST_NAME          0x0030
#define LDAP_OPT_RESULT_CODE        0x0031
#define LDAP_OPT_ERROR_NUMBER       LDAP_OPT_RESULT_CODE
#define LDAP_OPT_DIAGNOSTIC_MESSAGE 0x0032
#define LDAP_OPT_ERROR_STRING       LDAP_OPT_DIAGNOSTIC_MESSAGE
#define LDAP_OPT_MATCHED_DN         0x0033
#define LDAP_OPT_DEBUG_LEVEL        0x5001
#define LDAP_OPT_TIMEOUT            0x5002
#define LDAP_OPT_REFHOPLIMIT        0x5003
#define LDAP_OPT_NETWORK_TIMEOUT    0x5005
#define LDAP_OPT_URI                0x5006
#define LDAP_OPT_X_TLS              0x6000
#define LDAP_OPT_X_TLS_CTX          0x6001
#define LDAP_OPT_X_TLS_CACERTFILE   0x6002
#define LDAP_OPT_X_TLS_CACERTDIR    0x6003
#define LDAP_OPT_X_TLS_CERTFILE     0x6004
#define LDAP_OPT_X_TLS_KEYFILE      0x6005
#define LDAP_OPT_X_TLS_REQUIRE_CERT 0x6006
#define LDAP_OPT_X_TLS_PROTOCOL_MIN 0x6007
#define LDAP_OPT_X_TLS_CIPHER_SUITE 0x6008
#define LDAP_OPT_X_TLS_RANDOM_FILE  0x6009
#define LDAP_OPT_X_TLS_SSL_CTX      0x600a
#define LDAP_OPT_X_TLS_CRLCHECK     0x600b
#define LDAP_OPT_X_TLS_NEWCTX       0x600f
#define LDAP_OPT_X_TLS_PACKAGE      0x6011

#define LDAP_OPT_ON                 LBER_OPT_ON
#define LDAP_OPT_OFF                LBER_OPT_OFF
#define LDAP_OPT_SUCCESS            0
#define LDAP_OPT_ERROR              (-1)

#define LDAP_SCOPE_BASE             ((ber_int_t) 0x0000)
#define LDAP_SCOPE_BASEOBJECT       LDAP_SCOPE_BASE
#define LDAP_SCOPE_ONELEVEL         ((ber_int_t) 0x0001)
#define LDAP_SCOPE_ONE              LDAP_SCOPE_ONELEVEL
#define LDAP_SCOPE_SUBTREE          ((ber_int_t) 0x0002)
#define LDAP_SCOPE_SUB              LDAP_SCOPE_SUBTREE
#define LDAP_SCOPE_SUBORDINATE      ((ber_int_t) 0x0003)
#define LDAP_SCOPE_CHILDREN         LDAP_SCOPE_SUBORDINATE
#define LDAP_SCOPE_DEFAULT          ((ber_int_t) -1)

/* Protocol result codes */
#define LDAP_SUCCESS                        0x00
#define LDAP_OPERATIONS_ERROR               0x01
#define LDAP_PROTOCOL_ERROR                 0x02
#define LDAP_TIMELIMIT_EXCEEDED             0x03
#define LDAP_SIZELIMIT_EXCEEDED             0x04
#define LDAP_COMPARE_FALSE                  0x05
#define LDAP_COMPARE_TRUE                   0x06
#define LDAP_AUTH_METHOD_NOT_SUPPORTED      0x07
#define LDAP_STRONG_AUTH_REQUIRED           0x08
#define LDAP_PARTIAL_RESULTS                0x09
#define LDAP_REFERRAL                       0x0a
#define LDAP_ADMINLIMIT_EXCEEDED            0x0b
#define LDAP_UNAVAILABLE_CRITICAL_EXTENSION 0x0c
#define LDAP_CONFIDENTIALITY_REQUIRED       0x0d
#define LDAP_SASL_BIND_IN_PROGRESS          0x0e
#define LDAP_NO_SUCH_ATTRIBUTE              0x10
#define LDAP_UNDEFINED_TYPE                 0x11
#define LDAP_INAPPROPRIATE_MATCHING         0x12
#define LDAP_CONSTRAINT_VIOLATION           0x13
#define LDAP_TYPE_OR_VALUE_EXISTS           0x14
#define LDAP_INVALID_SYNTAX                 0x15
#define LDAP_NO_SUCH_OBJECT                 0x20
#define LDAP_ALIAS_PROBLEM                  0x21
#define LDAP_INVALID_DN_SYNTAX              0x22
#define LDAP_IS_LEAF                        0x23
#define LDAP_ALIAS_DEREF_PROBLEM            0x24
#define LDAP_X_PROXY_AUTHZ_FAILURE          0x2f
#define LDAP_INAPPROPRIATE_AUTH             0x30
#define LDAP_INVALID_CREDENTIALS            0x31
#define LDAP_INSUFFICIENT_ACCESS            0x32
#define LDAP_BUSY                           0x33
#define LDAP_UNAVAILABLE                    0x34
#define LDAP_UNWILLING_TO_PERFORM           0x35
#define LDAP_LOOP_DETECT                    0x36
#define LDAP_NAMING_VIOLATION               0x40
#define LDAP_OBJECT_CLASS_VIOLATION         0x41
#define LDAP_NOT_ALLOWED_ON_NONLEAF         0x42
#define LDAP_NOT_ALLOWED_ON_RDN             0x43
#define LDAP_ALREADY_EXISTS                 0x44
#define LDAP_NO_OBJECT_CLASS_MODS           0x45
#define LDAP_RESULTS_TOO_LARGE              0x46
#define LDAP_AFFECTS_MULTIPLE_DSAS          0x47
#define LDAP_OTHER                          0x50

/* Client API error codes */
#define LDAP_SERVER_DOWN                    (-1)
#define LDAP_LOCAL_ERROR                    (-2)
#define LDAP_ENCODING_ERROR                 (-3)
#define LDAP_DECODING_ERROR                 (-4)
#define LDAP_TIMEOUT                        (-5)
#define LDAP_AUTH_UNKNOWN                   (-6)
#define LDAP_FILTER_ERROR                   (-7)
#define LDAP_USER_CANCELLED                 (-8)
#define LDAP_PARAM_ERROR                    (-9)
#define LDAP_NO_MEMORY                      (-10)
#define LDAP_CONNECT_ERROR                  (-11)
#define LDAP_NOT_SUPPORTED                  (-12)
#define LDAP_CONTROL_NOT_FOUND              (-13)
#define LDAP_NO_RESULTS_RETURNED            (-14)
#define LDAP_MORE_RESULTS_TO_RETURN         (-15)
#define LDAP_CLIENT_LOOP                    (-16)
#define LDAP_REFERRAL_LIMIT_EXCEEDED        (-17)
#define LDAP_X_CONNECTING                   (-18)

/* URL error codes */
#define LDAP_URL_SUCCESS            0x00
#define LDAP_URL_ERR_MEM            0x01
#define LDAP_URL_ERR_PARAM          0x02
#define LDAP_URL_ERR_BADSCHEME      0x03
#define LDAP_URL_ERR_BADENCLOSURE   0x04
#define LDAP_URL_ERR_BADURL         0x05
#define LDAP_URL_ERR_BADHOST        0x06
#define LDAP_URL_ERR_BADATTRS       0x07
#define LDAP_URL_ERR_BADSCOPE       0x08
#define LDAP_URL_ERR_BADFILTER      0x09
#define LDAP_URL_ERR_BADEXTS        0x0a

#define LDAP_AUTH_NONE      ((ber_tag_t) 0x00U)
#define LDAP_AUTH_SIMPLE    ((ber_tag_t) 0x80U)
#define LDAP_AUTH_SASL      ((ber_tag_t) 0xa3U)

typedef struct ldap LDAP;
typedef struct ldapmsg LDAPMessage;

typedef struct ldapcontrol {
    char *ldctl_oid;
    struct berval ldctl_value;
    char ldctl_iscritical;
} LDAPControl;

typedef struct ldapmod {
    int mod_op;
    char *mod_type;
    union mod_vals_u {
        char **modv_strvals;
        struct berval **modv_bvals;
    } mod_vals;
} LDAPMod;

typedef struct ldap_url_desc {
    struct ldap_url_desc *lud_next;
    char *lud_scheme;
    char *lud_host;
    int lud_port;
    char *lud_dn;
    char **lud_attrs;
    int lud_scope;
    char *lud_filter;
    char **lud_exts;
    int lud_crit_exts;
} LDAPURLDesc;

typedef struct ldapapiinfo {
    int ldapai_info_version;
    int ldapai_api_version;
    int ldapai_protocol_version;
    char **ldapai_extensions;
    char *ldapai_vendor_name;
    int ldapai_vendor_version;
} LDAPAPIInfo;

/* Connection / session */
int ldap_create(LDAP **ldp);
int ldap_initialize(LDAP **ldp, const char *url);
LDAP *ldap_init(const char *host, int port);
LDAP *ldap_open(const char *host, int port);

int ldap_get_option(LDAP *ld, int option, void *outvalue);
int ldap_set_option(LDAP *ld, int option, const void *invalue);

/* Bind */
int ldap_simple_bind(LDAP *ld, const char *who, const char *passwd);
int ldap_simple_bind_s(LDAP *ld, const char *who, const char *passwd);
int ldap_bind(LDAP *ld, const char *who, const char *cred, int method);
int ldap_bind_s(LDAP *ld, const char *who, const char *cred, int method);
int ldap_sasl_bind(LDAP *ld, const char *dn, const char *mechanism,
    struct berval *cred, LDAPControl **sctrls, LDAPControl **cctrls, int *msgidp);
int ldap_sasl_bind_s(LDAP *ld, const char *dn, const char *mechanism,
    struct berval *cred, LDAPControl **sctrls, LDAPControl **cctrls,
    struct berval **servercredp);
int ldap_start_tls_s(LDAP *ld, LDAPControl **serverctrls, LDAPControl **clientctrls);

/* Search */
int ldap_search_ext(LDAP *ld, const char *base, int scope, const char *filter,
    char **attrs, int attrsonly, LDAPControl **serverctrls, LDAPControl **clientctrls,
    struct timeval *timeout, int sizelimit, int *msgidp);
int ldap_search_ext_s(LDAP *ld, const char *base, int scope, const char *filter,
    char **attrs, int attrsonly, LDAPControl **serverctrls, LDAPControl **clientctrls,
    struct timeval *timeout, int sizelimit, LDAPMessage **res);
int ldap_search(LDAP *ld, const char *base, int scope, const char *filter,
    char **attrs, int attrsonly);
int ldap_search_s(LDAP *ld, const char *base, int scope, const char *filter,
    char **attrs, int attrsonly, LDAPMessage **res);
int ldap_search_st(LDAP *ld, const char *base, int scope, const char *filter,
    char **attrs, int attrsonly, struct timeval *timeout, LDAPMessage **res);

/* Unbind */
int ldap_unbind_ext(LDAP *ld, LDAPControl **sctrls, LDAPControl **cctrls);
int ldap_unbind_ext_s(LDAP *ld, LDAPControl **sctrls, LDAPControl **cctrls);
int ldap_unbind(LDAP *ld);
int ldap_unbind_s(LDAP *ld);

/* Errors */
char *ldap_err2string(int err);
void ldap_perror(LDAP *ld, const char *s);

/* Entries, attributes, values, messages */
LDAPMessage *ldap_first_entry(LDAP *ld, LDAPMessage *chain);
LDAPMessage *ldap_next_entry(LDAP *ld, LDAPMessage *entry);
int ldap_count_entries(LDAP *ld, LDAPMessage *chain);
char *ldap_first_attribute(LDAP *ld, LDAPMessage *entry, BerElement **ber);
char *ldap_next_attribute(LDAP *ld, LDAPMessage *entry, BerElement *ber);
char *ldap_get_dn(LDAP *ld, LDAPMessage *entry);
char **ldap_get_values(LDAP *ld, LDAPMessage *entry, const char *target);
struct berval **ldap_get_values_len(LDAP *ld, LDAPMessage *entry, const char *target);
int ldap_count_values(char **vals);
int ldap_count_values_len(struct berval **vals);
void ldap_value_free(char **vals);
void ldap_value_free_len(struct berval **vals);
int ldap_msgfree(LDAPMessage *lm);
int ldap_msgtype(LDAPMessage *lm);
int ldap_msgid(LDAPMessage *lm);

/* URL helpers */
int ldap_is_ldap_url(const char *url);
int ldap_is_ldaps_url(const char *url);
int ldap_is_ldapi_url(const char *url);
int ldap_url_parse(const char *url, LDAPURLDesc **ludpp);
char *ldap_url_desc2str(LDAPURLDesc *ludp);
void ldap_free_urldesc(LDAPURLDesc *ludp);

/* Memory helpers */
void *ldap_memalloc(ber_len_t s);
void *ldap_memcalloc(ber_len_t n, ber_len_t s);
void *ldap_memrealloc(void *p, ber_len_t s);
void ldap_memfree(void *p);
void ldap_memvfree(void **v);
char *ldap_strdup(const char *s);

/* Controls */
void ldap_control_free(LDAPControl *ctrl);
void ldap_controls_free(LDAPControl **ctrls);

#ifdef __cplusplus
}
#endif

#endif /* _EDEN_LDAP_H */
