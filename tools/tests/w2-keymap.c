/*
 * w2-keymap - host unit test for tools/tests/w2-keymap.h.
 *
 * Verifies the PS/2 set-1 -> evdev -> macOS virtual keycode table against
 * the Apple SDK's HIToolbox/Events.h (the ground truth for NSEvent.keyCode).
 * Run on the Mac host:
 *   clang -I$SDK/.../HIToolbox.framework/Headers -o w2-keymap w2-keymap.c
 * Prints "W2KEYMAP-PASS" or failure details.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <Events.h>
#include "w2-keymap.h"

static int fails;

static void check(int ok, const char *what)
{
	if (!ok) {
		printf("W2KEYMAP FAIL %s\n", what);
		fails++;
	}
}

/* A representative subset whose kVK_* values are pinned to the SDK enum, not
 * to magic numbers in the table.  This is what keeps the table honest. */
struct expected { const char *name; uint16_t set1, evdev; uint16_t kvk; };
static const struct expected expected[] = {
	{ "a", 0x1e, 0x1e, kVK_ANSI_A },
	{ "s", 0x1f, 0x1f, kVK_ANSI_S },
	{ "z", 0x2c, 0x2c, kVK_ANSI_Z },
	{ "0", 0x0b, 0x0b, kVK_ANSI_0 },
	{ "return", 0x1c, 0x1c, kVK_Return },
	{ "tab", 0x0f, 0x0f, kVK_Tab },
	{ "space", 0x39, 0x2e, kVK_Space },
	{ "backspace", 0x0e, 0x0e, kVK_Delete },
	{ "escape", 0x01, 0x01, kVK_Escape },
	{ "shift", 0x2a, 0x2a, kVK_Shift },
	{ "capslock", 0x3a, 0x3a, kVK_CapsLock },
	{ "option", 0x38, 0x38, kVK_Option },
	{ "control", 0x1d, 0x1d, kVK_Control },
	{ "up", 0x48, 0xc8, kVK_UpArrow },
	{ "down", 0x50, 0xd0, kVK_DownArrow },
	{ "left", 0x4b, 0xcb, kVK_LeftArrow },
	{ "right", 0x4d, 0xcd, kVK_RightArrow },
};

int main(void)
{
	const size_t n = sizeof(w2_keymap) / sizeof(w2_keymap[0]);

	/* Non-extended set-1 codes equal evdev codes, except space (0x39 -> 0x2e). */
	for (size_t i = 0; i < n; i++) {
		if (w2_keymap[i].extended)
			continue;
		if (w2_keymap[i].set1 == 0x39)
			check(w2_keymap[i].evdev == 0x2e, "space evdev mapping");
		else
			check(w2_keymap[i].evdev == w2_keymap[i].set1,
			    w2_keymap[i].name);
	}

	/* kVK_ values must be unique (two keys cannot share a virtual keycode). */
	for (size_t i = 0; i < n; i++)
		for (size_t j = i + 1; j < n; j++)
			check(w2_keymap[i].kvk != w2_keymap[j].kvk, "duplicate kVK");

	/* Pin the named subset against the actual SDK enum values. */
	for (size_t e = 0; e < sizeof(expected) / sizeof(expected[0]); e++) {
		int found = 0;
		for (size_t i = 0; i < n; i++) {
			if (strcmp(w2_keymap[i].name, expected[e].name) == 0) {
				found = 1;
				check(w2_keymap[i].set1 == expected[e].set1 &&
				    w2_keymap[i].evdev == expected[e].evdev &&
				    w2_keymap[i].kvk == expected[e].kvk,
				    expected[e].name);
				break;
			}
		}
		check(found, expected[e].name);
	}

	if (fails)
		return 1;
	printf("W2KEYMAP-PASS (%zu entries, SDK HIToolbox/Events.h)\n", n);
	return 0;
}
