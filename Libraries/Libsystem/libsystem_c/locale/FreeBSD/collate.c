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
 */

#include <sys/cdefs.h>
__FBSDID("$FreeBSD: src/lib/libc/locale/collate.c,v 1.35 2005/02/27 20:31:13 ru Exp $");

#include "xlocale_private.h"
/* assumes the locale_t variable is named loc */
#define __collate_chain_pri_table	(loc->__lc_collate->__chain_pri_table)
#define __collate_char_pri_table	(loc->__lc_collate->__char_pri_table)
#define __collate_info			(&loc->__lc_collate->__info)
#define __collate_large_char_pri_table	(loc->__lc_collate->__large_char_pri_table)
#define __collate_substitute_table	(loc->__lc_collate->__substitute_table)

#include "namespace.h"
#include <arpa/inet.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <wchar.h>
#include <errno.h>
#include <unistd.h>
#include <sysexits.h>
#include <ctype.h>
#include "un-namespace.h"

#include "collate.h"
#include "setlocale.h"
#include "ldpart.h"

#include "libc_private.h"

#if __DARWIN_BYTE_ORDER == __DARWIN_LITTLE_ENDIAN
static void wntohl(wchar_t *, int);
#endif /* __DARWIN_BYTE_ORDER == __DARWIN_LITTLE_ENDIAN */
void __collate_err(int ex, const char *f) __dead2;

static struct __collate_st_chain_pri *chainsearch(struct __xlocale_st_collate *, const wchar_t *, int *);
static struct __collate_st_large_char_pri *largesearch(struct __xlocale_st_collate *, const wchar_t);
static const int *lookup_substsearch(struct __xlocale_st_collate *, const wchar_t, int);
static void __collate_resolve_legacy_substitutions(locale_t);

/*
 * Normally, the __collate_* routines should all be __private_extern__,
 * but grep is using them (3715846).  Until we can provide an alternative,
 * we leave them public, and provide a read-only __collate_load_error variable
 */
#undef __collate_load_error
int __collate_load_error = 1;

/*
 * The "DARWIN 1.0" LC_COLLATE format: a 12-byte format tag, a 12-byte
 * xlocale version, a collate_info_t with ten weights, then char/subst/
 * chain/large tables whose elements carry ten priorities and 24-wide
 * collating strings.  The format is native-endian.
 * Apple: apple-oss-distributions/Libc/main/locale/FreeBSD/collate.c.
 */
struct __darwin_collate_info {
	__uint8_t directive_count;
	__uint8_t directive[COLL_WEIGHTS_MAX];
	__uint8_t chain_max_len;
	__int32_t pri_count[COLL_WEIGHTS_MAX];
	__int32_t flags;
	__int32_t chain_count;
	__int32_t large_count;
	__int32_t subst_count[COLL_WEIGHTS_MAX];
	__int32_t undef_pri[COLL_WEIGHTS_MAX];
};

static int
__collate_load_tables_darwin(const char *encoding, locale_t loc, FILE *fp)
{
	static struct __xlocale_st_collate *cache = NULL;
	struct __darwin_collate_info info;
	struct __xlocale_st_collate *TMP = NULL;
	__int32_t *raw = NULL, *sub = NULL, *chain = NULL, *large = NULL;
	int i, z, n, sub_total = 0, saverr, closed = 0;
	size_t rawsz, subsz, chainsz, largesz;
	void *vp;
	char tag[COLLATE_FMT_VERSION_LEN + XLOCALE_DEF_VERSION_LEN];

#define DARWIN_FAIL() do {						\
	saverr = errno ? errno : EFTYPE;				\
	free(raw); free(sub); free(chain); free(large); free(TMP);	\
	if (!closed) (void)fclose(fp);					\
	errno = saverr; return (_LDP_ERROR);				\
} while (0)

	if (cache && strcmp(encoding, cache->__encoding) == 0) {
		loc->__collate_load_error = 0;
		if (loc == &__global_locale)
			__collate_load_error = 0;
		XL_RELEASE(loc->__lc_collate);
		loc->__lc_collate = cache;
		XL_RETAIN(loc->__lc_collate);
		(void)fclose(fp);
		return (_LDP_CACHE);
	}

	errno = 0;
	if (fread(tag, 1, sizeof(tag), fp) != sizeof(tag))
		DARWIN_FAIL();
	if (memcmp(tag, COLLATE_FMT_VERSION, COLLATE_FMT_VERSION_LEN) != 0) {
		(void)fclose(fp);
		errno = EFTYPE;
		return (_LDP_ERROR);
	}
	if (fread(&info, sizeof(info), 1, fp) != 1)
		DARWIN_FAIL();
	if (info.chain_count < 0 || info.large_count < 0 ||
	    (info.flags & COLLATE_SUBST_DUP) || info.directive_count == 0 ||
	    info.directive_count > COLL_WEIGHTS_MAX) {
		(void)fclose(fp);
		errno = EFTYPE;
		return (_LDP_ERROR);
	}
	for (z = 0; z < COLL_WEIGHTS_MAX; z++) {
		if (info.subst_count[z] < 0 ||
		    (z >= info.directive_count && info.subst_count[z] != 0)) {
			(void)fclose(fp);
			errno = EFTYPE;
			return (_LDP_ERROR);
		}
		if (z < info.directive_count)
			sub_total += info.subst_count[z];
	}

	rawsz = (UCHAR_MAX + 1) * COLL_WEIGHTS_MAX * sizeof(__int32_t);
	subsz = sub_total * (1 + COLLATE_STR_LEN) * sizeof(__int32_t);
	chainsz = info.chain_count * (COLLATE_STR_LEN + COLL_WEIGHTS_MAX) * sizeof(__int32_t);
	largesz = info.large_count * (1 + COLL_WEIGHTS_MAX) * sizeof(__int32_t);
	if ((raw = malloc(rawsz)) == NULL ||
	    (sub_total && (sub = malloc(subsz)) == NULL) ||
	    (info.chain_count && (chain = malloc(chainsz)) == NULL) ||
	    (info.large_count && (large = malloc(largesz)) == NULL))
		DARWIN_FAIL();
	errno = 0;
	if (fread(raw, rawsz, 1, fp) != 1 ||
	    (sub_total && fread(sub, subsz, 1, fp) != 1) ||
	    (info.chain_count && fread(chain, chainsz, 1, fp) != 1) ||
	    (info.large_count && fread(large, largesz, 1, fp) != 1))
		DARWIN_FAIL();
	(void)fclose(fp);
	closed = 1;

	i = sizeof(struct __xlocale_st_collate)
	    + sizeof(struct __collate_st_chain_pri) * info.chain_count
	    + sizeof(struct __collate_st_large_char_pri) * info.large_count
	    + sizeof(struct __collate_st_subst) * sub_total;
	if ((TMP = malloc(i)) == NULL)
		DARWIN_FAIL();
	TMP->__refcount = 2; /* one for the locale, one for the cache */
	TMP->__free_extra = NULL;

	for (n = 0; n <= UCHAR_MAX; n++) {
		for (z = 0; z < COLL_WEIGHTS_MAX; z++)
			TMP->__char_pri_table[n].pri[z] =
			    raw[n * COLL_WEIGHTS_MAX + z];
	}
	vp = (void *)(TMP + 1);
	for (i = 0, z = 0; z < info.directive_count; z++) {
		if (info.subst_count[z] > 0) {
			TMP->__substitute_table[z] = vp;
			for (n = 0; n < info.subst_count[z]; n++, i += 1 + COLLATE_STR_LEN) {
				TMP->__substitute_table[z][n].val = sub[i];
				for (int l = 0; l < COLLATE_STR_LEN; l++)
					TMP->__substitute_table[z][n].str[l] =
					    sub[i + 1 + l];
			}
			vp = (char *)vp + info.subst_count[z] *
			    sizeof(struct __collate_st_subst);
		} else
			TMP->__substitute_table[z] = NULL;
	}
	for (; z < COLL_WEIGHTS_MAX; z++)
		TMP->__substitute_table[z] = NULL;
	if (info.chain_count > 0) {
		TMP->__chain_pri_table = vp;
		for (n = 0; n < info.chain_count; n++) {
			i = n * (COLLATE_STR_LEN + COLL_WEIGHTS_MAX);
			for (int l = 0; l < COLLATE_STR_LEN; l++)
				TMP->__chain_pri_table[n].str[l] = chain[i + l];
			for (int l = 0; l < COLL_WEIGHTS_MAX; l++)
				TMP->__chain_pri_table[n].pri[l] =
				    chain[i + COLLATE_STR_LEN + l];
		}
		vp = (char *)vp + info.chain_count *
		    sizeof(struct __collate_st_chain_pri);
	} else
		TMP->__chain_pri_table = NULL;
	if (info.large_count > 0) {
		TMP->__large_char_pri_table = vp;
		for (n = 0; n < info.large_count; n++) {
			i = n * (1 + COLL_WEIGHTS_MAX);
			TMP->__large_char_pri_table[n].val = large[i];
			for (int l = 0; l < COLL_WEIGHTS_MAX; l++)
				TMP->__large_char_pri_table[n].pri.pri[l] =
				    large[i + 1 + l];
		}
	} else
		TMP->__large_char_pri_table = NULL;

	(void)memset(&TMP->__info, 0, sizeof(TMP->__info));
	TMP->__info.directive_count = info.directive_count;
	TMP->__info.chain_max_len = info.chain_max_len;
	for (z = 0; z < COLL_WEIGHTS_MAX; z++) {
		TMP->__info.directive[z] = info.directive[z];
		TMP->__info.undef_pri[z] = info.undef_pri[z];
		TMP->__info.subst_count[z] = info.subst_count[z];
		TMP->__info.pri_count[z] = info.pri_count[z];
	}
	TMP->__info.chain_count = info.chain_count;
	TMP->__info.large_pri_count = info.large_count;
	(void)strcpy(TMP->__encoding, encoding);

	free(raw); free(sub); free(chain); free(large);
	XL_RELEASE(cache);
	cache = TMP;
	XL_RELEASE(loc->__lc_collate);
	loc->__lc_collate = cache;
	loc->__collate_substitute_nontrivial = (sub_total > 0);
	loc->__collate_load_error = 0;
	if (loc == &__global_locale)
		__collate_load_error = 0;
	return (_LDP_LOADED);
