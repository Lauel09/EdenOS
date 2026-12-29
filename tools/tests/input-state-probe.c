/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Small client probe for issues #359 and #366: prints the current modifier,
 * letter, mouse-button and SLS mouse-button state while the caller holds and
 * releases input.  The label argument names the held/released state.
 * --locked prints one lock-screen leak check (expected 0x0).
 *
 * EDEN-MACOS-REF: -framework CoreGraphics
 */
#include <CoreGraphics/CGGeometry.h>
#include <CoreGraphics/CGEvent.h>
#if __has_include(<CoreGraphics/CGEventSource.h>)
#include <CoreGraphics/CGEventSource.h>
#endif
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef int (*sls_button_state_fn)(int, unsigned int *);

int
main(int argc, char **argv)
{
	const char *label = (argc > 1) ? argv[1] : "state";
	const CGEventSourceStateID sid = kCGEventSourceStateCombinedSessionState;
	const CGEventFlags mask = kCGEventFlagMaskAlphaShift | kCGEventFlagMaskShift |
	    kCGEventFlagMaskControl | kCGEventFlagMaskAlternate |
	    kCGEventFlagMaskCommand;
	sls_button_state_fn sls_btn =
	    (sls_button_state_fn)dlsym(RTLD_DEFAULT, "SLSGetCurrentMouseButtonState");
	unsigned int sls_state = 0;
	int sls_rc = -1;

	if (sls_btn != NULL)
		sls_rc = sls_btn(0, &sls_state);

	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc > 1 && strcmp(argv[1], "--locked") == 0) {
		unsigned int leaked = 0;
		if (CGEventSourceKeyState(sid, 0x38))
			leaked |= 1u;
		if (CGEventSourceKeyState(sid, 0x00))
			leaked |= 2u;
		if ((CGEventSourceFlagsState(sid) & mask) != 0)
			leaked |= 4u;
		if (CGEventSourceButtonState(sid, kCGMouseButtonLeft) ||
		    CGEventSourceButtonState(sid, kCGMouseButtonRight) ||
		    CGEventSourceButtonState(sid, kCGMouseButtonCenter))
			leaked |= 8u;
		if (sls_btn != NULL && (sls_rc != 0 || sls_state != 0x14u))
			leaked |= 16u;
		printf("CHECK locked_input: 0x%x\n", leaked);
		return 0;
	}
	printf("CHECK %s_shift: %d\n", label,
	    CGEventSourceKeyState(sid, 0x38) ? 1 : 0);
	printf("CHECK %s_a: %d\n", label,
	    CGEventSourceKeyState(sid, 0x00) ? 1 : 0);
	printf("CHECK %s_button_left: %d\n", label,
	    CGEventSourceButtonState(sid, kCGMouseButtonLeft) ? 1 : 0);
	printf("CHECK %s_button_right: %d\n", label,
	    CGEventSourceButtonState(sid, kCGMouseButtonRight) ? 1 : 0);
	printf("CHECK %s_button_center: %d\n", label,
	    CGEventSourceButtonState(sid, kCGMouseButtonCenter) ? 1 : 0);
	printf("CHECK %s_flags: 0x%llx\n", label,
	    (unsigned long long)(CGEventSourceFlagsState(sid) & mask));
	printf("CHECK %s_sls_rc: %d\n", label, sls_rc);
	printf("CHECK %s_sls_buttons: 0x%x\n", label, sls_state);
	return 0;
}
