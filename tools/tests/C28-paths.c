// SPDX-License-Identifier: MPL-2.0
#include <stdio.h>
#include <dlfcn.h>
static void t(const char* label, const char* path){ void* h=dlopen(path,RTLD_NOW); printf("%s=%s",label,h?"ok":"fail"); if(h){ void* s=dlsym(h,"c28_a_func"); printf(" sym=%s",s?"ok":"miss"); dlclose(h);} else printf(" err=%s",dlerror()); printf("\n"); }
int main(void){
  t("loader_path","@loader_path/libC28a.dylib");
  t("executable_path","@executable_path/libC28a.dylib");
  t("rpath","@rpath/libC28a.dylib");
  t("plain-name","libC28a.dylib");
  printf("PATHS-END\n");
  return 0;
}
