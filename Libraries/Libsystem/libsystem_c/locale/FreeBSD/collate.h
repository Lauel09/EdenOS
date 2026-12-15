/*-
 * Copyright (c) 1995 Alex Tatmanjants <alex@elvisti.kiev.ua>
 *		at Electronni Visti IA, Kiev, Ukraine.
 *			All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 * $FreeBSD: src/lib/libc/locale/collate.h,v 1.15 2005/02/27 20:31:13 ru Exp $
 */

#ifndef _COLLATE_H_
#define	_COLLATE_H_

#include <sys/cdefs.h>
#ifndef __LIBC__
#include <sys/types.h>
#endif /* !__LIBC__ */
#include <limits.h>

/* File-scope tag: a struct first named in a prototype parameter list would
 * get prototype scope and be a different type from the one in
 * xlocale_private.h. */
struct __xlocale_st_collate;

/*
 * Apple Libc locale/FreeBSD/collate.h: the "DARWIN 1.0" LC_COLLATE format
 * carries up to ten weights and 24-wide collating strings.  COLL_WEIGHTS_MAX
 * comes from <sys/syslimits.h> as 2 (the legacy count); the internal tables
 * here are sized for the modern format like Apple's.
 * Apple: apple-oss-distributions/Libc/main/locale/FreeBSD/collate.h
 */
#if COLL_WEIGHTS_MAX < 10
#undef COLL_WEIGHTS_MAX
#define COLL_WEIGHTS_MAX 10
#endif
#define LEGACY_COLL_WEIGHTS_MAX 2
#define COLLATE_STR_LEN 24
#define LEGACY_COLLATE_STR_LEN 10
#define STR_LEN COLLATE_STR_LEN
#define TABLE_SIZE 100
#define COLLATE_VERSION    "1.0\n"
#define COLLATE_VERSION1_1 "1.1\n"
#define COLLATE_VERSION1_1A "1.1A\n"
#define COLLATE_VERSION1_2 "1.2\n"

#define COLLATE_FMT_VERSION_LEN 12
#define COLLATE_FMT_VERSION "DARWIN 1.0\n"
#define XLOCALE_DEF_VERSION_LEN 12

/* see discussion in string/FreeBSD/strxfrm for this value */
#define COLLATE_MAX_PRIORITY 0x7fffffff	/* max signed value */

#define DIRECTIVE_UNDEF 0x00
#define DIRECTIVE_FORWARD 0x01
#define DIRECTIVE_BACKWARD 0x02
#define DIRECTIVE_POSITION 0x04
#define DIRECTIVE_UNDEFINED 0x08	/* special last weight for UNDEFINED */

#define DIRECTIVE_DIRECTION_MASK (DIRECTIVE_FORWARD | DIRECTIVE_BACKWARD)

#define COLLATE_SUBST_DUP 0x0001
#define COLLATE_SUBST_PRIORITY 0x40000000	/* bit indicates subst table */

#define IGNORE_EQUIV_CLASS 1

struct __collate_st_info {
	__uint8_t directive[COLL_WEIGHTS_MAX];
	__uint8_t flags;
#if __DARWIN_BYTE_ORDER == __DARWIN_LITTLE_ENDIAN
	__uint8_t directive_count:4;
	__uint8_t chain_max_len:4;
#else
	__uint8_t chain_max_len:4;
	__uint8_t directive_count:4;
#endif
	__int32_t undef_pri[COLL_WEIGHTS_MAX];
	__int32_t subst_count[COLL_WEIGHTS_MAX];
	__int32_t pri_count[COLL_WEIGHTS_MAX];
	__int32_t chain_count;
	__int32_t large_pri_count;
};

