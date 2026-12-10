/* Host-only clean-room exploration: nested keys of managed-display spaces. */
#include <stdio.h>
#include <stdlib.h>
#include <CoreFoundation/CoreFoundation.h>
extern int CGSMainConnectionID(void);
extern CFArrayRef SLSCopyManagedDisplaySpaces(int cid);

static void cstr(char *b, size_t n, CFTypeRef v) {
    b[0]=0; if(!v) return;
    if(CFGetTypeID(v)==CFStringGetTypeID()) CFStringGetCString((CFStringRef)v,b,n,kCFStringEncodingUTF8);
    else if(CFGetTypeID(v)==CFNumberGetTypeID()){ long long l=0; CFNumberGetValue((CFNumberRef)v,kCFNumberLongLongType,&l); snprintf(b,n,"%lld",l); }
}
static void dumpdict(const char *lab, CFDictionaryRef d) {
    CFIndex n=CFDictionaryGetCount(d);
    printf("%s_COUNT=%ld\n",lab,n);
    CFStringRef *ks=malloc((size_t)(n?n:1)*sizeof(CFStringRef));
    CFDictionaryGetKeysAndValues(d,(const void**)ks,NULL);
    for(CFIndex j=0;j<n;j++){
        char kb[128]; cstr(kb,sizeof kb,ks[j]);
        CFTypeRef val=CFDictionaryGetValue(d,ks[j]);
        char vb[128]; cstr(vb,sizeof vb,val);
        printf("%s_KEY_%ld=%s\n",lab,j,kb);
        if(CFGetTypeID(val)==CFNumberGetTypeID()) printf("%s_KEY_%ld_TYPE=number\n",lab,j);
        else if(CFGetTypeID(val)==CFStringGetTypeID()) printf("%s_KEY_%ld_TYPE=string\n",lab,j);
        else if(CFGetTypeID(val)==CFDictionaryGetTypeID()) printf("%s_KEY_%ld_TYPE=dict\n",lab,j);
        else if(CFGetTypeID(val)==CFArrayGetTypeID()) printf("%s_KEY_%ld_TYPE=array\n",lab,j);
        else printf("%s_KEY_%ld_TYPE=other\n",lab,j);
        if(vb[0]) printf("%s_KEY_%ld_VAL=%s\n",lab,j,vb);
    }
    free(ks);
}
int main(void){
 setvbuf(stdout,NULL,_IONBF,0);
 CFArrayRef a=SLSCopyManagedDisplaySpaces(CGSMainConnectionID());
 CFDictionaryRef d=(CFDictionaryRef)CFArrayGetValueAtIndex(a,0);
 CFTypeRef cur=CFDictionaryGetValue(d,CFSTR("Current Space"));
 printf("CUR_TYPE=%s\n", CFGetTypeID(cur)==CFDictionaryGetTypeID()?"dict":"other");
 if(cur && CFGetTypeID(cur)==CFDictionaryGetTypeID()) dumpdict("CUR",(CFDictionaryRef)cur);
 CFArrayRef sp=(CFArrayRef)CFDictionaryGetValue(d,CFSTR("Spaces"));
 printf("SP_COUNT=%ld\n",CFArrayGetCount(sp));
 for(long i=0;i<CFArrayGetCount(sp)&&i<4;i++){
   CFTypeRef e=CFArrayGetValueAtIndex(sp,i);
   printf("SP%ld_TYPE=%s\n",i,CFGetTypeID(e)==CFDictionaryGetTypeID()?"dict":"other");
   if(e&&CFGetTypeID(e)==CFDictionaryGetTypeID()){ char l[32];snprintf(l,sizeof l,"SP%ld",i);dumpdict(l,(CFDictionaryRef)e);}
 }
 return 0;
}
