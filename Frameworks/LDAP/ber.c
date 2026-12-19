/* SPDX-License-Identifier: MPL-2.0 */
/*
 * EdenOS LDAP.framework — LBER implementation (memory, BerValue, BerElement, BER codec).
 */

#include "lber.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char ber_pvt_opt_on = 1;

static __thread int g_ber_errno = 0;

#define BER_MAX_SEQ_DEPTH 32

struct berelement {
    unsigned char *buf;
    size_t cap;
    size_t len;
    size_t pos;
    int options;
    int owns_buf;
    size_t seq_pos[BER_MAX_SEQ_DEPTH];
    int seq_depth;
};

struct sockbuf {
    int fd;
    int max_incoming;
};

int *
ber_errno_addr(void)
{
    return &g_ber_errno;
}

/* --- Memory helpers --- */

void *
ber_memalloc(ber_len_t s)
{
    if (s == 0)
        return NULL;
    return malloc((size_t)s);
}

void *
ber_memcalloc(ber_len_t n, ber_len_t s)
{
    if (n == 0 || s == 0)
        return NULL;
    return calloc((size_t)n, (size_t)s);
}

void *
ber_memrealloc(void *p, ber_len_t s)
{
    if (s == 0) {
        free(p);
        return NULL;
    }
    return realloc(p, (size_t)s);
}

void
ber_memfree(void *p)
{
    free(p);
}

void
ber_memvfree(void **vector)
{
    if (!vector)
        return;
    for (size_t i = 0; vector[i] != NULL; i++)
        free(vector[i]);
    free(vector);
}

char *
ber_strdup(const char *s)
{
    if (!s)
        return NULL;
    size_t n = strlen(s) + 1;
    char *copy = (char *)malloc(n);
    if (copy)
        memcpy(copy, s, n);
    return copy;
}

/* --- BerValue helpers --- */

void
ber_bvfree(struct berval *bv)
{
    if (!bv)
        return;
    free(bv->bv_val);
    free(bv);
}

void
ber_bvecfree(struct berval **bv)
{
    if (!bv)
        return;
    for (size_t i = 0; bv[i] != NULL; i++)
        ber_bvfree(bv[i]);
    free(bv);
}

void
ber_bvarray_free(BerVarray p)
{
    if (!p)
        return;
    for (size_t i = 0; p[i].bv_val != NULL; i++)
        free(p[i].bv_val);
    free(p);
}

struct berval *
ber_dupbv(struct berval *dst, struct berval *src)
{
    if (!src)
        return NULL;
    struct berval *out = dst ? dst : (struct berval *)calloc(1, sizeof(*out));
    if (!out)
        return NULL;
    if (src->bv_val) {
        out->bv_val = (char *)malloc((size_t)src->bv_len + 1);
        if (!out->bv_val) {
            if (!dst)
                free(out);
            return NULL;
        }
        if (src->bv_len > 0)
            memcpy(out->bv_val, src->bv_val, (size_t)src->bv_len);
        out->bv_val[src->bv_len] = '\0';
        out->bv_len = src->bv_len;
    } else {
        out->bv_val = NULL;
        out->bv_len = 0;
    }
    return out;
}

struct berval *
ber_bvdup(struct berval *bv)
{
    return ber_dupbv(NULL, bv);
}

struct berval *
ber_mem2bv(const char *s, ber_len_t len, int dup, struct berval *bv)
{
    struct berval *out = bv ? bv : (struct berval *)calloc(1, sizeof(*out));
    if (!out)
        return NULL;
    if (!s) {
        out->bv_val = NULL;
        out->bv_len = 0;
        return out;
    }
    if (dup) {
        out->bv_val = (char *)malloc((size_t)len + 1);
        if (!out->bv_val) {
            if (!bv)
                free(out);
            return NULL;
        }
        if (len > 0)
            memcpy(out->bv_val, s, (size_t)len);
        out->bv_val[len] = '\0';
    } else {
        out->bv_val = (char *)s;
    }
    out->bv_len = len;
    return out;
}

struct berval *
ber_str2bv(const char *s, ber_len_t len, int dup, struct berval *bv)
{
    if (s && len == 0)
        len = (ber_len_t)strlen(s);
    return ber_mem2bv(s, len, dup, bv);
}

