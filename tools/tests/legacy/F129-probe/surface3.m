// SPDX-License-Identifier: MPL-2.0
// F129: runtime class/method surface dump without sending any messages
// (surface2.m's [c class] crashes in NSObjCGetFastForwardTarget on the
// locally-built Foundation). Output format matches surface2.m so
// tools/tests/F113-probe/header-gaps.py reads it unchanged.
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static int cmpStr(const void*a,const void*b){ return strcmp(*(char*const*)a,*(char*const*)b); }
int main(void){
  setvbuf(stdout,NULL,_IONBF,0);
  @autoreleasepool{
    int n=objc_getClassList(NULL,0);
    Class*list=malloc(sizeof(Class)*n);
    objc_getClassList(list,n);
    char**lines=NULL; int cap=0,cnt=0;
    #define ADD(s) do{ if(cnt>=cap){cap=cap?cap*2:8192; lines=realloc(lines,sizeof(char*)*cap);} lines[cnt++]=strdup(s);}while(0)
    char buf[4096];
    for(int i=0;i<n;i++){
      Class c=list[i];
      const char*name=class_getName(c);
      const char*img=class_getImageName(c);
      Class sup=class_getSuperclass(c);
      snprintf(buf,sizeof buf,"CLASS %s super=%s imgimg=%s",name,sup?class_getName(sup):"nil",img?img:"nil");
      ADD(buf);
      unsigned int mc=0; Method*ms=class_copyMethodList(c,&mc);
      for(unsigned j=0;j<mc;j++){ snprintf(buf,sizeof buf,"M %s -%s %s",name,sel_getName(method_getName(ms[j])),method_getTypeEncoding(ms[j])); ADD(buf);} free(ms);
      unsigned int cc=0; Method*cms=class_copyMethodList(object_getClass(c),&cc);
      for(unsigned j=0;j<cc;j++){ snprintf(buf,sizeof buf,"M %s +%s %s",name,sel_getName(method_getName(cms[j])),method_getTypeEncoding(cms[j])); ADD(buf);} free(cms);
    }
    qsort(lines,cnt,sizeof(char*),cmpStr);
    for(int i=0;i<cnt;i++) printf("%s\n",lines[i]);
    printf("TOTAL %d\n",cnt);
  }
  return 0;
}
