// SPDX-License-Identifier: MPL-2.0
#include <stdio.h>
#include <stdlib.h>
static void logline(const char* s){ const char* p=getenv("C28_LOG"); if(!p)p="c28-init.log"; FILE* f=fopen(p,"a"); if(f){fprintf(f,"%s\n",s);fclose(f);} }
static void exitA(void){ logline("exit-A"); }
__attribute__((constructor)) static void initA(void){ logline("init-A"); atexit(exitA); }
__thread int c28_tlv = 7;
int c28_a_var = 41;
int c28_a_func(void){ return c28_a_var + 1; }
void c28_tlv_set(int v){ c28_tlv = v; }
int c28_tlv_get(void){ return c28_tlv; }