int
ber_bvecadd(struct berval ***bvec, struct berval *bv)
{
    if (!bvec)
        return -1;
    size_t count = 0;
    if (*bvec) {
        while ((*bvec)[count] != NULL)
            count++;
    }
    struct berval **nv = (struct berval **)realloc(*bvec, (count + 2) * sizeof(*nv));
    if (!nv)
        return -1;
    nv[count] = bv;
    nv[count + 1] = NULL;
    *bvec = nv;
    return (int)(count + 1);
}

int
ber_bvarray_add(BerVarray *p, struct berval *bv)
{
    if (!p || !bv)
        return -1;
    size_t count = 0;
    if (*p) {
        while ((*p)[count].bv_val != NULL)
            count++;
    }
    BerVarray na = (BerVarray)realloc(*p, (count + 2) * sizeof(struct berval));
    if (!na)
        return -1;
    na[count] = *bv;
    na[count + 1].bv_val = NULL;
    na[count + 1].bv_len = 0;
    *p = na;
    return 0;
}

/* --- Internal buffer helpers --- */

static int
ber_ensure(BerElement *ber, size_t extra)
{
    if (!ber)
        return -1;
    if (ber->len + extra <= ber->cap)
        return 0;
    size_t ncap = ber->cap ? ber->cap * 2 : 128;
    while (ncap < ber->len + extra)
        ncap *= 2;
    unsigned char *nb = (unsigned char *)realloc(ber->buf, ncap);
    if (!nb)
        return -1;
    ber->buf = nb;
    ber->cap = ncap;
    ber->owns_buf = 1;
    return 0;
}

static int
ber_append_bytes(BerElement *ber, const void *data, size_t n)
{
    if (ber_ensure(ber, n) != 0)
        return -1;
    if (n > 0)
        memcpy(ber->buf + ber->len, data, n);
    ber->len += n;
    return 0;
}

static int
ber_append_tag_len(BerElement *ber, ber_tag_t tag, size_t len)
{
    unsigned char hdr[16];
    size_t idx = 0;
    hdr[idx++] = (unsigned char)(tag & 0xffU);
    if (len < 0x80) {
        hdr[idx++] = (unsigned char)len;
    } else {
        unsigned char lbuf[sizeof(size_t)];
        size_t lcnt = 0;
        size_t tmp = len;
        while (tmp > 0) {
            lbuf[lcnt++] = (unsigned char)(tmp & 0xffU);
            tmp >>= 8;
        }
        hdr[idx++] = (unsigned char)(0x80U | lcnt);
        for (size_t i = lcnt; i > 0; i--)
            hdr[idx++] = lbuf[i - 1];
    }
    return ber_append_bytes(ber, hdr, idx);
}

static int
ber_read_tag_len(BerElement *ber, ber_tag_t *tag_out, ber_len_t *len_out, int advance)
{
    if (!ber || !ber->buf || ber->pos >= ber->len)
        return -1;
    size_t p = ber->pos;
    ber_tag_t tag = ber->buf[p++];
    if (p >= ber->len)
        return -1;
    unsigned char lb = ber->buf[p++];
    ber_len_t len = 0;
    if ((lb & 0x80U) == 0) {
        len = lb;
    } else {
        size_t nbytes = lb & 0x7fU;
        if (nbytes == 0 || nbytes > sizeof(ber_len_t) || p + nbytes > ber->len)
            return -1;
        for (size_t i = 0; i < nbytes; i++)
            len = (len << 8) | ber->buf[p++];
    }
    if (p + len > ber->len)
        return -1;
    if (tag_out)
        *tag_out = tag;
    if (len_out)
        *len_out = len;
    if (advance)
        ber->pos = p;
    return 0;
}

/* --- BerElement lifecycle --- */

BerElement *
ber_alloc_t(int options)
{
    BerElement *ber = (BerElement *)calloc(1, sizeof(*ber));
    if (!ber)
        return NULL;
    ber->options = options;
    ber->owns_buf = 1;
    return ber;
}

BerElement *
ber_alloc(void)
{
    return ber_alloc_t(0);
}

BerElement *
der_alloc(void)
{
    return ber_alloc_t(LBER_USE_DER);
}

void
ber_init2(BerElement *ber, struct berval *bv, int options)
{
    if (!ber)
        return;
    memset(ber, 0, sizeof(*ber));
    ber->options = options;
    if (bv && bv->bv_val && bv->bv_len > 0) {
        ber->buf = (unsigned char *)bv->bv_val;
        ber->len = (size_t)bv->bv_len;
        ber->cap = (size_t)bv->bv_len;
        ber->owns_buf = 0;
    }
}

