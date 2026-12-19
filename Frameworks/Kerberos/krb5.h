/* SPDX-License-Identifier: MPL-2.0 */
#ifndef _EDEN_KERBEROS_KRB5_H_
#define _EDEN_KERBEROS_KRB5_H_

#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int32_t krb5_int32;
typedef uint32_t krb5_ui_4;
typedef krb5_int32 krb5_error_code;
typedef krb5_int32 krb5_magic;
typedef krb5_int32 krb5_timestamp;
typedef krb5_int32 krb5_deltat;
typedef krb5_int32 krb5_enctype;
typedef krb5_int32 krb5_cksumtype;
typedef krb5_int32 krb5_flags;
typedef unsigned int krb5_boolean;
typedef uint8_t krb5_octet;

typedef struct _krb5_data {
    krb5_magic magic;
    unsigned int length;
    char *data;
} krb5_data;

typedef struct krb5_principal_data {
    krb5_magic magic;
    krb5_data realm;
    krb5_data *data;
    krb5_int32 length;
    krb5_int32 type;
} krb5_principal_data;

typedef krb5_principal_data *krb5_principal;
typedef const krb5_principal_data *krb5_const_principal;

struct _krb5_context;
typedef struct _krb5_context *krb5_context;

struct _krb5_ccache;
typedef struct _krb5_ccache *krb5_ccache;
typedef void *krb5_cc_cursor;

typedef struct _krb5_keyblock {
    krb5_magic magic;
    krb5_enctype enctype;
    unsigned int length;
    krb5_octet *contents;
} krb5_keyblock;

typedef struct _krb5_ticket_times {
    krb5_timestamp authtime;
    krb5_timestamp starttime;
    krb5_timestamp endtime;
    krb5_timestamp renew_till;
} krb5_ticket_times;

typedef struct _krb5_creds {
    krb5_magic magic;
    krb5_principal client;
    krb5_principal server;
    krb5_keyblock keyblock;
    krb5_ticket_times times;
    krb5_boolean is_skey;
    krb5_flags ticket_flags;
    void *addresses;
    krb5_data ticket;
    krb5_data second_ticket;
    void *authdata;
} krb5_creds;

/* Standard MIT krb5 error codes */
#define KRB5KDC_ERR_NONE                 0
#define KRB5_FCC_NOFILE                  (-1765328189L)
#define KRB5_CC_NOTFOUND                 (-1765328243L)
#define KRB5_CC_END                      (-1765328242L)
#define KRB5_CONFIG_NODEFREALM           (-1765328160L)
#define KRB5_PARSE_MALFORMED             (-1765328250L)
#define KRB5_REALM_UNKNOWN               (-1765328228L)
#define KRB5_KDC_UNREACH                 (-1765328228L)

#define KRB5_NT_UNKNOWN    0
#define KRB5_NT_PRINCIPAL  1
#define KRB5_NT_SRV_INST   2
#define KRB5_NT_SRV_HST    3

krb5_error_code krb5_init_context(krb5_context *context);
krb5_error_code krb5_init_secure_context(krb5_context *context);
void krb5_free_context(krb5_context context);
krb5_error_code krb5_set_default_realm(krb5_context context, const char *lrealm);
krb5_error_code krb5_get_default_realm(krb5_context context, char **lrealm);
void krb5_free_default_realm(krb5_context context, char *lrealm);

const char *krb5_get_error_message(krb5_context ctx, krb5_error_code code);
void krb5_free_error_message(krb5_context ctx, const char *msg);
void krb5_clear_error_message(krb5_context ctx);
void krb5_set_error_message(krb5_context ctx, krb5_error_code code, const char *fmt, ...);

krb5_error_code krb5_parse_name(krb5_context context, const char *name, krb5_principal *nprincipal);
krb5_error_code krb5_parse_name_flags(krb5_context context, const char *name, int flags, krb5_principal *nprincipal);
krb5_error_code krb5_unparse_name(krb5_context context, krb5_const_principal principal, char **name);
krb5_error_code krb5_unparse_name_ext(krb5_context context, krb5_const_principal principal, char **name, unsigned int *size);
void krb5_free_principal(krb5_context context, krb5_principal val);
void krb5_free_unparsed_name(krb5_context context, char *val);
krb5_error_code krb5_copy_principal(krb5_context context, krb5_const_principal inprinc, krb5_principal *outprinc);
krb5_boolean krb5_principal_compare(krb5_context context, krb5_const_principal princ1, krb5_const_principal princ2);
krb5_error_code krb5_build_principal(krb5_context context, krb5_principal *princ, unsigned int rlen, const char *realm, ...);
krb5_error_code krb5_sname_to_principal(krb5_context context, const char *hostname, const char *sname, krb5_int32 type, krb5_principal *ret_princ);

const char *krb5_cc_default_name(krb5_context context);
krb5_error_code krb5_cc_set_default_name(krb5_context context, const char *name);
krb5_error_code krb5_cc_default(krb5_context context, krb5_ccache *ccache);
krb5_error_code krb5_cc_resolve(krb5_context context, const char *name, krb5_ccache *cache);
krb5_error_code krb5_cc_close(krb5_context context, krb5_ccache cache);
const char *krb5_cc_get_name(krb5_context context, krb5_ccache cache);
const char *krb5_cc_get_type(krb5_context context, krb5_ccache cache);
krb5_error_code krb5_cc_get_principal(krb5_context context, krb5_ccache cache, krb5_principal *principal);
krb5_error_code krb5_cc_start_seq_get(krb5_context context, krb5_ccache cache, krb5_cc_cursor *cursor);
krb5_error_code krb5_cc_next_cred(krb5_context context, krb5_ccache cache, krb5_cc_cursor *cursor, krb5_creds *creds);
krb5_error_code krb5_cc_end_seq_get(krb5_context context, krb5_ccache cache, krb5_cc_cursor *cursor);
krb5_error_code krb5_cc_destroy(krb5_context context, krb5_ccache cache);
krb5_error_code krb5_cc_initialize(krb5_context context, krb5_ccache cache, krb5_principal principal);
krb5_error_code krb5_cc_store_cred(krb5_context context, krb5_ccache cache, krb5_creds *creds);

void krb5_free_data(krb5_context context, krb5_data *val);
void krb5_free_data_contents(krb5_context context, krb5_data *val);
krb5_error_code krb5_copy_data(krb5_context context, const krb5_data *indata, krb5_data **outdata);
void krb5_free_creds(krb5_context context, krb5_creds *val);
void krb5_free_cred_contents(krb5_context context, krb5_creds *val);
void krb5_free_keyblock(krb5_context context, krb5_keyblock *val);
void krb5_free_keyblock_contents(krb5_context context, krb5_keyblock *key);
krb5_error_code krb5_timeofday(krb5_context context, krb5_timestamp *timeret);
krb5_error_code krb5_us_timeofday(krb5_context context, krb5_timestamp *seconds, krb5_int32 *microseconds);

#ifdef __cplusplus
}
#endif

#endif /* _EDEN_KERBEROS_KRB5_H_ */
