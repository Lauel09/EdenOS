#include <stdio.h>

__attribute__((constructor(102))) static void c2_102(void) { fprintf(stderr, "CTOR init2 prio102\n"); }
__attribute__((constructor)) static void c2_default(void) { fprintf(stderr, "CTOR init2 default\n"); }
__attribute__((destructor)) static void d2(void) { fprintf(stderr, "DTOR init2\n"); }

int init2_value(void) { return 2; }