void
ber_init_w_nullc(BerElement *ber, int options)
{
    ber_init2(ber, NULL, options);
}

BerElement *
ber_init(struct berval *bv)
{
    BerElement *ber = ber_alloc_t(0);
    if (!ber)
        return NULL;
    if (bv && bv->bv_val && bv->bv_len > 0) {
        if (ber_append_bytes(ber, bv->bv_val, (size_t)bv->bv_len) != 0) {
            free(ber);
            return NULL;
        }
    }
    return ber;
}

void
ber_free_buf(BerElement *ber)
{
    if (!ber)
        return;
    if (ber->owns_buf)
        free(ber->buf);
    ber->buf = NULL;
    ber->cap = 0;
    ber->len = 0;
    ber->pos = 0;
}

void
ber_free(BerElement *ber, int freebuf)
{
    if (!ber)
        return;
    if (freebuf)
        ber_free_buf(ber);
    free(ber);
}

BerElement *
ber_dup(BerElement *ber)
{
    if (!ber)
        return NULL;
    BerElement *copy = ber_alloc_t(ber->options);
    if (!copy)
        return NULL;
    if (ber->len > 0 && ber->buf) {
        if (ber_append_bytes(copy, ber->buf, ber->len) != 0) {
            ber_free(copy, 1);
            return NULL;
        }
        copy->pos = ber->pos;
    }
    return copy;
}

void
ber_reset(BerElement *ber, int was_writing)
{
    if (!ber)
        return;
    (void)was_writing;
    ber->pos = 0;
}

int
ber_flatten2(BerElement *ber, struct berval *bv, int alloc)
{
    if (!ber || !bv)
        return -1;
    if (alloc) {
        bv->bv_val = (char *)malloc(ber->len + 1);
        if (!bv->bv_val)
            return -1;
        if (ber->len > 0 && ber->buf)
            memcpy(bv->bv_val, ber->buf, ber->len);
        bv->bv_val[ber->len] = '\0';
        bv->bv_len = (ber_len_t)ber->len;
    } else {
        bv->bv_val = (char *)ber->buf;
        bv->bv_len = (ber_len_t)ber->len;
    }
    return 0;
}

int
ber_flatten(BerElement *ber, struct berval **bvPtr)
{
    if (!ber || !bvPtr)
        return -1;
    struct berval *bv = (struct berval *)calloc(1, sizeof(*bv));
    if (!bv)
        return -1;
    if (ber_flatten2(ber, bv, 1) != 0) {
        free(bv);
        return -1;
    }
    *bvPtr = bv;
    return 0;
}

ber_len_t
ber_remaining(BerElement *ber)
{
    if (!ber || ber->pos >= ber->len)
        return 0;
    return (ber_len_t)(ber->len - ber->pos);
}

/* --- Options & I/O --- */

int
ber_get_option(void *item, int option, void *outvalue)
{
    (void)item;
    if (!outvalue)
        return LBER_OPT_ERROR;
    if (option == LBER_OPT_DEBUG_LEVEL) {
        *(int *)outvalue = 0;
        return LBER_OPT_SUCCESS;
    }
    return LBER_OPT_ERROR;
}

int
ber_set_option(void *item, int option, const void *invalue)
{
    (void)item;
    (void)invalue;
    if (option == LBER_OPT_DEBUG_LEVEL)
        return LBER_OPT_SUCCESS;
    return LBER_OPT_SUCCESS;
}

ber_slen_t
ber_read(BerElement *ber, char *buf, ber_len_t len)
{
    if (!ber || !buf)
        return -1;
    size_t avail = ber->pos < ber->len ? (ber->len - ber->pos) : 0;
    size_t n = (size_t)len < avail ? (size_t)len : avail;
    if (n > 0) {
        memcpy(buf, ber->buf + ber->pos, n);
        ber->pos += n;
    }
    return (ber_slen_t)n;
}

ber_slen_t
ber_write(BerElement *ber, const char *buf, ber_len_t len, int zero)
{
    (void)zero;
    if (!ber || (!buf && len > 0))
        return -1;
    if (ber_append_bytes(ber, buf, (size_t)len) != 0)
        return -1;
    return (ber_slen_t)len;
}

