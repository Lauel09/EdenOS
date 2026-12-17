/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * eden-xkb-impl.h -- real libxkbcommon 1.6.0, compiled into WindowServer.
 *
 * Upstream: https://github.com/libxkbcommon/libxkbcommon (MIT; LICENSE kept
 * in this directory).  The bmake/private gate build helpers link
 * Libraries/MiscLibs/libxkbcommon-stub.a unconditionally (they are owned by
 * other lanes), so the real implementation is compiled into WSInput.o here
 * instead: any build path then gets Apple-faithful key translation.
 *
 * Two upstream translation-unit-local names collide when the sources share a
 * single preprocessor context (compose/parser.c vs xkbcomp/rules.c and
 * compat.c vs symbols.c); the #defines below keep them distinct.  The rules
 * compiler is not needed because the keymap is compiled from the embedded US
 * layout string, never from RMLVO names.
 */
#ifndef RAVYN_XKB_IMPL_H
#define RAVYN_XKB_IMPL_H

#include <stdint.h>
/* WindowServer/message.h already defines an unrelated HIDDEN enumerator;
 * rename the bison token for the rest of this translation unit. */
#define HIDDEN c9_parser_HIDDEN
#include "config.h"
#include "src/xkbcomp/xkbcomp-priv.h"
#include "src/xkbcomp/parser-priv.h"

#include "src/atom.c"
#include "src/context.c"
#include "src/context-priv.c"
#include "src/keymap.c"
#include "src/keymap-priv.c"
#include "src/keysym.c"
#include "src/keysym-utf.c"
#include "src/state.c"
#include "src/text.c"
#include "src/utf8.c"
#include "src/utils.c"
#include "src/util-list.c"
#include "src/compose/paths.c"
#include "src/compose/state.c"
#include "src/compose/table.c"

#define parse c9_compose_parse
#include "src/compose/parser.c"
#undef parse

#include "src/xkbcomp/action.c"
#include "src/xkbcomp/ast-build.c"
#define HandleGlobalVar c9_compat_HandleGlobalVar
#include "src/xkbcomp/compat.c"
#undef HandleGlobalVar

#include "src/xkbcomp/expr.c"
#include "src/xkbcomp/include.c"
#include "src/xkbcomp/keycodes.c"
#include "src/xkbcomp/keymap.c"
#include "src/xkbcomp/keymap-dump.c"
#include "src/xkbcomp/keywords.c"
#include "src/xkbcomp/scanner.c"
#define HandleGlobalVar c9_symbols_HandleGlobalVar
#include "src/xkbcomp/symbols.c"
#undef HandleGlobalVar

#include "src/xkbcomp/types.c"
#include "src/xkbcomp/vmod.c"
#include "src/xkbcomp/xkbcomp.c"
#include "src/xkbcomp/eden-generated/parser.c"

/* RMLVO rule compilation is never used: WS compiles the embedded US keymap
 * from a string, so the upstream rules.c (which collides with
 * compose/parser.c's TOK_* enumerators in one translation unit) is omitted.
 * text.c still references this internal symbol; keep its failure path. */
bool
xkb_components_from_rules(struct xkb_context *ctx,
                          const struct xkb_rule_names *rmlvo,
                          struct xkb_component_names *out)
{
    (void) ctx;
    (void) rmlvo;
    (void) out;
    return false;
}

#undef HIDDEN

#endif /* RAVYN_XKB_IMPL_H */
