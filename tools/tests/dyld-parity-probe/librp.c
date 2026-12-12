#include <stdio.h>

int rp_value(void) { return 7; }

__attribute__((destructor)) static void rp_fini(void) { fprintf(stderr, "DTOR librp\n"); }