int
ber_flush(Sockbuf *sb, BerElement *ber, int freeit)
{
    (void)sb;
    if (freeit && ber)
        ber_free_buf(ber);
    return 0;
}

/* --- Encoding --- */

int
ber_put_int(BerElement *ber, ber_int_t num, ber_tag_t tag)
{
    if (!ber)
        return -1;
    if (tag == LBER_DEFAULT)
        tag = LBER_INTEGER;
    unsigned char bytes[sizeof(ber_int_t)];
    int n = 0;
    uint32_t u = (uint32_t)num;
    for (int i = (int)sizeof(ber_int_t) - 1; i >= 0; i--)
        bytes[n++] = (unsigned char)((u >> (i * 8)) & 0xffU);
    int start = 0;
    while (start < n - 1) {
        if (bytes[start] == 0x00 && (bytes[start + 1] & 0x80U) == 0)
            start++;
        else if (bytes[start] == 0xff && (bytes[start + 1] & 0x80U) != 0)
            start++;
        else
            break;
    }
    size_t outlen = (size_t)(n - start);
    if (ber_append_tag_len(ber, tag, outlen) != 0)
        return -1;
    if (ber_append_bytes(ber, bytes + start, outlen) != 0)
        return -1;
    return (int)outlen;
}

int
ber_put_enum(BerElement *ber, ber_int_t num, ber_tag_t tag)
{
    if (tag == LBER_DEFAULT)
        tag = LBER_ENUMERATED;
    return ber_put_int(ber, num, tag);
}

int
ber_put_boolean(BerElement *ber, ber_int_t boolval, ber_tag_t tag)
{
    if (!ber)
        return -1;
    if (tag == LBER_DEFAULT)
        tag = LBER_BOOLEAN;
    unsigned char v = boolval ? 0xffU : 0x00U;
    if (ber_append_tag_len(ber, tag, 1) != 0)
        return -1;
    if (ber_append_bytes(ber, &v, 1) != 0)
        return -1;
    return 1;
}

int
ber_put_null(BerElement *ber, ber_tag_t tag)
{
    if (!ber)
        return -1;
    if (tag == LBER_DEFAULT)
        tag = LBER_NULL;
    if (ber_append_tag_len(ber, tag, 0) != 0)
        return -1;
    return 0;
}

int
ber_put_ostring(BerElement *ber, const char *str, ber_len_t len, ber_tag_t tag)
{
    if (!ber)
        return -1;
    if (tag == LBER_DEFAULT)
        tag = LBER_OCTETSTRING;
    if (ber_append_tag_len(ber, tag, (size_t)len) != 0)
        return -1;
    if (len > 0 && ber_append_bytes(ber, str, (size_t)len) != 0)
        return -1;
    return (int)len;
}

int
ber_put_string(BerElement *ber, const char *str, ber_tag_t tag)
{
    if (!str)
        return ber_put_ostring(ber, "", 0, tag);
    return ber_put_ostring(ber, str, (ber_len_t)strlen(str), tag);
}

int
ber_put_berval(BerElement *ber, struct berval *bv, ber_tag_t tag)
{
    if (!bv)
        return ber_put_ostring(ber, "", 0, tag);
    return ber_put_ostring(ber, bv->bv_val, bv->bv_len, tag);
}

int
ber_put_bitstring(BerElement *ber, const char *str, ber_len_t bitlen, ber_tag_t tag)
{
    if (!ber)
        return -1;
    if (tag == LBER_DEFAULT)
        tag = LBER_BITSTRING;
    size_t nbytes = (size_t)((bitlen + 7) / 8);
    unsigned char unused = (unsigned char)((8 - (bitlen % 8)) % 8);
    if (ber_append_tag_len(ber, tag, nbytes + 1) != 0)
        return -1;
    if (ber_append_bytes(ber, &unused, 1) != 0)
        return -1;
    if (nbytes > 0 && ber_append_bytes(ber, str, nbytes) != 0)
        return -1;
    return (int)(nbytes + 1);
}

static int
ber_start_container(BerElement *ber, ber_tag_t tag)
{
    if (!ber || ber->seq_depth >= BER_MAX_SEQ_DEPTH)
        return -1;
    ber->seq_pos[ber->seq_depth++] = ber->len;
    /* Reserve 2 bytes: tag + 1-byte placeholder length (patched in ber_put_seq/set). */
    if (ber_append_tag_len(ber, tag, 0) != 0) {
        ber->seq_depth--;
        return -1;
    }
    return 0;
}

