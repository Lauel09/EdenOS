// SPDX-License-Identifier: MPL-2.0
//
// StringProcessingC.c
// ICU uregex C bridge for EdenOS libswift_StringProcessing.dylib.

#define U_DISABLE_RENAMING 1
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unicode/uregex.h>
#include <unicode/ustring.h>

#define EDEN_REGEX_FLAG_CASE_INSENSITIVE (1u << 0)
#define EDEN_REGEX_FLAG_DOTALL (1u << 1)
#define EDEN_REGEX_FLAG_MULTILINE (1u << 2)
#define EDEN_REGEX_FLAG_UNIX_LINES (1u << 3)
#define EDEN_REGEX_FLAG_COMMENTS (1u << 4)

static uint32_t eden_regex_to_icu_flags(uint32_t flags) {
  uint32_t icu_flags = 0;
  if (flags & EDEN_REGEX_FLAG_CASE_INSENSITIVE) {
    icu_flags |= UREGEX_CASE_INSENSITIVE;
  }
  if (flags & EDEN_REGEX_FLAG_DOTALL) {
    icu_flags |= UREGEX_DOTALL;
  }
  if (flags & EDEN_REGEX_FLAG_MULTILINE) {
    icu_flags |= UREGEX_MULTILINE;
  }
  if (flags & EDEN_REGEX_FLAG_UNIX_LINES) {
    icu_flags |= UREGEX_UNIX_LINES;
  }
  if (flags & EDEN_REGEX_FLAG_COMMENTS) {
    icu_flags |= UREGEX_COMMENTS;
  }
  return icu_flags;
}

static UChar *eden_utf8_to_u16(const char *utf8, int32_t *out_len) {
  if (!utf8 || !out_len) {
    return NULL;
  }
  int32_t needed = 0;
  UErrorCode status = U_ZERO_ERROR;
  u_strFromUTF8(NULL, 0, &needed, utf8, -1, &status);
  if (U_FAILURE(status) && status != U_BUFFER_OVERFLOW_ERROR) {
    return NULL;
  }
  UChar *buf = (UChar *)malloc((size_t)(needed + 1) * sizeof(UChar));
  if (!buf) {
    return NULL;
  }
  status = U_ZERO_ERROR;
  u_strFromUTF8(buf, needed + 1, out_len, utf8, -1, &status);
  if (U_FAILURE(status)) {
    free(buf);
    return NULL;
  }
  return buf;
}

static int32_t eden_u16_offset_to_utf8(const UChar *u16, int32_t u16_off) {
  if (u16_off <= 0) {
    return 0;
  }
  int32_t utf8_len = 0;
  UErrorCode status = U_ZERO_ERROR;
  u_strToUTF8(NULL, 0, &utf8_len, u16, u16_off, &status);
  if (U_FAILURE(status) && status != U_BUFFER_OVERFLOW_ERROR) {
    return -1;
  }
  return utf8_len;
}

int32_t eden_regex_validate(const char *pattern) {
  if (!pattern) {
    return -1;
  }
  int32_t pat_len = 0;
  UChar *pat_u16 = eden_utf8_to_u16(pattern, &pat_len);
  if (!pat_u16) {
    return -1;
  }
  UParseError pe;
  UErrorCode status = U_ZERO_ERROR;
  URegularExpression *re = uregex_open(pat_u16, pat_len, 0, &pe, &status);
  free(pat_u16);
  if (U_FAILURE(status) || !re) {
    return status != U_ZERO_ERROR ? (int32_t)status : -1;
  }
  uregex_close(re);
  return 0;
}

