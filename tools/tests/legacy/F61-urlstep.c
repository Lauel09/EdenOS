// SPDX-License-Identifier: MPL-2.0
// F61 diagnostic: step through the first F56-cf-core URL calls with unbuffered
// output and an alarm, to locate a guest hang.
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <signal.h>
#include <unistd.h>

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    alarm(20);
    printf("urlstep 0 main\n");
    CFStringRef s = CFSTR("https://example.com/a/b/");
    printf("urlstep 1 cfstr %p\n", (void *)s);
    CFURLRef base = CFURLCreateWithString(NULL, s, NULL);
    printf("urlstep 2 base %d\n", base != NULL);
    CFStringRef r = CFSTR("../c/d?q=1#f");
    printf("urlstep 3 cfstr-rel\n");
    CFURLRef rel = CFURLCreateWithString(NULL, r, base);
    printf("urlstep 4 rel %d\n", rel != NULL);
    CFURLRef abs = rel ? CFURLCopyAbsoluteURL(rel) : NULL;
    printf("urlstep 5 abs %d\n", abs != NULL);
    if (abs) {
        CFStringRef str = CFURLGetString(abs);
        printf("urlstep 6 string %d\n", str != NULL);
        if (str) CFShow(str);
    }
    printf("urlstep DONE\n");
    return 0;
}