static int
ber_end_container(BerElement *ber)
{
    if (!ber || ber->seq_depth <= 0)
        return -1;
    size_t hdr_pos = ber->seq_pos[--ber->seq_depth];
    size_t body_start = hdr_pos + 2;
    if (body_start > ber->len)
        return -1;
    size_t body_len = ber->len - body_start;
    if (body_len < 0x80) {
        ber->buf[hdr_pos + 1] = (unsigned char)body_len;
        return 0;
    }
    unsigned char lbuf[sizeof(size_t)];
    size_t lcnt = 0;
    size_t tmp = body_len;
    while (tmp > 0) {
        lbuf[lcnt++] = (unsigned char)(tmp & 0xffU);
        tmp >>= 8;
    }
    if (ber_ensure(ber, lcnt) != 0)
        return -1;
    memmove(ber->buf + body_start + lcnt, ber->buf + body_start, body_len);
    ber->buf[hdr_pos + 1] = (unsigned char)(0x80U | lcnt);
    for (size_t i = 0; i < lcnt; i++)
        ber->buf[hdr_pos + 2 + i] = lbuf[lcnt - 1 - i];
    ber->len += lcnt;
    return 0;
}

int
ber_start_seq(BerElement *ber, ber_tag_t tag)
{
    if (tag == LBER_DEFAULT)
        tag = LBER_SEQUENCE;
    return ber_start_container(ber, tag);
}

int
ber_start_set(BerElement *ber, ber_tag_t tag)
{
    if (tag == LBER_DEFAULT)
        tag = LBER_SET;
    return ber_start_container(ber, tag);
}

int
ber_put_seq(BerElement *ber)
{
    return ber_end_container(ber);
}

int
ber_put_set(BerElement *ber)
{
    return ber_end_container(ber);
}

int
ber_printf(BerElement *ber, const char *fmt, ...)
{
    if (!ber || !fmt)
        return -1;
    va_list ap;
    va_start(ap, fmt);
    ber_tag_t tag = LBER_DEFAULT;
    int rc = 0;
    for (const char *p = fmt; *p && rc >= 0; p++) {
        switch (*p) {
        case 't':
            tag = (ber_tag_t)va_arg(ap, ber_tag_t);
            break;
        case 'b':
            rc = ber_put_boolean(ber, va_arg(ap, ber_int_t), tag);
            tag = LBER_DEFAULT;
            break;
        case 'i':
            rc = ber_put_int(ber, va_arg(ap, ber_int_t), tag);
            tag = LBER_DEFAULT;
            break;
        case 'e':
            rc = ber_put_enum(ber, va_arg(ap, ber_int_t), tag);
            tag = LBER_DEFAULT;
            break;
        case 'n':
            rc = ber_put_null(ber, tag);
            tag = LBER_DEFAULT;
            break;
        case 's':
            rc = ber_put_string(ber, va_arg(ap, const char *), tag);
            tag = LBER_DEFAULT;
            break;
        case 'o': {
            const char *s = va_arg(ap, const char *);
            ber_len_t l = va_arg(ap, ber_len_t);
            rc = ber_put_ostring(ber, s, l, tag);
            tag = LBER_DEFAULT;
            break;
        }
        case 'O':
            rc = ber_put_berval(ber, va_arg(ap, struct berval *), tag);
            tag = LBER_DEFAULT;
            break;
        case '{':
            rc = ber_start_seq(ber, tag);
            tag = LBER_DEFAULT;
            break;
        case '}':
            rc = ber_put_seq(ber);
            break;
        case '[':
            rc = ber_start_set(ber, tag);
            tag = LBER_DEFAULT;
            break;
        case ']':
            rc = ber_put_set(ber);
            break;
        default:
            break;
        }
    }
    va_end(ap);
    return rc < 0 ? -1 : 0;
}

/* --- Decoding --- */

ber_tag_t
ber_get_tag(BerElement *ber)
{
    if (!ber || !ber->buf || ber->pos >= ber->len)
        return LBER_ERROR;
    return (ber_tag_t)ber->buf[ber->pos++];
}