struct __collate_st_legacy_info {
	__uint8_t directive[LEGACY_COLL_WEIGHTS_MAX];
	__uint8_t flags;
#if __DARWIN_BYTE_ORDER == __DARWIN_LITTLE_ENDIAN
	__uint8_t directive_count:4;
	__uint8_t chain_max_len:4;
#else
	__uint8_t chain_max_len:4;
	__uint8_t directive_count:4;
#endif
	__int32_t undef_pri[LEGACY_COLL_WEIGHTS_MAX];
	__int32_t subst_count[LEGACY_COLL_WEIGHTS_MAX];
	__int32_t chain_count;
	__int32_t large_pri_count;
};

struct __collate_st_char_pri {
	__int32_t pri[COLL_WEIGHTS_MAX];
};
struct __collate_st_chain_pri {
	__darwin_wchar_t str[COLLATE_STR_LEN];
	__int32_t pri[COLL_WEIGHTS_MAX];
};
struct __collate_st_large_char_pri {
	__int32_t val;
	struct __collate_st_char_pri pri;
};
struct __collate_st_subst {
	__int32_t val;
	__darwin_wchar_t str[COLLATE_STR_LEN];
};

struct __collate_st_legacy_char_pri {
	__int32_t pri[LEGACY_COLL_WEIGHTS_MAX];
};
struct __collate_st_legacy_chain_pri {
	__darwin_wchar_t str[LEGACY_COLLATE_STR_LEN];
	__int32_t pri[LEGACY_COLL_WEIGHTS_MAX];
};
struct __collate_st_legacy_large_char_pri {
	__int32_t val;
	struct __collate_st_legacy_char_pri pri;
};
struct __collate_st_legacy_subst {
	__int32_t val;
	__darwin_wchar_t str[LEGACY_COLLATE_STR_LEN];
};

#ifndef __LIBC__
extern int __collate_load_error;
extern int __collate_substitute_nontrivial;
#define __collate_char_pri_table (*__collate_char_pri_table_ptr)
extern struct __collate_st_char_pri __collate_char_pri_table[UCHAR_MAX + 1];
extern struct __collate_st_chain_pri *__collate_chain_pri_table;
extern __int32_t *__collate_chain_equiv_table;
extern struct __collate_st_info __collate_info;
#endif /* !__LIBC__ */

__BEGIN_DECLS
#ifdef __LIBC__
__darwin_wchar_t	*__collate_mbstowcs(const char *, locale_t);
__darwin_wchar_t	*__collate_wcsdup(const __darwin_wchar_t *);
__darwin_wchar_t	*__collate_substitute(const __darwin_wchar_t *, int, locale_t);
int	__collate_load_tables(const char *, locale_t);
void	__collate_lookup_l(const __darwin_wchar_t *, int *, int *, int *, locale_t);
void	__collate_lookup_which(const __darwin_wchar_t *, int *, int *, int, locale_t);
void	_collate_lookup_table(struct __xlocale_st_collate *, const __darwin_wchar_t *,
	    int *, int *, int, const int **);
size_t	_collate_wxfrm(struct __xlocale_st_collate *, const __darwin_wchar_t *,
	    __darwin_wchar_t *, size_t);
size_t	_collate_sxfrm(struct __xlocale_st_collate *, const __darwin_wchar_t *,
	    char *, size_t);
int	__collate_range_cmp(__darwin_wchar_t, __darwin_wchar_t, locale_t);
size_t	__collate_collating_symbol(__darwin_wchar_t *, size_t, const char *, size_t, __darwin_mbstate_t *, locale_t);
int	__collate_equiv_class(const char *, size_t, __darwin_mbstate_t *, locale_t);
size_t	__collate_equiv_match(int, __darwin_wchar_t *, size_t, __darwin_wchar_t, const char *, size_t, __darwin_mbstate_t *, size_t *, locale_t);
#else /* !__LIBC__ */
void	__collate_lookup(const unsigned char *, int *, int *, int *);
#endif /* __LIBC__ */
#ifdef COLLATE_DEBUG
void	__collate_print_tables(void);
#endif
__END_DECLS

#endif /* !_COLLATE_H_ */