int32_t eden_regex_find(const char *pattern, const char *text, size_t start_off,
                        size_t *out_start, size_t *out_end) {
  if (!pattern || !text || !out_start || !out_end) {
    return -1;
  }
  size_t text_byte_len = strlen(text);
  if (start_off > text_byte_len) {
    return 0;
  }

  int32_t pat_len = 0;
  UChar *pat_u16 = eden_utf8_to_u16(pattern, &pat_len);
  if (!pat_u16) {
    return -1;
  }

  int32_t sub_len = 0;
  UChar *sub_u16 = eden_utf8_to_u16(text + start_off, &sub_len);
  if (!sub_u16) {
    free(pat_u16);
    return -1;
  }

  UParseError pe;
  UErrorCode status = U_ZERO_ERROR;
  URegularExpression *re = uregex_open(pat_u16, pat_len, 0, &pe, &status);
  free(pat_u16);
  if (U_FAILURE(status) || !re) {
    free(sub_u16);
    return -(int32_t)status - 1;
  }

  uregex_setText(re, sub_u16, sub_len, &status);
  if (U_FAILURE(status)) {
    uregex_close(re);
    free(sub_u16);
    return -(int32_t)status - 1;
  }

  UBool found = uregex_find(re, 0, &status);
  if (U_FAILURE(status)) {
    uregex_close(re);
    free(sub_u16);
    return -(int32_t)status - 1;
  }
  if (!found) {
    uregex_close(re);
    free(sub_u16);
    return 0;
  }

  int32_t s16 = uregex_start(re, 0, &status);
  int32_t e16 = uregex_end(re, 0, &status);
  uregex_close(re);
  if (U_FAILURE(status) || s16 < 0 || e16 < s16) {
    free(sub_u16);
    return -1;
  }

  int32_t s8 = eden_u16_offset_to_utf8(sub_u16, s16);
  int32_t e8 = eden_u16_offset_to_utf8(sub_u16, e16);
  free(sub_u16);
  if (s8 < 0 || e8 < 0) {
    return -1;
  }

  *out_start = start_off + (size_t)s8;
  *out_end = start_off + (size_t)e8;
  return 1;
}

int32_t eden_regex_u16_validate(const uint16_t *pattern, int32_t pat_len,
                                uint32_t flags) {
  static const UChar kEmpty[1] = {0};
  if (pat_len < 0) {
    return -1;
  }
  const UChar *pat_ptr = (pat_len == 0 || !pattern) ? kEmpty : (const UChar *)pattern;
  UParseError pe;
  UErrorCode status = U_ZERO_ERROR;
  URegularExpression *re =
      uregex_open(pat_ptr, pat_len, eden_regex_to_icu_flags(flags), &pe, &status);
  if (U_FAILURE(status) || !re) {
    return status != U_ZERO_ERROR ? (int32_t)status : -1;
  }
  uregex_close(re);
  return 0;
}

int32_t eden_regex_u16_match(const uint16_t *pattern, int32_t pat_len,
                             uint32_t flags, const uint16_t *text,
                             int32_t text_len, int32_t start_off, int32_t mode,
                             int32_t *out_starts, int32_t *out_ends,
                             int32_t max_groups, int32_t *out_group_count) {
  static const UChar kEmpty[1] = {0};
  if (pat_len < 0 || text_len < 0 || start_off < 0 || start_off > text_len ||
      max_groups < 1 || !out_starts || !out_ends) {
    return -1;
  }

  const UChar *pat_ptr = (pat_len == 0 || !pattern) ? kEmpty : (const UChar *)pattern;
  const UChar *txt_ptr = (text_len == 0 || !text) ? kEmpty : (const UChar *)text;

  UParseError pe;
  UErrorCode status = U_ZERO_ERROR;
  URegularExpression *re =
      uregex_open(pat_ptr, pat_len, eden_regex_to_icu_flags(flags), &pe, &status);
  if (U_FAILURE(status) || !re) {
    return -(int32_t)status - 1;
  }

  uregex_setText(re, txt_ptr, text_len, &status);
  if (U_FAILURE(status)) {
    uregex_close(re);
    return -(int32_t)status - 1;
  }

  UBool matched = 0;
  if (mode == 0) {
    matched = uregex_find(re, start_off, &status);
  } else if (mode == 1) {
    matched = uregex_lookingAt(re, start_off, &status);
  } else if (mode == 2) {
    matched = uregex_matches(re, start_off, &status);
  } else {
    uregex_close(re);
    return -1;
  }

  if (U_FAILURE(status)) {
    uregex_close(re);
    return -(int32_t)status - 1;
  }
  if (!matched) {
    uregex_close(re);
    return 0;
  }

  int32_t ngroups = uregex_groupCount(re, &status);
  if (U_FAILURE(status) || ngroups < 0) {
    ngroups = 0;
  }
  int32_t total = ngroups + 1;
  if (out_group_count) {
    *out_group_count = total;
  }
  int32_t limit = total < max_groups ? total : max_groups;
  for (int32_t g = 0; g < limit; g++) {
    UErrorCode gs = U_ZERO_ERROR;
    int32_t s = uregex_start(re, g, &gs);
    int32_t e = uregex_end(re, g, &gs);
    if (U_FAILURE(gs) || s < 0 || e < s) {
      out_starts[g] = -1;
      out_ends[g] = -1;
    } else {
      out_starts[g] = s;
      out_ends[g] = e;
    }
  }

  uregex_close(re);
  return 1;
}
