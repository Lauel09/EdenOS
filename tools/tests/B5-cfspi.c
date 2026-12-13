#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>

extern CFDictionaryRef _CFCopySupplementalVersionDictionary(void);

int
main(void)
{
	CFDictionaryRef d = _CFCopySupplementalVersionDictionary();

	printf("dict=%p\n", (void *)d);
	if (d) {
		CFShow(d);
		CFRelease(d);
	}
	return 0;
}