#undef DARWIN_FAIL
}

static int
__collate_load_tables_legacy(const char *encoding, locale_t loc, FILE *fp)
{
	static struct __xlocale_st_collate *cache = NULL;
	struct __collate_st_legacy_info info;
	struct __xlocale_st_collate *TMP = NULL;
	struct __collate_st_legacy_char_pri *lchar = NULL;
	struct __collate_st_legacy_subst *lsubst[LEGACY_COLL_WEIGHTS_MAX] = { NULL };
	struct __collate_st_legacy_chain_pri *lchain = NULL;
	struct __collate_st_legacy_large_char_pri *llarge = NULL;
	int i, z, n, saverr;
	int chains;
	__int32_t pri_count[LEGACY_COLL_WEIGHTS_MAX] = { 1, 1 };

#define LEGACY_FAIL() do {						\
	saverr = errno ? errno : EFTYPE;				\
	free(lchar); free(lchain); free(llarge);				\
	if (lsubst[1] != lsubst[0]) free(lsubst[1]);			\
	free(lsubst[0]);						\
	free(TMP);							\
	(void)fclose(fp);						\
	errno = saverr; return (_LDP_ERROR);				\
} while (0)

	if (cache && strcmp(encoding, cache->__encoding) == 0) {
		loc->__collate_load_error = 0;
		if (loc == &__global_locale)
			__collate_load_error = 0;
		XL_RELEASE(loc->__lc_collate);
		loc->__lc_collate = cache;
		XL_RETAIN(loc->__lc_collate);
		(void)fclose(fp);
		return (_LDP_CACHE);
	}

	errno = 0;
	if (fread(&info, sizeof(info), 1, fp) != 1)
		LEGACY_FAIL();
#if __DARWIN_BYTE_ORDER == __DARWIN_LITTLE_ENDIAN
	for (z = 0; z < info.directive_count; z++) {
		info.undef_pri[z] = ntohl(info.undef_pri[z]);
		info.subst_count[z] = ntohl(info.subst_count[z]);
		if (info.undef_pri[z] < 0)
			info.undef_pri[z] *= -1;
	}
	info.chain_count = ntohl(info.chain_count);
	info.large_pri_count = ntohl(info.large_pri_count);