ber_tag_t
ber_peek_tag(BerElement *ber, ber_len_t *len)
{
    ber_tag_t tag = LBER_ERROR;
    ber_len_t l = 0;
    if (ber_read_tag_len(ber, &tag, &l, 0) != 0)
        return LBER_ERROR;
    if (len)
        *len = l;
    return tag;
}

ber_tag_t
ber_skip_tag(BerElement *ber, ber_len_t *len)
{
    ber_tag_t tag = LBER_ERROR;
    ber_len_t l = 0;
    if (ber_read_tag_len(ber, &tag, &l, 1) != 0)
        return LBER_ERROR;
    if (len)
        *len = l;
    return tag;
}

ber_tag_t
ber_get_int(BerElement *ber, ber_int_t *num)
{
    ber_tag_t tag = LBER_ERROR;
    ber_len_t len = 0;
    if (ber_read_tag_len(ber, &tag, &len, 1) != 0 || len == 0 || len > sizeof(ber_int_t))
        return LBER_ERROR;
    int32_t v = (ber->buf[ber->pos] & 0x80U) ? -1 : 0;
    for (ber_len_t i = 0; i < len; i++)
        v = (int32_t)(((uint32_t)v << 8) | ber->buf[ber->pos++]);
    if (num)
        *num = (ber_int_t)v;
    return tag;
}

ber_tag_t
ber_get_enum(BerElement *ber, ber_int_t *num)
{
    return ber_get_int(ber, num);
}

ber_tag_t
ber_get_boolean(BerElement *ber, ber_int_t *boolval)
{
    ber_tag_t tag = LBER_ERROR;
    ber_len_t len = 0;
    if (ber_read_tag_len(ber, &tag, &len, 1) != 0 || len != 1)
        return LBER_ERROR;
    unsigned char v = ber->buf[ber->pos++];
    if (boolval)
        *boolval = v ? 1 : 0;
    return tag;
}

ber_tag_t
ber_get_null(BerElement *ber)
{
    ber_tag_t tag = LBER_ERROR;
    ber_len_t len = 0;
    if (ber_read_tag_len(ber, &tag, &len, 1) != 0 || len != 0)
        return LBER_ERROR;
    return tag;
}

ber_tag_t
ber_get_stringb(BerElement *ber, char *buf, ber_len_t *len)
{
    ber_tag_t tag = LBER_ERROR;
    ber_len_t l = 0;
    if (!buf || !len || ber_read_tag_len(ber, &tag, &l, 1) != 0)
        return LBER_ERROR;
    if (l > *len)
        return LBER_ERROR;
    memcpy(buf, ber->buf + ber->pos, (size_t)l);
    ber->pos += (size_t)l;
    *len = l;
    return tag;
}

ber_tag_t
ber_get_stringbv(BerElement *ber, struct berval *bv, int option)
{
    ber_tag_t tag = LBER_ERROR;
    ber_len_t l = 0;
    if (!bv || ber_read_tag_len(ber, &tag, &l, 1) != 0)
        return LBER_ERROR;
    if (option) {
        bv->bv_val = (char *)malloc((size_t)l + 1);
        if (!bv->bv_val)
            return LBER_ERROR;
        if (l > 0)
            memcpy(bv->bv_val, ber->buf + ber->pos, (size_t)l);
        bv->bv_val[l] = '\0';
    } else {
        bv->bv_val = (char *)(ber->buf + ber->pos);
    }
    bv->bv_len = l;
    ber->pos += (size_t)l;
    return tag;
}

ber_tag_t
ber_get_stringa(BerElement *ber, char **buf)
{
    struct berval bv;
    if (!buf)
        return LBER_ERROR;
    ber_tag_t tag = ber_get_stringbv(ber, &bv, 1);
    if (tag == LBER_ERROR)
        return LBER_ERROR;
    *buf = bv.bv_val;
    return tag;
}

ber_tag_t
ber_get_stringal(BerElement *ber, struct berval **bv)
{
    if (!bv)
        return LBER_ERROR;
    struct berval *out = (struct berval *)calloc(1, sizeof(*out));
    if (!out)
        return LBER_ERROR;
    ber_tag_t tag = ber_get_stringbv(ber, out, 1);
    if (tag == LBER_ERROR) {
        free(out);
        return LBER_ERROR;
    }
    *bv = out;
    return tag;
}

