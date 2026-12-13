/* SPDX-License-Identifier: MPL-2.0 */
/*
 * H10 ObjC probe: an uncaught exception reaches the default handler
 * (libobjc), whose abort is reported by libsystem_c.  A private root class
 * avoids depending on Foundation, which installs its own handler.
 */

#include <objc/runtime.h>
#include <stdio.h>
#include <string.h>

@interface H10Exception
{
	Class isa;
}
+ (id)new;
- (id)retain;
- (void)release;
- (id)autorelease;
@end

@implementation H10Exception
+ (id)new
{
	return class_createInstance(self, 0);
}
- (id)retain
{
	return self;
}
- (void)release
{
}
- (id)autorelease
{
	return self;
}
@end

int
main(int argc, char **argv)
{
	const char *what = argc > 1 ? argv[1] : "caught";

	setvbuf(stdout, NULL, _IONBF, 0);
	if (strcmp(what, "uncaught") == 0) {
		fprintf(stderr, "H10-OBJC-THROW begin\n");
		@throw [H10Exception new];
	}
	@try {
		@throw [H10Exception new];
	} @catch (id e) {
		printf("H10-OBJC-CAUGHT PASS class=%s\n",
		    object_getClassName(e));
	}
	return 0;
}