#endif /* __DARWIN_BYTE_ORDER == __DARWIN_LITTLE_ENDIAN */
	if (info.directive_count == 0 ||
	    info.directive_count > LEGACY_COLL_WEIGHTS_MAX ||
	    (chains = info.chain_count) < 0 || info.large_pri_count < 0 ||
	    info.subst_count[0] < 0 || info.subst_count[1] < 0)
		LEGACY_FAIL();
	if ((info.flags & COLLATE_SUBST_DUP) && info.directive_count > 1)
		info.subst_count[1] = info.subst_count[0];

	i = sizeof(struct __xlocale_st_collate)
	    + sizeof(struct __collate_st_chain_pri) * chains
	    + sizeof(struct __collate_st_large_char_pri) * info.large_pri_count;
	for (z = 0; z < info.directive_count; z++)
		i += sizeof(struct __collate_st_subst) *
		    (info.subst_count[z] > 0 ? info.subst_count[z] : 0);
	if ((TMP = malloc(i)) == NULL)
		LEGACY_FAIL();
	TMP->__refcount = 2;
	TMP->__free_extra = NULL;

	if ((lchar = malloc(sizeof(*lchar) * (UCHAR_MAX + 1))) == NULL ||
	    (chains && (lchain = malloc(sizeof(*lchain) * chains)) == NULL) ||
	    (info.large_pri_count &&
	     (llarge = malloc(sizeof(*llarge) * info.large_pri_count)) == NULL))
		LEGACY_FAIL();
	if (fread(lchar, sizeof(*lchar), UCHAR_MAX + 1, fp) != UCHAR_MAX + 1)
		LEGACY_FAIL();
	for (z = 0; z < info.directive_count; z++) {
		if (info.subst_count[z] == 0)
			continue;
		if (z == 1 && (info.flags & COLLATE_SUBST_DUP)) {
			lsubst[1] = lsubst[0];
			continue;
		}
		if ((lsubst[z] = malloc(sizeof(*lsubst[z]) *
		    info.subst_count[z])) == NULL)
			LEGACY_FAIL();
		if (fread(lsubst[z], sizeof(*lsubst[z]), info.subst_count[z],
		    fp) != (size_t)info.subst_count[z])
			LEGACY_FAIL();
	}
	if (chains && fread(lchain, sizeof(*lchain), chains, fp) != (size_t)chains)
		LEGACY_FAIL();
	if (info.large_pri_count &&
	    fread(llarge, sizeof(*llarge), info.large_pri_count, fp) !=
	    (size_t)info.large_pri_count)
		LEGACY_FAIL();
	(void)fclose(fp);

	for (n = 0; n <= UCHAR_MAX; n++) {
		for (z = 0; z < info.directive_count; z++) {
			TMP->__char_pri_table[n].pri[z] = lchar[n].pri[z];
#if __DARWIN_BYTE_ORDER == __DARWIN_LITTLE_ENDIAN
			TMP->__char_pri_table[n].pri[z] =
			    ntohl(TMP->__char_pri_table[n].pri[z]);
#endif
			if (pri_count[z] < TMP->__char_pri_table[n].pri[z] + 1)
				pri_count[z] =
				    TMP->__char_pri_table[n].pri[z] + 1;
		}
		for (z = info.directive_count; z < COLL_WEIGHTS_MAX; z++)
			TMP->__char_pri_table[n].pri[z] = 0;
	}

	if (info.chain_count > 0) {
		TMP->__chain_pri_table = (void *)(TMP + 1);
		for (n = 0; n < info.chain_count; n++) {
			memcpy(TMP->__chain_pri_table[n].str, lchain[n].str,
			    sizeof(lchain[n].str));
#if __DARWIN_BYTE_ORDER == __DARWIN_LITTLE_ENDIAN
			wntohl(TMP->__chain_pri_table[n].str,
			    LEGACY_COLLATE_STR_LEN);
#endif
			for (z = 0; z < info.directive_count; z++) {
				TMP->__chain_pri_table[n].pri[z] = lchain[n].pri[z];
#if __DARWIN_BYTE_ORDER == __DARWIN_LITTLE_ENDIAN
				TMP->__chain_pri_table[n].pri[z] =
				    ntohl(TMP->__chain_pri_table[n].pri[z]);
#endif
				if (pri_count[z] <
				    TMP->__chain_pri_table[n].pri[z] + 1)
					pri_count[z] =
					    TMP->__chain_pri_table[n].pri[z] + 1;
			}
			for (z = info.directive_count; z < COLL_WEIGHTS_MAX; z++)
				TMP->__chain_pri_table[n].pri[z] = 0;
		}
	} else
		TMP->__chain_pri_table = NULL;
	if (info.large_pri_count > 0) {
		TMP->__large_char_pri_table = (void *)(TMP + 1) +
		    sizeof(struct __collate_st_chain_pri) * info.chain_count;
		for (n = 0; n < info.large_pri_count; n++) {
			TMP->__large_char_pri_table[n].val = llarge[n].val;
#if __DARWIN_BYTE_ORDER == __DARWIN_LITTLE_ENDIAN
			TMP->__large_char_pri_table[n].val =
			    ntohl(TMP->__large_char_pri_table[n].val);
#endif
			for (z = 0; z < info.directive_count; z++) {
				TMP->__large_char_pri_table[n].pri.pri[z] =
				    llarge[n].pri.pri[z];
#if __DARWIN_BYTE_ORDER == __DARWIN_LITTLE_ENDIAN
				TMP->__large_char_pri_table[n].pri.pri[z] =
				    ntohl(TMP->__large_char_pri_table[n].pri.pri[z]);
#endif
				if (pri_count[z] <
				    TMP->__large_char_pri_table[n].pri.pri[z] + 1)
					pri_count[z] =
					    TMP->__large_char_pri_table[n].pri.pri[z] + 1;
			}
			for (z = info.directive_count; z < COLL_WEIGHTS_MAX; z++)
				TMP->__large_char_pri_table[n].pri.pri[z] = 0;
		}
	} else
		TMP->__large_char_pri_table = NULL;
	{
		void *vp = (void *)(TMP + 1) +
		    sizeof(struct __collate_st_chain_pri) * info.chain_count +
		    sizeof(struct __collate_st_large_char_pri) * info.large_pri_count;
		for (z = 0; z < info.directive_count; z++) {
			if (info.subst_count[z] == 0) {
				TMP->__substitute_table[z] = NULL;
				continue;
			}
			TMP->__substitute_table[z] = vp;
			for (n = 0; n < info.subst_count[z]; n++) {
				TMP->__substitute_table[z][n].val = lsubst[z][n].val;
#if __DARWIN_BYTE_ORDER == __DARWIN_LITTLE_ENDIAN
				TMP->__substitute_table[z][n].val =
				    ntohl(TMP->__substitute_table[z][n].val);
#endif
				memcpy(TMP->__substitute_table[z][n].str,
				    lsubst[z][n].str, sizeof(lsubst[z][n].str));
#if __DARWIN_BYTE_ORDER == __DARWIN_LITTLE_ENDIAN
				wntohl(TMP->__substitute_table[z][n].str,
				    LEGACY_COLLATE_STR_LEN);
#endif
				for (int l = LEGACY_COLLATE_STR_LEN;
				    l < COLLATE_STR_LEN; l++)
					TMP->__substitute_table[z][n].str[l] = 0;
			}
			vp = (char *)vp + info.subst_count[z] *
			    sizeof(struct __collate_st_subst);
		}
		for (; z < COLL_WEIGHTS_MAX; z++)
			TMP->__substitute_table[z] = NULL;
	}

	(void)memset(&TMP->__info, 0, sizeof(TMP->__info));
	TMP->__info.directive_count = info.directive_count;
	TMP->__info.chain_max_len = info.chain_max_len;
	TMP->__info.flags = info.flags;
	for (z = 0; z < LEGACY_COLL_WEIGHTS_MAX; z++) {
		TMP->__info.directive[z] = info.directive[z];
		TMP->__info.undef_pri[z] = info.undef_pri[z];
		TMP->__info.subst_count[z] = info.subst_count[z];
		TMP->__info.pri_count[z] = pri_count[z];
	}
	TMP->__info.chain_count = info.chain_count;
	TMP->__info.large_pri_count = info.large_pri_count;
	(void)strcpy(TMP->__encoding, encoding);

	free(lchar); free(lchain); free(llarge);
	if (lsubst[1] != lsubst[0]) free(lsubst[1]);
	free(lsubst[0]);

	XL_RELEASE(cache);
	cache = TMP;
	XL_RELEASE(loc->__lc_collate);
	loc->__lc_collate = cache;
	loc->__collate_substitute_nontrivial =
	    (info.subst_count[0] > 0 || info.subst_count[1] > 0);
	loc->__collate_load_error = 0;
	if (loc == &__global_locale)
		__collate_load_error = 0;
	__collate_resolve_legacy_substitutions(loc);
	loc->__lc_collate->__info.flags &= ~COLLATE_SUBST_DUP;

	return (_LDP_LOADED);
