/* A5: guest probe for Apple's confstr user-directory contract. */
#include <stdio.h>
#include <unistd.h>

int
main(void)
{
	char buf[2048];
	static const struct {
		int name;
		const char *label;
	} names[] = {
		{ _CS_DARWIN_USER_DIR, "DIR" },
		{ _CS_DARWIN_USER_TEMP_DIR, "TEMP" },
		{ _CS_DARWIN_USER_CACHE_DIR, "CACHE" },
	};
	size_t i;

	for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
		size_t n = confstr(names[i].name, buf, sizeof(buf));
		printf("A5-CS-%s=%s\n", names[i].label,
		    (n != 0 && n <= sizeof(buf)) ? buf : "");
	}
	return 0;
}
