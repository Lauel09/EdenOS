/*-
 * Copyright (c) 2026 ravynOS contributors. All rights reserved.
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
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE AUTHOR OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 */

/*
 * A7: built-in UTF-8 rune locale.
 *
 * FreeBSD's setlocale(3) loads LC_CTYPE from a binary RuneMagA file on disk.
 * No locale files are staged in the guest, and Apple's RuneMagB data is
 * closed-source and may not be copied (clean-room rule).  This supplies an
 * in-memory UTF-8 rune locale generated from a small BSD-licensed table of
 * Unicode block widths, so setlocale("C.UTF-8") / ("en_US.UTF-8"), mbstowcs,
 * mbrtowc and wcwidth behave like Apple's UTF-8 locale.  Apple: setlocale(3),
 * wcwidth(3), mbrtowc(3); the width table is public Unicode block data.
 */

#include "xlocale_private.h"

#include <ctype.h>
#include <errno.h>
#include <runetype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

extern int _UTF8_init(struct __xlocale_st_runelocale *);
extern int __mb_cur_max;
extern int __mb_sb_limit;

#define W1 (_CTYPE_R | _CTYPE_A | (1u << _CTYPE_SWS))
#define W2 (_CTYPE_R | _CTYPE_A | (2u << _CTYPE_SWS))
#define P1 (_CTYPE_R | (1u << _CTYPE_SWS)) /* printable, not alphabetic */

/* Sorted, non-overlapping; ___runetype_l() binary-searches this array. */
static const struct {
	__darwin_rune_t min, max;
	__uint32_t type;
} utf8_ranges[] = {
	{ 0x0100, 0x02AF, W1 }, /* Latin Extended-A/B, IPA */
	{ 0x0370, 0x03FF, W1 }, /* Greek and Coptic */
	{ 0x0400, 0x04FF, W1 }, /* Cyrillic */
	{ 0x0530, 0x058F, W1 }, /* Armenian */
	{ 0x0590, 0x05FF, W1 }, /* Hebrew */
	{ 0x0600, 0x06FF, W1 }, /* Arabic */
	{ 0x0900, 0x097F, W1 }, /* Devanagari */
	{ 0x0E00, 0x0E7F, W1 }, /* Thai */
	{ 0x1E00, 0x1EFF, W1 }, /* Latin Extended Additional */
	{ 0x2000, 0x2BFF, P1 }, /* punctuation, symbols, arrows, math */
	{ 0x2E80, 0x2FDF, W2 }, /* CJK radicals */
	{ 0x3000, 0x303F, W2 }, /* CJK symbols and punctuation */
	{ 0x3040, 0x30FF, W2 }, /* Hiragana, Katakana */
	{ 0x3100, 0x318F, W2 }, /* Bopomofo, Hangul compatibility */
	{ 0x3190, 0x31FF, W2 }, /* CJK strokes */
	{ 0x3400, 0x4DBF, W2 }, /* CJK Extension A */
	{ 0x4E00, 0x9FFF, W2 }, /* CJK Unified Ideographs */
	{ 0xA000, 0xA4CF, W2 }, /* Yi */
	{ 0xAC00, 0xD7A3, W2 }, /* Hangul syllables */
	{ 0xF900, 0xFAFF, W2 }, /* CJK Compatibility Ideographs */
	{ 0xFE30, 0xFE4F, W2 }, /* CJK Compatibility Forms */
	{ 0xFF00, 0xFF60, W2 }, /* Halfwidth and Fullwidth Forms */
	{ 0xFFE0, 0xFFE6, W2 }, /* Fullwidth symbols */
	{ 0x1F300, 0x1FAFF, W2 }, /* emoji */
	{ 0x20000, 0x3FFFD, W2 }, /* CJK Extensions B+ */
};

static struct __xlocale_st_runelocale *builtin_utf8;

int
__is_builtin_utf8_name(const char *name)
{
	const char *dot;

	if (name == NULL || *name == '\0')
		return 0;
	if (strcasecmp(name, "UTF-8") == 0 || strcasecmp(name, "utf8") == 0 ||
	    strcasecmp(name, "C.UTF-8") == 0 || strcasecmp(name, "C.utf8") == 0)
		return 1;
	dot = strrchr(name, '.');
	if (dot != NULL &&
	    (strcasecmp(dot + 1, "UTF-8") == 0 || strcasecmp(dot + 1, "utf8") == 0))
		return 1;
	return 0;
}

struct __xlocale_st_runelocale *
__builtin_utf8_locale(void)
{
	struct __xlocale_st_runelocale *xrl;
	_RuneLocale *rl;
	_RuneEntry *ranges;
	size_t i;

	if (builtin_utf8 != NULL)
		return builtin_utf8;

	xrl = calloc(1, sizeof(*xrl));
	if (xrl == NULL)
		return NULL;
	ranges = calloc(sizeof(utf8_ranges) / sizeof(utf8_ranges[0]),
	    sizeof(*ranges));
	if (ranges == NULL) {
		free(xrl);
		return NULL;
	}

	/* Start from the C locale's tables (permanent, so a shallow copy is
	 * safe), then make bytes 0x80..0xFF Latin-1 printable/width-1. */
	*xrl = _DefaultRuneXLocale;
	xrl->__free_extra = NULL;
	xrl->__refcount = 1;
	strlcpy(xrl->__ctype_encoding, "en_US.UTF-8",
	    sizeof(xrl->__ctype_encoding));
	rl = &xrl->_CurrentRuneLocale;
	strlcpy(rl->__encoding, "UTF-8", sizeof(rl->__encoding));
	for (i = 0x80; i < 0x100; i++)
		rl->__runetype[i] = W1;

	for (i = 0; i < sizeof(utf8_ranges) / sizeof(utf8_ranges[0]); i++) {
		ranges[i].__min = utf8_ranges[i].min;
		ranges[i].__max = utf8_ranges[i].max;
		ranges[i].__map = utf8_ranges[i].type;
		/* __types == NULL: ___runetype_l returns __map for the range. */
	}
	rl->__runetype_ext.__nranges =
	    (int)(sizeof(utf8_ranges) / sizeof(utf8_ranges[0]));
	rl->__runetype_ext.__ranges = ranges;

	_UTF8_init(xrl);
	builtin_utf8 = xrl;
	return builtin_utf8;
}

int
__setbuiltinutf8(locale_t loc)
{
	struct __xlocale_st_runelocale *xrl = __builtin_utf8_locale();

	if (xrl == NULL)
		return ENOMEM;
	XL_RELEASE(loc->__lc_ctype);
	loc->__lc_ctype = xrl;
	XL_RETAIN(xrl);
	if (loc == &__global_locale) {
		_CurrentRuneLocale = &xrl->_CurrentRuneLocale;
		__mb_cur_max = xrl->__mb_cur_max;
		__mb_sb_limit = xrl->__mb_sb_limit;
	}
	return 0;
}