#undef LEGACY_FAIL
}

__private_extern__ int
__collate_load_tables(const char *encoding, locale_t loc)
{
	int fd;
	FILE *fp;
	char strbuf[LEGACY_COLLATE_STR_LEN];

	/* 'encoding' must be already checked. */
	if (strcmp(encoding, "C") == 0 || strcmp(encoding, "POSIX") == 0 ||
	    strncmp(encoding, "C.", 2) == 0) {
		loc->__collate_load_error = 1;
		if (loc == &__global_locale)
			__collate_load_error = 1;
		XL_RELEASE(loc->__lc_collate);
		loc->__lc_collate = NULL;
		return (_LDP_CACHE);
	}

	/* 'PathLocale' must be already set & checked. */
	/* Range checking not needed, encoding has fixed size */
	(void)strcpy(strbuf, encoding);
	(void)strcat(strbuf, "/LC_COLLATE");
	fd = __open_path_locale(strbuf);
	if (fd == -1) {
		return (_LDP_ERROR);
	}
	if ((fp = fdopen(fd, "r")) == NULL) {
		close(fd);
		return (_LDP_ERROR);
	}

	if (fread(strbuf, sizeof(strbuf), 1, fp) != 1) {
		int saverr = errno;
		(void)fclose(fp);
		errno = saverr;
		return (_LDP_ERROR);
	}
	/* Apple's newer LC_COLLATE files use a 12-byte "DARWIN 1.0\n" tag.
	 * The loader re-reads the tag itself, so rewind after the peek. */
	if (strncmp(strbuf, "DARWIN ", 7) == 0) {
		rewind(fp);
		return (__collate_load_tables_darwin(encoding, loc, fp));
	}
	if (strcmp(strbuf, COLLATE_VERSION1_1A) == 0)
		return (__collate_load_tables_legacy(encoding, loc, fp));
	(void)fclose(fp);
	errno = EFTYPE;
	return (_LDP_ERROR);
}

static int
__collate_wcsnlen(const wchar_t *s, int len)
{
	int n = 0;
	while (*s && n < len) {
		s++;
		n++;
	}
	return n;
}

static struct __collate_st_subst *
substsearch(const wchar_t key, struct __collate_st_subst *tab, int n)
{
	int low = 0;
	int high = n - 1;
	int next, compar;
	struct __collate_st_subst *p;

	while (low <= high) {
		next = (low + high) / 2;
		p = tab + next;
		compar = key - p->val;
		if (compar == 0)
			return p;
		if (compar > 0)
			low = next + 1;
		else
			high = next - 1;
	}
	return NULL;
}

__private_extern__ wchar_t *
__collate_substitute(const wchar_t *s, int which, locale_t loc)
{
	int dest_len, len, nlen;
	int n, delta, nsubst;
	wchar_t *dest_str = NULL;
	const wchar_t *fp;
	struct __collate_st_subst *subst, *match;

	if (s == NULL || *s == '\0')
		return (__collate_wcsdup(L""));
	dest_len = wcslen(s);
	nsubst = __collate_info->subst_count[which];
	if (nsubst <= 0)
		return __collate_wcsdup(s);
	subst = __collate_substitute_table[which];
	delta = dest_len / 4;
	if (delta < 2)
		delta = 2;
	dest_str = (wchar_t *)malloc((dest_len += delta) * sizeof(wchar_t));
	if (dest_str == NULL)
		__collate_err(EX_OSERR, __func__);
	len = 0;
	while (*s) {
		if ((match = substsearch(*s, subst, nsubst)) != NULL) {
			fp = match->str;
			n = __collate_wcsnlen(fp, COLLATE_STR_LEN);
		} else {
			fp = s;
			n = 1;
		}
		nlen = len + n;
		if (dest_len <= nlen) {
			dest_str = reallocf(dest_str, (dest_len = nlen + delta) * sizeof(wchar_t));
			if (dest_str == NULL)
				__collate_err(EX_OSERR, __func__);
		}
		wcsncpy(dest_str + len, fp, n);
		len += n;
		s++;
	}
	dest_str[len] = 0;
	return (dest_str);
}

static const int *
lookup_substsearch(struct __xlocale_st_collate *table, const wchar_t key, int pass)
{
	const struct __collate_st_subst *p;
	int n = table->__info.subst_count[pass];

	if (n == 0)
		return (NULL);

	if (pass >= table->__info.directive_count)
		return (NULL);

	if (!(key & COLLATE_SUBST_PRIORITY))
		return (NULL);

	p = table->__substitute_table[pass] + (key & ~COLLATE_SUBST_PRIORITY);

	return (p->str);
}

static struct __collate_st_chain_pri *
chainsearch(struct __xlocale_st_collate *table, const wchar_t *key, int *len)
{
	int low = 0;
	int high = table->__info.chain_count - 1;
	int next, compar, l;
	struct __collate_st_chain_pri *p;
	struct __collate_st_chain_pri *tab = table->__chain_pri_table;

	if (high < 0)
		return (NULL);

	while (low <= high) {
		next = (low + high) / 2;
		p = tab + next;
		compar = *key - *p->str;
		if (compar == 0) {
			l = __collate_wcsnlen(p->str, COLLATE_STR_LEN);
			compar = wcsncmp(key, p->str, l);
			if (compar == 0) {
				*len = l;
				return p;
			}
		}
		if (compar > 0)
			low = next + 1;
		else
			high = next - 1;
	}
	return NULL;
}

static struct __collate_st_large_char_pri *
largesearch(struct __xlocale_st_collate *table, const wchar_t key)
{
	int low = 0;
	int high = table->__info.large_pri_count - 1;
	int next, compar;
	struct __collate_st_large_char_pri *p;
	struct __collate_st_large_char_pri *tab = table->__large_char_pri_table;

	if (high < 0)
		return (NULL);

	while (low <= high) {
		next = (low + high) / 2;
		p = tab + next;
		compar = key - p->val;
		if (compar == 0)
			return p;
		if (compar > 0)
			low = next + 1;
		else
			high = next - 1;
	}
	return NULL;
}

