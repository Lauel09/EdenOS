/* B5: host-vs-guest probe for the three libdispatch ABI exports added this
 * sprint.  Output must be byte-identical on the Apple host and in the guest.
 * Voucher helpers are private SPI (Apple's CLT SDK has no voucher.h), so their
 * ABI presence is checked with dlsym; the flattened-bytes SPI is called on a
 * real dispatch_data object (the only one of the three with a safe public
 * argument). */
#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

extern const void *dispatch_data_get_flattened_bytes_4libxpc(dispatch_data_t);

static void
sym(const char *name)
{
	printf("B5-sym-%s=%s\n", name,
	    dlsym(RTLD_DEFAULT, name) ? "present" : "missing");
}

int
main(void)
{
	static const char payload[] = "B5probe42";
	dispatch_data_t d;
	const void *flat;

	setvbuf(stdout, NULL, _IONBF, 0);
	printf("B5-PROBE-BEG\n");

	sym("voucher_retain");
	sym("voucher_release");
	sym("dispatch_data_get_flattened_bytes_4libxpc");

	d = dispatch_data_create(payload, sizeof(payload) - 1, NULL,
	    DISPATCH_DATA_DESTRUCTOR_DEFAULT);
	printf("B5-data-create=%s\n", d ? "ok" : "null");
	flat = dispatch_data_get_flattened_bytes_4libxpc(d);
	printf("B5-flat=%s\n",
	    (flat && !memcmp(flat, payload, sizeof(payload) - 1)) ? "ok" : "bad");
	if (d)
		dispatch_release(d);

	printf("B5-PROBE-END\n");
	return 0;
}
