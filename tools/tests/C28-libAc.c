// SPDX-License-Identifier: MPL-2.0
#include <stdio.h>
#include <stdlib.h>
static void logline(const char* s){ const char* p=getenv("C28_LOG"); if(!p)p="c28-init.log"; FILE* f=fopen(p,"a"); if(f){fprintf(f,"%s\n",s);fclose(f);} }
__attribute__((constructor)) static void initAc(void){ logline("init-Ac"); }
int c28_ac_var = 10;
int c28_ac_func(void){ return c28_ac_var + 5; }