ber_tag_t
ber_get_bitstringa(BerElement *ber, char **buf, ber_len_t *len)
{
    ber_tag_t tag = LBER_ERROR;
    ber_len_t l = 0;
    if (!buf || !len || ber_read_tag_len(ber, &tag, &l, 1) != 0 || l < 1)
        return LBER_ERROR;
    unsigned char unused = ber->buf[ber->pos++];
    ber_len_t nbytes = l - 1;
    char *out = (char *)malloc((size_t)nbytes + 1);
    if (!out)
        return LBER_ERROR;
    if (nbytes > 0)
        memcpy(out, ber->buf + ber->pos, (size_t)nbytes);
    out[nbytes] = '\0';
    ber->pos += (size_t)nbytes;
    *buf = out;
    *len = nbytes * 8 - (unused <= 7 ? unused : 0);
    return tag;
}

ber_tag_t
ber_first_element(BerElement *ber, ber_len_t *len, char **last)
{
    ber_len_t seqlen = 0;
    if (ber_skip_tag(ber, &seqlen) == LBER_ERROR)
        return LBER_DEFAULT;
    if (last)
        *last = (char *)(ber->buf + ber->pos + seqlen);
    return ber_next_element(ber, len, last ? *last : NULL);
}

ber_tag_t
ber_next_element(BerElement *ber, ber_len_t *len, char *last)
{
    if (!ber || !ber->buf || ber->pos >= ber->len)
        return LBER_DEFAULT;
    if (last && (ber->buf + ber->pos) >= (unsigned char *)last)
        return LBER_DEFAULT;
    return ber_peek_tag(ber, len);
}

ber_tag_t
ber_get_next(Sockbuf *sb, ber_len_t *len, BerElement *ber)
{
    (void)sb;
    (void)len;
    (void)ber;
    errno = ENOTCONN;
    return LBER_ERROR;
}

ber_tag_t
ber_scanf(BerElement *ber, const char *fmt, ...)
{
    if (!ber || !fmt)
        return LBER_ERROR;
    va_list ap;
    va_start(ap, fmt);
    ber_tag_t rc = LBER_DEFAULT;
    for (const char *p = fmt; *p; p++) {
        switch (*p) {
        case 'i':
            rc = ber_get_int(ber, va_arg(ap, ber_int_t *));
            break;
        case 'e':
            rc = ber_get_enum(ber, va_arg(ap, ber_int_t *));
            break;
        case 'b':
            rc = ber_get_boolean(ber, va_arg(ap, ber_int_t *));
            break;
        case 'n':
            rc = ber_get_null(ber);
            break;
        case 'a':
            rc = ber_get_stringa(ber, va_arg(ap, char **));
            break;
        case 'o':
            rc = ber_get_stringbv(ber, va_arg(ap, struct berval *), 1);
            break;
        case '{':
        case '[': {
            ber_len_t l = 0;
            rc = ber_skip_tag(ber, &l);
            break;
        }
        case '}':
        case ']':
            break;
        case 'x': {
            ber_len_t l = 0;
            rc = ber_skip_tag(ber, &l);
            if (rc != LBER_ERROR)
                ber->pos += (size_t)l;
            break;
        }
        default:
            break;
        }
        if (rc == LBER_ERROR)
            break;
    }
    va_end(ap);
    return rc;
}

/* --- Sockbuf & debug --- */

Sockbuf *
ber_sockbuf_alloc(void)
{
    Sockbuf *sb = (Sockbuf *)calloc(1, sizeof(*sb));
    if (sb)
        sb->fd = -1;
    return sb;
}

void
ber_sockbuf_free(Sockbuf *sb)
{
    free(sb);
}

int
ber_sockbuf_ctrl(Sockbuf *sb, int opt, void *arg)
{
    (void)sb;
    (void)opt;
    (void)arg;
    return 0;
}

int
ber_sockbuf_add_io(Sockbuf *sb, void *sbio, int layer, void *arg)
{
    (void)sb;
    (void)sbio;
    (void)layer;
    (void)arg;
    return 0;
}

int
ber_sockbuf_remove_io(Sockbuf *sb, void *sbio, int layer)
{
    (void)sb;
    (void)sbio;
    (void)layer;
    return 0;
}

void ber_bprint(const char *data, ber_len_t len) { (void)data; (void)len; }
void ber_dump(BerElement *ber, int inout) { (void)ber; (void)inout; }
void ber_sos_dump(BerElement *ber) { (void)ber; }
void ber_error_print(const char *data) { (void)data; }