static void
__collate_resolve_legacy_substitutions(locale_t loc)
{
	struct __xlocale_st_collate *table;
	struct __collate_st_chain_pri *p2;
	struct __collate_st_large_char_pri *match;
	struct __collate_st_subst *p;
	wchar_t key;
	int32_t newpri;
	int i, len, z, n;

	table = loc->__lc_collate;
	for (i = 0; i < table->__info.directive_count; i++) {
		p = table->__substitute_table[i];
		for (z = 0; z < table->__info.subst_count[i]; z++) {
			key = p[z].val;
			newpri = p[z].val = COLLATE_SUBST_PRIORITY | z;

			if ((p2 = chainsearch(table, &key, &len)) != NULL)
				p2->pri[i] = newpri;
			else if (key <= UCHAR_MAX)
				table->__char_pri_table[key].pri[i] = newpri;
			else if (table->__info.large_pri_count > 0 &&
			    (match = largesearch(table, key)) != NULL)
				match->pri.pri[i] = newpri;
			else
				continue;

			for (n = 0; n < COLLATE_STR_LEN; n++) {
				key = p[z].str[n];
				if (key == 0)
					break;
				__collate_lookup_which(&key, &len, &newpri, 0,
				    loc);
				p[z].str[n] = newpri;
			}
		}
	}
}

void
_collate_lookup_table(struct __xlocale_st_collate *table, const wchar_t *t,
    int *len, int *pri, int which, const int **state)
{
	struct __collate_st_chain_pri *p2;
	struct __collate_st_large_char_pri *match;
	int p, l;
	const int *sptr;

	/*
	 * If this is the "last" pass for the UNDEFINED, then
	 * we just return the priority itself.
	 */
	if (which >= table->__info.directive_count) {
		*pri = *t;
		*len = 1;
		*state = NULL;
		return;
	}

	/*
	 * If we have remaining substitution data from a previous call,
	 * consume it first.
	 */
	if ((sptr = *state) != NULL) {
		*pri = *sptr;
		sptr++;
		if ((sptr == *state) || (*sptr == 0))
			*state = NULL;
		else
			*state = sptr;
		*len = 0;
		return;
	}

	/* No active substitutions */
	*len = 1;

	/*
	 * Check for composites such as diphthongs that collate as a
	 * single element (aka chains or collating-elements).
	 */
	if (((p2 = chainsearch(table, t, &l)) != NULL) &&
	    ((p = p2->pri[which]) >= 0)) {

		*len = l;
		*pri = p;

	} else if (*t <= UCHAR_MAX) {

		/*
		 * Character is a small (8-bit) character.
		 * We just look these up directly for speed.
		 */
		*pri = table->__char_pri_table[*t].pri[which];

	} else if (table->__info.large_pri_count > 0 &&
	    ((match = largesearch(table, *t)) != NULL)) {

		/*
		 * Character was found in the extended table.
		 */
		*pri = match->pri.pri[which];

	} else {
		/*
		 * Character lacks a specific definition.
		 */
		if (table->__info.directive[which] & DIRECTIVE_UNDEFINED) {
			/* Mask off sign bit to prevent ordering confusion. */
			*pri = (*t & COLLATE_MAX_PRIORITY);
		} else {
			*pri = table->__info.undef_pri[which];
		}
		/* No substitutions for undefined characters! */
		return;
	}

	/*
	 * Try substituting (expanding) the character.  We are
	 * currently doing this *after* the chain compression.  I
	 * think it should not matter, but this way might be slightly
	 * faster.
	 */
	if ((sptr = lookup_substsearch(table, *pri, which)) != NULL) {
		if ((*pri = *sptr) > 0) {
			sptr++;
			*state = *sptr ? sptr : NULL;
		}
	}
}

/*
 * This is provided for programs (like grep) that are calling this
 * private function.
 */
void
__collate_lookup_l(const wchar_t *t, int *len, int *prim, int *sec, locale_t loc)
{
	struct __collate_st_chain_pri *p2;
	struct __collate_st_large_char_pri *match;
	struct __xlocale_st_collate *table;
	const int *sptr;
	int l;

	if (!*t) {
		*len = 0;
		*prim = 0;
		*sec = 0;
		return;
	}

	DEFAULT_CURRENT_LOCALE(loc);
	table = loc->__lc_collate;
	if (table == NULL || loc->__collate_load_error) {
		*len = 1;
		*prim = *t;
		*sec = 0;
		return;
	}

	/* No active substitutions */
	*len = 1;

	/*
	 * Check for composites such as diphthongs that collate as a
	 * single element (aka chains or collating-elements).
	 */
	if (((p2 = chainsearch(table, t, &l)) != NULL &&
	    p2->pri[0] >= 0)) {

		*len = l;
		*prim = p2->pri[0];
		*sec = p2->pri[1];

	} else if (*t <= UCHAR_MAX) {

		*prim = table->__char_pri_table[*t].pri[0];
		*sec = table->__char_pri_table[*t].pri[1];

	} else if (table->__info.large_pri_count > 0 &&
	    ((match = largesearch(table, *t)) != NULL)) {

		*prim = match->pri.pri[0];
		*sec = match->pri.pri[1];

	} else {
		*prim = (l = table->__info.undef_pri[0]) >= 0 ? l : *t - l;
		*sec = (l = table->__info.undef_pri[1]) >= 0 ? l : *t - l;

		/* No substitutions for undefined characters! */
		return;
	}

	if (*prim >= 0 && (sptr = lookup_substsearch(table, *prim, 0)) != NULL)
		*prim = *sptr;
	if (*sec >= 0 && (sptr = lookup_substsearch(table, *sec, 1)) != NULL)
		*sec = sptr[1];
}

/*
 * This is also provided for programs (like grep) that are calling this
 * private function - that do not perform their own multi-byte handling.
 */
void
__collate_lookup(const unsigned char *t, int *len, int *prim, int *sec)
{
	locale_t loc = __current_locale();
	wchar_t *w = NULL;
	int sverrno;

	if (!*t) {
		*len = 0;
		*prim = 0;
		*sec = 0;
		return;
	}

	if (loc->__collate_load_error ||
	    (w = __collate_mbstowcs((const char *)t, loc)) == NULL) {
		*len = 1;
		*prim = (int)*t;
		*sec = 0;

		sverrno = errno;
		free((void *)w);
		errno = sverrno;
		return;
	}

	__collate_lookup_l(w, len, prim, sec, loc);
	sverrno = errno;
	free(w);
	errno = sverrno;
}

__private_extern__ void
__collate_lookup_which(const wchar_t *t, int *len, int *pri, int which, locale_t loc)
{
	struct __collate_st_chain_pri *p2;
	struct __collate_st_large_char_pri *match;
	struct __xlocale_st_collate *table;
	int p, l;

	DEFAULT_CURRENT_LOCALE(loc);
	*len = 1;
	*pri = 0;
	table = loc->__lc_collate;
	if (table == NULL || loc->__collate_load_error) {
		*pri = (which == 0) ? (int)*t : 0;
		return;
	}
	if (which >= table->__info.directive_count) {
		*pri = *t;
		return;
	}

	if (((p2 = chainsearch(table, t, &l)) != NULL &&
	    (p = p2->pri[which]) >= 0)) {

		*len = l;
		*pri = p;

	} else if (*t <= UCHAR_MAX) {

		*pri = table->__char_pri_table[*t].pri[which];

	} else if (table->__info.large_pri_count > 0 &&
	    (match = largesearch(table, *t)) != NULL) {

		*pri = match->pri.pri[which];

	} else {
		if (table->__info.directive[which] & DIRECTIVE_UNDEFINED)
			*pri = (*t & COLLATE_MAX_PRIORITY);
		else
			*pri = table->__info.undef_pri[which];
		/* No substitutions for undefined characters! */
		return;
	}
}

