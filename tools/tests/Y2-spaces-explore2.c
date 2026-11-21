/* Host-only clean-room exploration: SLSCopyManagedDisplaySpaces value shape. */
#include <stdio.h>
#include <stdlib.h>
#include <CoreFoundation/CoreFoundation.h>
extern int CGSMainConnectionID(void);
extern CFArrayRef SLSCopyManagedDisplaySpaces(int cid);

static void descr(const char *label, CFTypeRef v)
{
    if (!v) { printf("%s=NULL\n", label); return; }
    const char *t = "other";
    if (CFGetTypeID(v)==CFArrayGetTypeID()) t="array";
    else if (CFGetTypeID(v)==CFDictionaryGetTypeID()) t="dict";
    else if (CFGetTypeID(v)==CFStringGetTypeID()) t="string";
    else if (CFGetTypeID(v)==CFNumberGetTypeID()) t="number";
    printf("%s_TYPE=%s\n", label, t);
}
static void cstr(char *buf, size_t n, CFTypeRef v)
{
    buf[0] = 0;
    if (!v) return;
    if (CFGetTypeID(v)==CFStringGetTypeID())
        CFStringGetCString((CFStringRef)v, buf, n, kCFStringEncodingUTF8);
    else if (CFGetTypeID(v)==CFNumberGetTypeID()) {
        long long lv=0; CFNumberGetValue((CFNumberRef)v,kCFNumberLongLongType,&lv);
        snprintf(buf,n,"%lld",lv);
    }
}
int main(void)
{
    setvbuf(stdout,NULL,_IONBF,0);
    CFArrayRef a = SLSCopyManagedDisplaySpaces(CGSMainConnectionID());
    descr("MDS", a);
    if (!a) return 0;
    printf("MDS_COUNT=%ld\n", CFArrayGetCount(a));
    for (long i=0;i<CFArrayGetCount(a) && i<4;i++) {
        CFTypeRef e = CFArrayGetValueAtIndex(a, i);
        char lab[32]; snprintf(lab,sizeof lab,"MDS_E%ld",i);
        descr(lab, e);
        if (e && CFGetTypeID(e)==CFDictionaryGetTypeID()) {
            CFIndex n=CFDictionaryGetCount((CFDictionaryRef)e);
            printf("MDS_E%ld_COUNT=%ld\n", i, n);
            CFStringRef *ks=malloc((size_t)(n?n:1)*sizeof(CFStringRef));
            CFDictionaryGetKeysAndValues((CFDictionaryRef)e,(const void**)ks,NULL);
            for (CFIndex j=0;j<n;j++) {
                char kb[128], vb[128]; cstr(kb,sizeof kb,ks[j]);
                CFTypeRef val=CFDictionaryGetValue((CFDictionaryRef)e,ks[j]);
                cstr(vb,sizeof vb,val);
                printf("MDS_E%ld_KEY_%ld=%s\n",i,j,kb);
                char vl[32]; snprintf(vl,sizeof vl,"MDS_E%ld_VAL_%ld",i,j);
                descr(vl,val);
                if (vb[0]) printf("%s=%s\n",vl,vb);
                if (val && CFGetTypeID(val)==CFArrayGetTypeID())
                    printf("MDS_E%ld_VAL_%ld_COUNT=%ld\n",i,j,CFArrayGetCount((CFArrayRef)val));
            }
            free(ks);
        }
    }
    return 0;
}
