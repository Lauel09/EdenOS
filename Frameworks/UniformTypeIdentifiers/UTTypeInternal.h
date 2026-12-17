/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * EdenOS UniformTypeIdentifiers - compiled-in UTI declaration table.
 */

#ifndef __UNIFORMTYPEIDENTIFIERS_UTTYPEINTERNAL__
#define __UNIFORMTYPEIDENTIFIERS_UTTYPEINTERNAL__

#include <stddef.h>

/* One UTI declaration: identifier, comma-separated tag lists (preferred tag
 * first) and comma-separated transitive supertypes. Empty string = none. */
typedef struct {
    const char *identifier;
    const char *ext_tags;
    const char *mime_tags;
    const char *supertypes;
} ut_decl_t;

extern const ut_decl_t ut_decl_table[];
extern const size_t ut_decl_table_count;

#endif /* __UNIFORMTYPEIDENTIFIERS_UTTYPEINTERNAL__ */