__private_extern__ wchar_t *
__collate_mbstowcs(const char *s, locale_t loc)
{
	static const mbstate_t initial;
	mbstate_t st;
	size_t len;
	const char *ss;
	wchar_t *wcs;

	ss = s;
	st = initial;
	if ((len = mbsrtowcs_l(NULL, &ss, 0, &st, loc)) == (size_t)-1)
		return NULL;
	if ((wcs = (wchar_t *)malloc((len + 1) * sizeof(wchar_t))) == NULL)
		__collate_err(EX_OSERR, __func__);
	st = initial;
	mbsrtowcs_l(wcs, &s, len, &st, loc);
	wcs[len] = 0;

	return (wcs);
}

__private_extern__ wchar_t *
__collate_wcsdup(const wchar_t *s)
{
	size_t len = wcslen(s) + 1;
	wchar_t *wcs;

	if ((wcs = (wchar_t *)malloc(len * sizeof(wchar_t))) == NULL)
		__collate_err(EX_OSERR, __func__);
	wcscpy(wcs, s);
	return (wcs);
}

__private_extern__ void
__collate_err(int ex, const char *f)
{
	const char *s;
	int serrno = errno;

	s = _getprogname();
	_write(STDERR_FILENO, s, strlen(s));
	_write(STDERR_FILENO, ": ", 2);
	s = f;
	_write(STDERR_FILENO, s, strlen(s));
	_write(STDERR_FILENO, ": ", 2);
	s = strerror(serrno);
	_write(STDERR_FILENO, s, strlen(s));
	_write(STDERR_FILENO, "\n", 1);
	exit(ex);
}

/*
 * __collate_collating_symbol takes the multibyte string specified by
 * src and slen, and using ps, converts that to a wide character.  Then
 * it is checked to verify it is a collating symbol, and then copies
 * it to the wide character string specified by dst and dlen (the
 * results are not null terminated).  The length of the wide characters
 * copied to dst is returned if successful.  Zero is returned if no such
 * collating symbol exists.  (size_t)-1 is returned if there are wide-character
 * conversion errors, if the length of the converted string is greater that
 * COLLATE_STR_LEN or if dlen is too small.  It is up to the calling routine to
 * preserve the mbstate_t structure as needed.
 */
__private_extern__ size_t
__collate_collating_symbol(wchar_t *dst, size_t dlen, const char *src, size_t slen, mbstate_t *ps, locale_t loc)
{
	wchar_t wname[COLLATE_STR_LEN];
	wchar_t w, *wp;
	struct __xlocale_st_collate *table;
	size_t len, l;

	/* POSIX locale */
	if (loc->__collate_load_error || loc->__lc_collate == NULL) {
		if (dlen < 1)
			return (size_t)-1;
		if (slen != 1 || !isascii(*src))
			return 0;
		*dst = *src;
		return 1;
	}
	table = loc->__lc_collate;
	for(wp = wname, len = 0; slen > 0; len++) {
		l = mbrtowc_l(&w, src, slen, ps, loc);
		if (l == (size_t)-1 || l == (size_t)-2)
			return (size_t)-1;
		if (l == 0)
			break;
		if (len >= COLLATE_STR_LEN)
			return -1;
		*wp++ = w;
		src += l;
		slen = (long)slen - (long)l;
	}
	if (len == 0 || len > dlen)
		return (size_t)-1;
	if (len == 1) {
		if (*wname <= UCHAR_MAX) {
			if (table->__char_pri_table[*wname].pri[0] >= 0) {
				if (dlen > 0)
					*dst = *wname;
				return 1;
			}
			return 0;
		} else if (table->__info.large_pri_count > 0) {
			struct __collate_st_large_char_pri *match;
			match = largesearch(table, *wname);
			if (match && match->pri.pri[0] >= 0) {
				if (dlen > 0)
					*dst = *wname;
				return 1;
			}
		}
		return 0;
	}
	*wp = 0;
	if (table->__info.chain_count > 0) {
		struct __collate_st_chain_pri *match;
		int ll;
		match = chainsearch(table, wname, &ll);
		if (match) {
			if (ll < dlen)
				dlen = ll;
			wcsncpy(dst, wname, dlen);
			return ll;
		}
	}
	return 0;
}

/*
 * __collate_equiv_class returns the equivalence class number for the symbol
 * specified by src and slen, using ps to convert from multi-byte to wide
 * character.  Zero is returned if the symbol is not in an equivalence
 * class.  -1 is returned if there are wide character conversion error,
 * if there are any greater-than-8-bit characters or if a multi-byte symbol
 * is greater or equal to COLLATE_STR_LEN in length.  It is up to the calling
 * routine to preserve the mbstate_t structure as needed.
 */
__private_extern__ int
__collate_equiv_class(const char *src, size_t slen, mbstate_t *ps, locale_t loc)
{
	wchar_t wname[COLLATE_STR_LEN];
	wchar_t w, *wp;
	struct __xlocale_st_collate *table;
	size_t len, l;
	int e;

	/* POSIX locale */
	if (loc->__collate_load_error || loc->__lc_collate == NULL)
		return 0;
	table = loc->__lc_collate;
	for(wp = wname, len = 0; slen > 0; len++) {
		l = mbrtowc_l(&w, src, slen, ps, loc);
		if (l == (size_t)-1 || l == (size_t)-2)
			return -1;
		if (l == 0)
			break;
		if (len >= COLLATE_STR_LEN)
			return -1;
		*wp++ = w;
		src += l;
		slen = (long)slen - (long)l;
	}
	if (len == 0)
		return -1;
	if (len == 1) {
		e = -1;
		if (*wname <= UCHAR_MAX)
			e = table->__char_pri_table[*wname].pri[0];
		else if (table->__info.large_pri_count > 0) {
			struct __collate_st_large_char_pri *match;
			match = largesearch(table, *wname);
			if (match)
				e = match->pri.pri[0];
		}
		if (e == 0)
			return IGNORE_EQUIV_CLASS;
		return e > 0 ? e : 0;
	}
	*wp = 0;
	if (table->__info.chain_count > 0) {
		struct __collate_st_chain_pri *match;
		int ll;
		match = chainsearch(table, wname, &ll);
		if (match) {
			e = match->pri[0];
			if (e == 0)
				return IGNORE_EQUIV_CLASS;
			return e < 0 ? -e : e;
		}
	}
	return 0;
}

/*
 * __collate_equiv_match tries to match any single or multi-character symbol
 * in equivalence class equiv_class in the multi-byte string specified by src
 * and slen.  If start is non-zero, it is taken to be the first (pre-converted)
 * wide character.  Subsequence wide characters, if needed, will use ps in
 * the conversion.  On a successful match, the length of the matched string
 * is returned (including the start character).  If dst is non-NULL, the
 * matched wide-character string is copied to dst, a wide character array of
 * length dlen (the results are not zero-terminated).  If rlen is non-NULL,
 * the number of character in src actually used is returned.  Zero is
 * returned by __collate_equiv_match if there is no match.  (size_t)-1 is
 * returned on error: if there were conversion errors or if dlen is too small
 * to accept the results.  On no match or error, ps is restored to its incoming
 * state.
 */
