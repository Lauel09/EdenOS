#include <stdio.h>

__attribute__((constructor(101))) static void c1_101(void) { fprintf(stderr, "CTOR init1 prio101\n"); }
__attribute__((constructor)) static void c1_default(void) { fprintf(stderr, "CTOR init1 default\n"); }
__attribute__((destructor)) static void d1(void) { fprintf(stderr, "DTOR init1\n"); }

int init1_value(void) { return 1; }
