// SPDX-License-Identifier: MPL-2.0
#include <stdio.h>
#include <stdlib.h>
int c28_a_func(void);
static void logline(const char* s){ const char* p=getenv("C28_LOG"); if(!p)p="c28-init.log"; FILE* f=fopen(p,"a"); if(f){fprintf(f,"%s\n",s);fclose(f);} }
__attribute__((constructor)) static void initB(void){ logline("init-B"); }
int c28_b_func(void){ return c28_a_func() * 2; }