size_t
__collate_equiv_match(int equiv_class, wchar_t *dst, size_t dlen, wchar_t start, const char *src, size_t slen, mbstate_t *ps, size_t *rlen, locale_t loc)
{
	wchar_t w;
	size_t len, l, clen;
	int i;
	wchar_t buf[COLLATE_STR_LEN], *wp;
	mbstate_t save;
	const char *s = src;
	struct __xlocale_st_collate *table;
	size_t sl = slen;
	struct __collate_st_chain_pri *ch = NULL;

	/* POSIX locale */
	if (loc->__collate_load_error || loc->__lc_collate == NULL)
		return (size_t)-1;
	table = loc->__lc_collate;
	if (equiv_class == IGNORE_EQUIV_CLASS)
		equiv_class = 0;
	if (ps)
		save = *ps;
	wp = buf;
	len = clen = 0;
	if (start) {
		*wp++ = start;
		len = 1;
	}
	/* convert up to the max chain length */
	while(sl > 0 && len < table->__info.chain_max_len) {
		l = mbrtowc_l(&w, s, sl, ps, loc);
		if (l == (size_t)-1 || l == (size_t)-2 || l == 0)
			break;
		*wp++ = w;
		s += l;
		clen += l;
		sl -= l;
		len++;
	}
	*wp = 0;
	if (len > 1 && (ch = chainsearch(table, buf, &i)) != NULL) {
		int e = ch->pri[0];
		if (e < 0)
			e = -e;
		if (e == equiv_class)
			goto found;
	}
	/* try single character */
	i = 1;
	if (*buf <= UCHAR_MAX) {
		if (equiv_class == table->__char_pri_table[*buf].pri[0])
			goto found;
	} else if (table->__info.large_pri_count > 0) {
		struct __collate_st_large_char_pri *match;
		match = largesearch(table, *buf);
		if (match && equiv_class == match->pri.pri[0])
			goto found;
	}
	/* no match */
	if (ps)
		*ps = save;
	return 0;
found:
	/* if we converted more than we used, restore to initial and reconvert
	 * up to what did match */
	if (i < len) {
		len = i;
		if (ps)
			*ps = save;
		if (start)
			i--;
		clen = 0;
		while(i-- > 0) {
			l = mbrtowc_l(&w, src, slen, ps, loc);
			src += l;
			clen += l;
			slen -= l;
		}
	}
	if (dst) {
		if (dlen < len) {
			if (ps)
				*ps = save;
			return (size_t)-1;
		}
		for(wp = buf; len > 0; len--)
		    *dst++ = *wp++;
	}
	if (rlen)
		*rlen = clen;
	return len;
}

/*
 * __collate_equiv_value returns the primary collation value for the given
 * collating symbol specified by str and len.  Zero or negative is return
 * if the collating symbol was not found.  (Use by the bracket code in TRE.)
 */
__private_extern__ int
__collate_equiv_value(locale_t loc, const wchar_t *str, size_t len)
{
	struct __xlocale_st_collate *table;
	int e;

	if (len < 1 || len >= COLLATE_STR_LEN)
		return -1;

	/* POSIX locale */
	if (loc->__collate_load_error || loc->__lc_collate == NULL)
		return (len == 1 && *str <= UCHAR_MAX) ? *str : -1;
	table = loc->__lc_collate;

	if (len == 1) {
		e = -1;
		if (*str <= UCHAR_MAX)
			e = table->__char_pri_table[*str].pri[0];
		else if (table->__info.large_pri_count > 0) {
			struct __collate_st_large_char_pri *match;
			match = largesearch(table, *str);
			if (match)
				e = match->pri.pri[0];
		}
		if (e == 0)
			return IGNORE_EQUIV_CLASS;
		return e > 0 ? e : 0;
	}
	if (table->__info.chain_count > 0) {
		wchar_t name[COLLATE_STR_LEN];
		struct __collate_st_chain_pri *match;
		int ll;

		wcsncpy(name, str, len);
		name[len] = 0;
		match = chainsearch(table, name, &ll);
		if (match) {
			e = match->pri[0];
			if (e == 0)
				return IGNORE_EQUIV_CLASS;
			return e < 0 ? -e : e;
		}
	}
	return 0;
}

/*
 * This is the meaty part of wcsxfrm & strxfrm.  Note that it does
 * NOT NULL terminate.  That is left to the caller.
 */
__private_extern__ size_t
_collate_wxfrm(struct __xlocale_st_collate *table, const wchar_t *src, wchar_t *xf,
    size_t room)
{
	int pri;
	int len;
	const wchar_t *t;
	wchar_t *tr = NULL;
	int direc;
	int pass;
	const int *state;
	size_t want = 0;
	size_t need = 0;
	int ndir = table->__info.directive_count;

	for (pass = 0; pass < ndir; pass++) {
		state = NULL;

		if (pass != 0) {
			/* insert level separator from the previous pass */
			if (room) {
				*xf++ = 1;
				room--;
			}
			want++;
		}

		direc = table->__info.directive[pass];

		t = src;

		if (direc & DIRECTIVE_BACKWARD) {
			wchar_t *bp, *fp, c;
			free(tr);
			if ((tr = wcsdup(t)) == NULL) {
				errno = ENOMEM;
				goto fail;
			}
			bp = tr;
			fp = tr + wcslen(tr) - 1;
			while (bp < fp) {
				c = *bp;
				*bp++ = *fp;
				*fp-- = c;
			}
			t = (const wchar_t *)tr;
		}

		if (direc & DIRECTIVE_POSITION) {
			while (*t || state) {
				_collate_lookup_table(table, t, &len, &pri, pass, &state);
				t += len;
				if (pri <= 0) {
					if (pri < 0) {
						errno = EINVAL;
						goto fail;
					}
					state = NULL;
					pri = COLLATE_MAX_PRIORITY;
				}
				if (room) {
					*xf++ = pri;
					room--;
				}
				want++;
				need = want;
			}
		} else {
			while (*t || state) {
				_collate_lookup_table(table, t, &len, &pri, pass, &state);
				t += len;
				if (pri <= 0) {
					if (pri < 0) {
						errno = EINVAL;
						goto fail;
					}
					state = NULL;
					continue;
				}
				if (room) {
					*xf++ = pri;
					room--;
				}
				want++;
				need = want;
			}
		}
	}
	free(tr);
	return (need);

fail:
	if (tr != NULL) {
		int serrno = errno;

		free(tr);
		errno = serrno;
	}
	return ((size_t)(-1));
}

/*
 * In the non-POSIX case, we transform each character into a string of
 * characters representing the character's priority.  Since char is usually
 * signed, we are limited by 7 bits per byte.  To avoid zero, we need to add
 * XFRM_OFFSET, so we can't use a full 7 bits.  For simplicity, we choose 6
 * bits per byte.
 *
 * It turns out that we sometimes have real priorities that are
 * 31-bits wide.  (But: be careful using priorities where the high
 * order bit is set -- i.e. the priority is negative.  The sort order
 * may be surprising!)
 */
