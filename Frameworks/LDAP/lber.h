/* SPDX-License-Identifier: MPL-2.0 */
/*
 * EdenOS LDAP.framework — OpenLDAP 2.4 / macOS ABI-compatible LBER C header.
 */

#ifndef _EDEN_LBER_H
#define _EDEN_LBER_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int ber_int_t;
typedef signed int ber_sint_t;
typedef unsigned int ber_uint_t;
typedef unsigned long ber_tag_t;
typedef int ber_socket_t;
typedef unsigned long ber_len_t;
typedef signed long ber_slen_t;

#define LBER_DEFAULT    ((ber_tag_t) ~0UL)
#define LBER_ERROR      ((ber_tag_t) ~0UL)
#define LBER_END_OF_SEQORSET ((ber_tag_t) ~1UL)

#define LBER_BOOLEAN    ((ber_tag_t) 0x01UL)
#define LBER_INTEGER    ((ber_tag_t) 0x02UL)
#define LBER_BITSTRING  ((ber_tag_t) 0x03UL)
#define LBER_OCTETSTRING ((ber_tag_t) 0x04UL)
#define LBER_NULL       ((ber_tag_t) 0x05UL)
#define LBER_ENUMERATED ((ber_tag_t) 0x0aUL)
#define LBER_SEQUENCE   ((ber_tag_t) 0x30UL)
#define LBER_SET        ((ber_tag_t) 0x31UL)

#define LBER_USE_DER    0x01

#define LBER_OPT_DEBUG_LEVEL    0x5001
#define LBER_OPT_LOG_PRINT_FN   0x5002
#define LBER_OPT_MEMORY_FNS     0x5003
#define LBER_OPT_ERROR_STRING   0x5004
#define LBER_OPT_LOG_PRINT_FILE 0x5005
#define LBER_OPT_MEMORY_INUSE   0x5006
#define LBER_OPT_LOG_PROC       0x5007

#define LBER_OPT_SUCCESS        0
#define LBER_OPT_ERROR          (-1)

typedef struct berval {
    ber_len_t bv_len;
    char *bv_val;
} BerValue;

typedef BerValue *BerVarray;

typedef struct berelement BerElement;
typedef struct sockbuf Sockbuf;

extern char ber_pvt_opt_on;
#define LBER_OPT_ON ((void *)&ber_pvt_opt_on)
#define LBER_OPT_OFF ((void *)0)

/* Memory helpers */
void *ber_memalloc(ber_len_t s);
void *ber_memcalloc(ber_len_t n, ber_len_t s);
void *ber_memrealloc(void *p, ber_len_t s);
void ber_memfree(void *p);
void ber_memvfree(void **vector);
char *ber_strdup(const char *s);

/* BerValue helpers */
void ber_bvfree(struct berval *bv);
void ber_bvecfree(struct berval **bv);
void ber_bvarray_free(BerVarray p);
struct berval *ber_bvdup(struct berval *bv);
struct berval *ber_dupbv(struct berval *dst, struct berval *src);
struct berval *ber_str2bv(const char *s, ber_len_t len, int dup, struct berval *bv);
struct berval *ber_mem2bv(const char *s, ber_len_t len, int dup, struct berval *bv);
int ber_bvecadd(struct berval ***bvec, struct berval *bv);
int ber_bvarray_add(BerVarray *p, struct berval *bv);

/* BerElement lifecycle */
BerElement *ber_alloc(void);
BerElement *ber_alloc_t(int options);
BerElement *der_alloc(void);
BerElement *ber_init(struct berval *bv);
void ber_init2(BerElement *ber, struct berval *bv, int options);
void ber_init_w_nullc(BerElement *ber, int options);
void ber_free(BerElement *ber, int freebuf);
void ber_free_buf(BerElement *ber);
BerElement *ber_dup(BerElement *ber);
void ber_reset(BerElement *ber, int was_writing);
int ber_flatten(BerElement *ber, struct berval **bvPtr);
int ber_flatten2(BerElement *ber, struct berval *bv, int alloc);
ber_len_t ber_remaining(BerElement *ber);
int *ber_errno_addr(void);

/* Options & I/O */
int ber_get_option(void *item, int option, void *outvalue);
int ber_set_option(void *item, int option, const void *invalue);
ber_slen_t ber_read(BerElement *ber, char *buf, ber_len_t len);
ber_slen_t ber_write(BerElement *ber, const char *buf, ber_len_t len, int zero);
int ber_flush(Sockbuf *sb, BerElement *ber, int freeit);

/* Encoding */
int ber_put_int(BerElement *ber, ber_int_t num, ber_tag_t tag);
int ber_put_enum(BerElement *ber, ber_int_t num, ber_tag_t tag);
int ber_put_boolean(BerElement *ber, ber_int_t boolval, ber_tag_t tag);
int ber_put_null(BerElement *ber, ber_tag_t tag);
int ber_put_ostring(BerElement *ber, const char *str, ber_len_t len, ber_tag_t tag);
int ber_put_string(BerElement *ber, const char *str, ber_tag_t tag);
int ber_put_berval(BerElement *ber, struct berval *bv, ber_tag_t tag);
int ber_put_bitstring(BerElement *ber, const char *str, ber_len_t bitlen, ber_tag_t tag);
int ber_start_seq(BerElement *ber, ber_tag_t tag);
int ber_start_set(BerElement *ber, ber_tag_t tag);
int ber_put_seq(BerElement *ber);
int ber_put_set(BerElement *ber);
int ber_printf(BerElement *ber, const char *fmt, ...);

/* Decoding */
ber_tag_t ber_get_tag(BerElement *ber);
ber_tag_t ber_peek_tag(BerElement *ber, ber_len_t *len);
ber_tag_t ber_skip_tag(BerElement *ber, ber_len_t *len);
ber_tag_t ber_get_int(BerElement *ber, ber_int_t *num);
ber_tag_t ber_get_enum(BerElement *ber, ber_int_t *num);
ber_tag_t ber_get_boolean(BerElement *ber, ber_int_t *boolval);
ber_tag_t ber_get_null(BerElement *ber);
ber_tag_t ber_get_stringb(BerElement *ber, char *buf, ber_len_t *len);
ber_tag_t ber_get_stringbv(BerElement *ber, struct berval *bv, int option);
ber_tag_t ber_get_stringa(BerElement *ber, char **buf);
ber_tag_t ber_get_stringal(BerElement *ber, struct berval **bv);
ber_tag_t ber_get_bitstringa(BerElement *ber, char **buf, ber_len_t *len);
ber_tag_t ber_first_element(BerElement *ber, ber_len_t *len, char **last);
ber_tag_t ber_next_element(BerElement *ber, ber_len_t *len, char *last);
ber_tag_t ber_get_next(Sockbuf *sb, ber_len_t *len, BerElement *ber);
ber_tag_t ber_scanf(BerElement *ber, const char *fmt, ...);

/* Sockbuf & debug */
Sockbuf *ber_sockbuf_alloc(void);
void ber_sockbuf_free(Sockbuf *sb);
int ber_sockbuf_ctrl(Sockbuf *sb, int opt, void *arg);
int ber_sockbuf_add_io(Sockbuf *sb, void *sbio, int layer, void *arg);
int ber_sockbuf_remove_io(Sockbuf *sb, void *sbio, int layer);
void ber_bprint(const char *data, ber_len_t len);
void ber_dump(BerElement *ber, int inout);
void ber_sos_dump(BerElement *ber);
void ber_error_print(const char *data);

#ifdef __cplusplus
}
#endif

#endif /* _EDEN_LBER_H */
