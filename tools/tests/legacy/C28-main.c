// SPDX-License-Identifier: MPL-2.0
#define _GNU_SOURCE 1
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <limits.h>
int c28_a_func(void);
int c28_b_func(void);
void c28_tlv_set(int);
int c28_tlv_get(void);
extern __thread int c28_tlv;
__attribute__((weak_import)) int c28_weak_func(void);
int c28_interposed_target(void){ return 42; }
int c28_int_call(void);
static void logline(const char* s){ const char* p=getenv("C28_LOG"); if(!p)p="c28-init.log"; FILE* f=fopen(p,"a"); if(f){fprintf(f,"%s\n",s);fclose(f);} }
static void exit_first(void){ logline("exit-main-first-registered"); }
static void exit_second(void){ logline("exit-main-second"); }
static void printer(void){
  const char* p=getenv("C28_LOG"); if(!p)p="c28-init.log";
  FILE* f=fopen(p,"r"); printf("EXITLOG="); if(f){ char buf[256]; int first=1; while(fgets(buf,sizeof(buf),f)){ char* nl=strchr(buf,'\n'); if(nl)*nl=0; if(!first)putchar(','); first=0; printf("%s",buf); } fclose(f);} printf("\n"); fflush(stdout);
}
static void show_initlog(void){
  const char* p=getenv("C28_LOG"); if(!p)p="c28-init.log";
  FILE* f=fopen(p,"r"); printf("INITLOG="); if(f){ char buf[256]; int first=1; while(fgets(buf,sizeof(buf),f)){ char* nl=strchr(buf,'\n'); if(nl)*nl=0; if(!first)putchar(','); first=0; printf("%s",buf); } fclose(f);} printf("\n"); fflush(stdout);
}
static const char* base(const char* s){ const char* b=strrchr(s,'/'); return b?b+1:s; }
int main(void){
  atexit(printer);
  atexit(exit_first);
  atexit(exit_second);
  printf("C28-START\n"); fflush(stdout);
  printf("a-func=%d\n", c28_a_func());
  printf("b-reexport=%d\n", c28_b_func());
  printf("weak-present=%d\n", c28_weak_func ? c28_weak_func() : -1);
  printf("weak-missing=dlsym-below\n");
  printf("interpose=%d\n", c28_int_call());
  c28_tlv_set(123); printf("tlv-lib=%d direct=%d\n", c28_tlv_get(), c28_tlv);
  c28_tlv = 55; printf("tlv-direct-set-libget=%d\n", c28_tlv_get());
  void* up = dlopen("@loader_path/libC28up.dylib", RTLD_NOW);
  printf("upward-dlopen=%s\n", up?"ok":"fail");
  if(up){ void* (*uf)(void)=(void*(*)(void))dlsym(up,"c28_up_func"); printf("upward-call=%d\n", (int)((long(*)(void))uf)()); void* af2=dlsym(up,"c28_a_func"); printf("upward-same-a=%d\n", af2==(void*)&c28_a_func); }
  else printf("upward-err=%s\n", dlerror());
  void* up2 = dlopen("@loader_path/libC28up2.dylib", RTLD_NOW);
  printf("upward2-dlopen=%s\n", up2?"ok":"fail");
  if(up2){ void* uf2=dlsym(up2,"c28_up2_func"); printf("upward2-call=%d\n", (int)((long(*)(void))uf2)()); void* af3=dlsym(up2,"c28_a_func"); printf("upward2-same-a=%d\n", af3==(void*)&c28_a_func); }
  else printf("upward2-err=%s\n", dlerror());
  void* h = dlopen("/nonexistent/libNope.dylib", RTLD_NOW);
  const char* e = dlerror(); printf("dlopen-missing=%s err=%s\n", h?"ok":"null", e?e:"(null)");
  void* self = dlopen(NULL, RTLD_NOW);
  void* miss = dlsym(self, "c28_no_such_symbol_xyz");
  e = dlerror(); printf("dlsym-missing=%s err=%s\n", miss?"ok":"null", e?e:"(null)");
  void* txt = dlopen("/tmp", RTLD_NOW);
  e = dlerror(); printf("dlopen-dir=%s err=%s\n", txt?"ok":"null", e?e:"(null)");
  Dl_info di;
  printf("dladdr-afunc rc=%d base-match=%d name=%s sname=%s\n", dladdr((void*)&c28_a_func,&di), (di.dli_fname&&strstr(di.dli_fname,"libC28a.dylib"))?1:0, di.dli_fname?base(di.dli_fname):"(null)", di.dli_sname?di.dli_sname:"(null)");
  printf("dladdr-main rc=%d sname=%s\n", dladdr((void*)&main,&di), di.dli_sname?di.dli_sname:"(null)");
  printf("dladdr-null rc=%d\n", dladdr(NULL,&di));
  int stackv=0; int rc=dladdr(&stackv,&di); printf("dladdr-stack rc=%d sname=%s\n", rc, (rc&&di.dli_sname)?di.dli_sname:"(null)");
  uint32_t n=_dyld_image_count(); printf("image-count=>=%d\n", n>=4);
  printf("image0-basename=%s\n", base(_dyld_get_image_name(0)));
  { Dl_info mdi; int mrc=dladdr((void*)&main,&mdi); printf("image0-is-main=%d\n", (mrc&&mdi.dli_fbase==(void*)_dyld_get_image_header(0))); }
  int foundA=0, foundB=0;
  for(uint32_t i=0;i<n;i++){ const char* nm=_dyld_get_image_name(i); if(nm){ if(strstr(nm,"libC28a.dylib"))foundA=1; if(strstr(nm,"libC28b.dylib"))foundB=1; } }
  printf("dyld-images A=%d B=%d count=%u\n", foundA, foundB, n);
  show_initlog();
  printf("C28-END\n"); fflush(stdout);
  return 0;
}