#define	XFRM_BYTES	6
#define	XFRM_OFFSET	('0')	/* make all printable characters */
#define	XFRM_SHIFT	6
#define	XFRM_MASK	((1 << XFRM_SHIFT) - 1)
#define	XFRM_SEP	('.')	/* chosen to be less than XFRM_OFFSET */

static int
xfrm(struct __xlocale_st_collate *table, unsigned char *p, int pri, int pass)
{
	/* we use unsigned to ensure zero fill on right shift */
	uint32_t val = (uint32_t)table->__info.pri_count[pass];
	int nc = 0;

	while (val) {
		*p = (pri & XFRM_MASK) + XFRM_OFFSET;
		pri >>= XFRM_SHIFT;
		val >>= XFRM_SHIFT;
		p++;
		nc++;
	}
	return (nc);
}

__private_extern__ size_t
_collate_sxfrm(struct __xlocale_st_collate *table, const wchar_t *src, char *xf,
    size_t room)
{
	int pri;
	int len;
	const wchar_t *t;
	wchar_t *tr = NULL;
	int direc;
	int pass;
	const int *state;
	size_t want = 0;
	size_t need = 0;
	int b;
	uint8_t buf[XFRM_BYTES];
	int ndir = table->__info.directive_count;

	for (pass = 0; pass < ndir; pass++) {
		state = NULL;

		if (pass != 0) {
			/* insert level separator from the previous pass */
			if (room) {
				*xf++ = XFRM_SEP;
				room--;
			}
			want++;
		}

		direc = table->__info.directive[pass];

		t = src;

		if (direc & DIRECTIVE_BACKWARD) {
			wchar_t *bp, *fp, c;
			free(tr);
			if ((tr = wcsdup(t)) == NULL) {
				errno = ENOMEM;
				goto fail;
			}
			bp = tr;
			fp = tr + wcslen(tr) - 1;
			while (bp < fp) {
				c = *bp;
				*bp++ = *fp;
				*fp-- = c;
			}
			t = (const wchar_t *)tr;
		}

		if (direc & DIRECTIVE_POSITION) {
			while (*t || state) {
				_collate_lookup_table(table, t, &len, &pri, pass, &state);
				t += len;
				if (pri <= 0) {
					if (pri < 0) {
						errno = EINVAL;
						goto fail;
					}
					state = NULL;
					pri = COLLATE_MAX_PRIORITY;
				}

				b = xfrm(table, buf, pri, pass);
				want += b;
				if (room) {
					while (b) {
						b--;
						if (room) {
							*xf++ = buf[b];
							room--;
						}
					}
				}
				need = want;
			}
		} else {
			while (*t || state) {
				_collate_lookup_table(table, t, &len, &pri, pass, &state);
				t += len;
				if (pri <= 0) {
					if (pri < 0) {
						errno = EINVAL;
						goto fail;
					}
					state = NULL;
					continue;
				}

				b = xfrm(table, buf, pri, pass);
				want += b;
				if (room) {
					while (b) {
						b--;
						if (room) {
							*xf++ = buf[b];
							room--;
						}
					}
				}
				need = want;
			}
		}
	}
	free(tr);
	return (need);

fail:
	if (tr != NULL) {
		int serrno = errno;

		free(tr);
		errno = serrno;
	}
	return ((size_t)(-1));
}

#if __DARWIN_BYTE_ORDER == __DARWIN_LITTLE_ENDIAN
static void
wntohl(wchar_t *str, int len)
{
	for(; *str && len > 0; str++, len--)
		*str = ntohl(*str);
}
#endif /* __DARWIN_BYTE_ORDER == __DARWIN_LITTLE_ENDIAN */

#ifdef COLLATE_DEBUG
static char *
show(int c)
{
	static char buf[5];

	if (c >=32 && c <= 126)
		sprintf(buf, "'%c' ", c);
	else
		sprintf(buf, "\\x{%02x}", c);
	return buf;
}

static char *
showwcs(const wchar_t *t, int len)
{
	static char buf[64];
	char *cp = buf;

	for(; *t && len > 0; len--, t++) {
		if (*t >=32 && *t <= 126)
			*cp++ = *t;
		else {
			sprintf(cp, "\\x{%02x}", *t);
			cp += strlen(cp);
		}
	}
	*cp = 0;
	return buf;
}

void
__collate_print_tables()
{
	int i, z;
	locale_t loc = __current_locale();

	printf("Info: p=%d s=%d f=0x%02x m=%d dc=%d up=%d us=%d pc=%d sc=%d cc=%d lc=%d\n",
	    __collate_info->directive[0], __collate_info->directive[1],
	    __collate_info->flags, __collate_info->chain_max_len,
	    __collate_info->directive_count,
	    __collate_info->undef_pri[0], __collate_info->undef_pri[1],
	    __collate_info->subst_count[0], __collate_info->subst_count[1],
	    __collate_info->chain_count, __collate_info->large_pri_count);
	for(z = 0; z < __collate_info->directive_count; z++) {
		if (__collate_info->subst_count[z] > 0) {
			struct __collate_st_subst *p2 = __collate_substitute_table[z];
			if (z == 0 && (__collate_info->flags & COLLATE_SUBST_DUP))
				printf("Both substitute tables:\n");
			else
				printf("Substitute table %d:\n", z);
			for (i = __collate_info->subst_count[z]; i-- > 0; p2++)
				printf("\t%s --> \"%s\"\n",
					show(p2->val),
					showwcs(p2->str, COLLATE_STR_LEN));
		}
	}
	if (__collate_info->chain_count > 0) {
		printf("Chain priority table:\n");
		struct __collate_st_chain_pri *p2 = __collate_chain_pri_table;
		for (i = __collate_info->chain_count; i-- > 0; p2++) {
			printf("\t\"%s\" :", showwcs(p2->str, COLLATE_STR_LEN));
			for(z = 0; z < __collate_info->directive_count; z++)
				printf(" %d", p2->pri[z]);
			putchar('\n');
		}
	}
	printf("Char priority table:\n");
	{
		struct __collate_st_char_pri *p2 = __collate_char_pri_table;
		for (i = 0; i < UCHAR_MAX + 1; i++, p2++) {
			printf("\t%s :", show(i));
			for(z = 0; z < __collate_info->directive_count; z++)
				printf(" %d", p2->pri[z]);
			putchar('\n');
		}
	}
	if (__collate_info->large_pri_count > 0) {
		struct __collate_st_large_char_pri *p2 = __collate_large_char_pri_table;
		printf("Large priority table:\n");
		for (i = __collate_info->large_pri_count; i-- > 0; p2++) {
			printf("\t%s :", show(p2->val));
			for(z = 0; z < __collate_info->directive_count; z++)
				printf(" %d", p2->pri.pri[z]);
			putchar('\n');
		}
	}
}
#endif
