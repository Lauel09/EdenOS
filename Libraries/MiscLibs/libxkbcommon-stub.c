/*
 * libxkbcommon-stub.c: Minimal xkbcommon stub for ravynOS
 *
 * Provides just enough of the libxkbcommon API for WindowServer to
 * compile and run.  Keyboard input will not produce correct keysyms;
 * this stub can be replaced with the real libxkbcommon later.
 */

#include <xkbcommon/xkbcommon-keysyms.h>
#include <stdlib.h>
#include <string.h>

/* Minimal type definitions - real xkbcommon.h is NOT included to avoid
 * conflicting function declarations. WindowServer only needs the stub API. */
typedef uint32_t xkb_keycode_t;
typedef uint32_t xkb_keysym_t;

enum xkb_context_flags {
	XKB_CONTEXT_NO_FLAGS = 0,
};

enum xkb_keymap_compile_flags {
	XKB_KEYMAP_COMPILE_NO_FLAGS = 0,
};

enum xkb_key_direction {
	XKB_KEY_UP,
	XKB_KEY_DOWN,
};

enum xkb_state_mod_index {
	XKB_STATE_MOD_INDEX_DEPRESSED = 0,
	XKB_STATE_MOD_INDEX_LATCHED,
	XKB_STATE_MOD_INDEX_LOCKED,
	XKB_STATE_MOD_INDEX_EFFECTIVE,
};

struct xkb_context {
	int dummy;
};

struct xkb_keymap {
	int dummy;
};

struct xkb_state {
	int dummy;
};

/*
 * xkb_context_new - create a new context
 */
struct xkb_context *
xkb_context_new(enum xkb_context_flags flags)
{
#pragma unused(flags)
	return calloc(1, sizeof(struct xkb_context));
}

/*
 * xkb_context_unref - release a context
 */
void
xkb_context_unref(struct xkb_context *context)
{
	free(context);
}

/*
 * xkb_keymap_new_from_names - create a keymap from RMLVO names
 */
struct xkb_keymap *
xkb_keymap_new_from_names(struct xkb_context * __unused context,
    const struct xkb_rule_names * __unused names,
    enum xkb_keymap_compile_flags __unused flags)
{
	return calloc(1, sizeof(struct xkb_keymap));
}

/*
 * xkb_keymap_unref - release a keymap
 */
void
xkb_keymap_unref(struct xkb_keymap *keymap)
{
	free(keymap);
}

/*
 * xkb_state_new - create a new input state
 */
struct xkb_state *
xkb_state_new(struct xkb_keymap * __unused keymap)
{
	return calloc(1, sizeof(struct xkb_state));
}

/*
 * xkb_state_unref - release an input state
 */
void
xkb_state_unref(struct xkb_state *state)
{
	free(state);
}

/*
 * xkb_state_key_get_one_sym - get the keysym for a key
 */
xkb_keysym_t
xkb_state_key_get_one_sym(struct xkb_state * __unused state,
    xkb_keycode_t __unused key)
{
	return XKB_KEY_NoSymbol;
}

/*
 * xkb_state_update_key - update the state for a key press/release
 */
int
xkb_state_update_key(struct xkb_state * __unused state,
    xkb_keycode_t __unused key, enum xkb_key_direction __unused direction)
{
	return 0;
}

/*
 * xkb_state_key_get_utf8 - get UTF-8 text for a key
 */
size_t
xkb_state_key_get_utf8(struct xkb_state * __unused state,
    xkb_keycode_t __unused key, char * __unused buffer, size_t __unused size)
{
	return 0;
}

/*
 * xkb_state_mod_name_is_active - check if a modifier is active
 */
int
xkb_state_mod_name_is_active(struct xkb_state * __unused state,
    const char * __unused name, enum xkb_state_mod_index __unused type)
{
	return 0;
}

/*
 * xkb_keymap_num_layouts - number of layouts (stub)
 */
int
xkb_keymap_num_layouts(struct xkb_keymap * __unused keymap)
{
	return 1;
}

/*
 * xkb_keymap_num_mods - number of modifiers (stub)
 */
int
xkb_keymap_num_mods(struct xkb_keymap * __unused keymap)
{
	return 0;
}
