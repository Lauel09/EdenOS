/* SPDX-License-Identifier: MPL-2.0 */
#import <objc/runtime.h>
#import <objc/message.h>
#import <IOSurface/IOSurface.h>
#import <CoreFoundation/CoreFoundation.h>
#include <mach/mach.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <unistd.h>
#include <sys/wait.h>
extern size_t IOSurfaceGetPropertyAlignment(CFStringRef);
extern size_t IOSurfaceGetPropertyMaximum(CFStringRef);
extern size_t IOSurfaceAlignProperty(CFStringRef,size_t);
static void emit(const char *fmt,...) __attribute__((format(printf,1,2)));
static void emit(const char *fmt,...){va_list ap;va_start(ap,fmt);vprintf(fmt,ap);va_end(ap);fflush(stdout);}
static CFMutableDictionaryRef nd(void){return CFDictionaryCreateMutable(kCFAllocatorDefault,0,&kCFTypeDictionaryKeyCallBacks,&kCFTypeDictionaryValueCallBacks);}
static void di(CFMutableDictionaryRef d,CFStringRef k,long long v){CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&v);if(n){CFDictionarySetValue(d,k,n);CFRelease(n);}}
static void ds(CFMutableDictionaryRef d,CFStringRef k,const char *v){CFStringRef s=CFStringCreateWithCString(kCFAllocatorDefault,v,kCFStringEncodingUTF8);if(s){CFDictionarySetValue(d,k,s);CFRelease(s);}}
static IOSurfaceRef mk(CFMutableDictionaryRef d){IOSurfaceRef s=IOSurfaceCreate(d);if(d)CFRelease(d);return s;}
static IOSurfaceRef base16(void){CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);di(d,kIOSurfaceBytesPerElement,4);return mk(d);}
static long long numval(CFTypeRef v){long long x=-999999;if(v&&CFGetTypeID(v)==CFNumberGetTypeID())CFNumberGetValue(v,kCFNumberLongLongType,&x);return x;}
static const char *tname(CFTypeRef v){
    if(!v)return "none";
    CFTypeID t=CFGetTypeID(v);
    if(v==kCFNull)return "null";
    if(t==CFStringGetTypeID())return "string";
    if(t==CFNumberGetTypeID())return "number";
    if(t==CFBooleanGetTypeID())return "bool";
    if(t==CFDataGetTypeID())return "data";
    if(t==CFArrayGetTypeID())return "array";
    if(t==CFDictionaryGetTypeID())return "dict";
    if(t==CFSetGetTypeID())return "set";
    if(t==CFDateGetTypeID())return "date";
    if(t==CFUUIDGetTypeID())return "uuid";
    if(t==CFURLGetTypeID())return "url";
    return "other";
}
static int streq(CFTypeRef v,const char *s){if(!v||CFGetTypeID(v)!=CFStringGetTypeID())return 0;char b[96]="";CFStringGetCString((CFStringRef)v,b,sizeof(b),kCFStringEncodingUTF8);return strcmp(b,s)==0;}
/* HDA double saturation (arm64 fcvtzs pattern, host-measured) */
static void hda1(const char *tag,CFTypeRef v){
    IOSurfaceRef s=base16();IOSurfaceSetValue(s,CFSTR("HorizontalDisparityAdjustment"),v);
    CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("HorizontalDisparityAdjustment"));
    emit("F95 HDA %s ll=%lld sint32=%d\n",tag,numval(g),g&&CFGetTypeID(g)==CFNumberGetTypeID()&&CFNumberGetType(g)==kCFNumberSInt32Type);
    if(g)CFRelease(g);if(s)CFRelease(s);
}
static void gHDA(void){
    struct{const char *tag;double v;} ds_[]={{"d1e9",1e9},{"d1e10",1e10},{"d2^63",9223372036854775808.0},{"d9.3e18",9.3e18},{"d1e20",1e20},{"d1e300",1e300},{"dinf",INFINITY},{"d-inf",-INFINITY},{"dnan",NAN},{"d-1e20",-1e20},{"d-9.3e18",-9.3e18},{"d-2^63",-9223372036854775808.0},{"d-40000.9",-40000.9}};
    for(unsigned i=0;i<sizeof(ds_)/sizeof(ds_[0]);i++){CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberDoubleType,&ds_[i].v);hda1(ds_[i].tag,n);if(n)CFRelease(n);}
    {float fv=1e30f;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberFloatType,&fv);hda1("f1e30",n);if(n)CFRelease(n);}
    {float fv=-1e30f;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberFloatType,&fv);hda1("f-1e30",n);if(n)CFRelease(n);}
    {IOSurfaceRef s=base16();CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("HorizontalDisparityAdjustment"));emit("F95 HDA initial ll=%lld sint32=%d\n",numval(g),g&&CFGetTypeID(g)==CFNumberGetTypeID()&&CFNumberGetType(g)==kCFNumberSInt32Type);if(g)CFRelease(g);if(s)CFRelease(s);}
}
/* sniff non-string semantics, fork-isolated per case */
static CFTypeRef mkval(const char *tag){
    if(!strcmp(tag,"num")){long long v=9;return CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&v);}
    if(!strcmp(tag,"bool"))return kCFBooleanTrue;
    if(!strcmp(tag,"null"))return kCFNull;
    if(!strcmp(tag,"data")){unsigned char b[1]={7};return CFDataCreate(kCFAllocatorDefault,b,1);}
    if(!strcmp(tag,"array")){CFMutableArrayRef a=CFArrayCreateMutable(kCFAllocatorDefault,0,&kCFTypeArrayCallBacks);CFArrayAppendValue(a,CFSTR("x"));return a;}
    if(!strcmp(tag,"dict")){CFMutableDictionaryRef d=nd();ds(d,CFSTR("k"),"v");return d;}
    if(!strcmp(tag,"set")){CFTypeRef vs[1]={CFSTR("x")};return CFSetCreate(kCFAllocatorDefault,vs,1,&kCFTypeSetCallBacks);}
    if(!strcmp(tag,"date"))return CFDateCreate(kCFAllocatorDefault,0);
    if(!strcmp(tag,"datacp"))return CFDataCreate(kCFAllocatorDefault,(const uint8_t*)"DCI_P3",6);
    return NULL;
}
static void sniffkid(const char *key,const char *vtag,int mode){
    @try{
        CFTypeRef v=mkval(vtag);
        CFStringRef k=CFStringCreateWithCString(kCFAllocatorDefault,key,kCFStringEncodingUTF8);
        IOSurfaceRef s=NULL;CFTypeRef got=NULL;
        if(mode==0){s=base16();IOSurfaceSetValue(s,k,v);got=IOSurfaceCopyValue(s,k);emit("F95 SNF %s %s stored=%s\n",key,vtag,tname(got));}
        else if(mode==1){s=base16();CFMutableDictionaryRef d=nd();CFDictionarySetValue(d,k,v);IOSurfaceSetValues(s,d);CFRelease(d);got=IOSurfaceCopyValue(s,k);emit("F95 SNF %s %s setvalues-stored=%s\n",key,vtag,tname(got));}
        else{s=base16();@try{IOSurfaceSetValue(s,k,v);} @catch(id e){(void)e;} got=IOSurfaceCopyValue(s,k);emit("F95 SNF %s %s catchstored=%s\n",key,vtag,tname(got));}
        if(got)CFRelease(got);if(s)CFRelease(s);CFRelease(k);if(v&&v!=kCFNull&&v!=kCFBooleanTrue)CFRelease(v);
    }@catch(id e){
        typedef id (*Z2Send0)(id,SEL);
        id nm=((Z2Send0)(void*)objc_msgSend)(e,sel_registerName("name"));
        typedef const char *(*Z2SendC)(id,SEL);
        const char *cs=nm?((Z2SendC)(void*)objc_msgSend)(nm,sel_registerName("UTF8String")):NULL;
        emit("F95 SNF %s %s EXC %s\n",key,vtag,cs?cs:"?");
    }
}
static void gSNF(void){
    const char *vals[]={"num","bool","null","data","array","dict","set","date"};
    for(unsigned v=0;v<8;v++)sniffkid("IOSurfaceColorPrimaries",vals[v],0);
    for(unsigned v=0;v<8;v+=7)sniffkid("IOSurfaceTransferFunction",vals[v],0);
    sniffkid("IOSurfaceTransferFunction","bool",0);
    sniffkid("IOSurfaceTransferFunction","data",0);
    sniffkid("IOSurfaceChromaSubsampling","num",0);
    sniffkid("IOSurfaceChromaSubsampling","null",0);
    sniffkid("IOSurfaceFieldDetail","bool",0);
    sniffkid("IOSurfaceColorPrimaries","num",1);
    sniffkid("IOSurfaceColorPrimaries","num",2);
    sniffkid("IOSurfaceColorPrimaries","datacp",0);
    /* C NULL value: dropped, no raise (in-process safe on both) */
    {IOSurfaceRef s=base16();IOSurfaceSetValue(s,CFSTR("IOSurfaceColorPrimaries"),NULL);CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("IOSurfaceColorPrimaries"));emit("F95 SNF cp-nullcptr stored=%s\n",tname(g));if(g)CFRelease(g);if(s)CFRelease(s);}
    /* creation-dict non-string: created, top-level none (no raise) */
    {CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);long long nine=9;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&nine);CFDictionarySetValue(d,CFSTR("IOSurfaceColorPrimaries"),n);if(n)CFRelease(n);IOSurfaceRef s=mk(d);CFTypeRef g=s?IOSurfaceCopyValue(s,CFSTR("IOSurfaceColorPrimaries")):NULL;emit("F95 SNF cp-create-num created=%d stored=%s\n",s!=NULL,tname(g));if(g)CFRelease(g);if(s)CFRelease(s);}
}
/* NULL property traps */
static void prop1(const char *tag,int which){
    fflush(stdout);
    pid_t pid=fork();
    if(pid==0){
        size_t a=0;
        if(which==0)a=IOSurfaceGetPropertyAlignment(NULL);
        else if(which==1)a=IOSurfaceGetPropertyMaximum(NULL);
        else a=IOSurfaceAlignProperty(NULL,65);
        emit("F95 PRP %s ret=%zu\n",tag,a);fflush(stdout);_exit(0);
    }
    int st=0;waitpid(pid,&st,0);
    if(WIFSIGNALED(st))emit("F95 PRP %s SIG %d\n",tag,WTERMSIG(st));
    else emit("F95 PRP %s EXIT %d\n",tag,WIFEXITED(st)?WEXITSTATUS(st):-1);
}
static void gPRP(void){
    prop1("align",0);prop1("max",1);prop1("alignval",2);
    /* non-null sanity in-process */
    emit("F95 PRP width align=%zu max=%zu\n",IOSurfaceGetPropertyAlignment(kIOSurfaceWidth),IOSurfaceGetPropertyMaximum(kIOSurfaceWidth));
}
/* meta sync: wrapper re-reads kernel meta after post-materialization sets.
   Host wrapper shares local state; guest wrapper re-decodes the meta
   payload, so both must classify identically. */
static void classify(const char *who,IOSurfaceRef s,CFDateRef date,CFUUIDRef uuid,CFURLRef url){
    const char *keys[]={"CustNull","CustDate","CustSet","CustArr","CustDict","CustUuid","CustUrl","CustStr"};
    for(int i=0;i<8;i++){
        CFStringRef k=CFStringCreateWithCString(kCFAllocatorDefault,keys[i],kCFStringEncodingUTF8);
        CFTypeRef g=IOSurfaceCopyValue(s,k);
        emit("F95 META %s %s=%s",who,keys[i],tname(g));
        if(i==1&&g&&CFGetTypeID(g)==CFDateGetTypeID())emit(" dateeq=%d",(int)CFEqual(g,date));
        if(i==2&&g&&CFGetTypeID(g)==CFSetGetTypeID()){
            CFIndex n=CFSetGetCount((CFSetRef)g);emit(" cnt=%lu",(unsigned long)n);
            CFTypeRef vs[8];CFSetGetValues((CFSetRef)g,vs);
            int hasd=0,hass=0,hasn=0;for(CFIndex j=0;j<n&&j<8;j++){if(CFGetTypeID(vs[j])==CFDateGetTypeID())hasd=1;if(CFGetTypeID(vs[j])==CFStringGetTypeID())hass=1;if(vs[j]==kCFNull)hasn=1;}
            emit(" hasdate=%d hasstr=%d hasnull=%d",hasd,hass,hasn);
        }
        if(i==3&&g&&CFGetTypeID(g)==CFArrayGetTypeID()){
            CFIndex n=CFArrayGetCount((CFArrayRef)g);emit(" cnt=%lu",(unsigned long)n);
            for(CFIndex j=0;j<n&&j<5;j++)emit(" e%lu=%s",(unsigned long)j,tname(CFArrayGetValueAtIndex((CFArrayRef)g,j)));
        }
        if(i==4&&g&&CFGetTypeID(g)==CFDictionaryGetTypeID())emit(" inner=%s when=%s",tname(CFDictionaryGetValue((CFDictionaryRef)g,CFSTR("inner"))),tname(CFDictionaryGetValue((CFDictionaryRef)g,CFSTR("when"))));
        if(i==5&&g&&CFGetTypeID(g)==CFUUIDGetTypeID())emit(" uuidEq=%d",(int)CFEqual(g,uuid));
        if(i==6&&g&&CFGetTypeID(g)==CFURLGetTypeID())emit(" urlEq=%d",(int)CFEqual(g,url));
        emit("\n");
        if(g)CFRelease(g);CFRelease(k);
    }
    CFDictionaryRef all=IOSurfaceCopyAllValues(s);
    emit("F95 META %s allcnt=%ld hasnull=%d\n",who,all?(long)CFDictionaryGetCount(all):-1L,all&&CFDictionaryGetValue(all,CFSTR("CustNull"))!=NULL);
    if(all)CFRelease(all);
}
static void gMETA(void){
    IOSurfaceRef s=base16();
    CFTypeRef nm=IOSurfaceCopyValue(s,kIOSurfaceName);if(nm)CFRelease(nm); /* materialize: raw storage after this */
    CFDateRef date=CFDateCreate(kCFAllocatorDefault,1234.5);
    CFUUIDRef uuid=CFUUIDCreate(kCFAllocatorDefault);
    CFURLRef url=CFURLCreateWithString(kCFAllocatorDefault,CFSTR("http://x/y"),NULL);
    IOSurfaceSetValue(s,CFSTR("CustNull"),kCFNull);
    IOSurfaceSetValue(s,CFSTR("CustDate"),date);
    {CFTypeRef vs[3]={CFSTR("x"),date,kCFNull};CFSetRef st=CFSetCreate(kCFAllocatorDefault,vs,3,&kCFTypeSetCallBacks);IOSurfaceSetValue(s,CFSTR("CustSet"),st);if(st)CFRelease(st);}
    {CFMutableArrayRef a=CFArrayCreateMutable(kCFAllocatorDefault,0,&kCFTypeArrayCallBacks);CFArrayAppendValue(a,kCFNull);CFArrayAppendValue(a,date);CFArrayAppendValue(a,CFSTR("x"));long long nine=9;CFNumberRef n=CFNumberCreate(kCFAllocatorDefault,kCFNumberLongLongType,&nine);CFArrayAppendValue(a,n);if(n)CFRelease(n);IOSurfaceSetValue(s,CFSTR("CustArr"),a);CFRelease(a);}
    {CFMutableDictionaryRef d=nd();CFDictionarySetValue(d,CFSTR("inner"),kCFNull);CFDictionarySetValue(d,CFSTR("when"),date);IOSurfaceSetValue(s,CFSTR("CustDict"),d);CFRelease(d);}
    IOSurfaceSetValue(s,CFSTR("CustUuid"),uuid);
    IOSurfaceSetValue(s,CFSTR("CustUrl"),url);
    IOSurfaceSetValue(s,CFSTR("CustStr"),CFSTR("plain"));
    classify("local",s,date,uuid,url);
    IOSurfaceRef w=IOSurfaceLookup(IOSurfaceGetID(s));
    emit("F95 META wrapnull=%d\n",w==NULL);
    if(w){classify("wrap",w,date,uuid,url);CFRelease(w);}
    /* local still exact after wrapper meta re-read */
    {CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("CustNull"));emit("F95 META local-after null=%d\n",g==kCFNull);if(g)CFRelease(g);}
    {CFTypeRef g=IOSurfaceCopyValue(s,CFSTR("CustDate"));emit("F95 META local-after dateeq=%d\n",g&&CFGetTypeID(g)==CFDateGetTypeID()&&(int)CFEqual(g,date));if(g)CFRelease(g);}
    if(date)CFRelease(date);if(uuid)CFRelease(uuid);if(url)CFRelease(url);if(s)CFRelease(s);
    /* creation-time set inside CreationProperties survives wrapper read */
    {CFMutableDictionaryRef d=nd();di(d,kIOSurfaceWidth,16);di(d,kIOSurfaceHeight,8);CFTypeRef vs[1]={CFSTR("x")};CFSetRef st=CFSetCreate(kCFAllocatorDefault,vs,1,&kCFTypeSetCallBacks);CFDictionarySetValue(d,CFSTR("CustSet"),st);if(st)CFRelease(st);IOSurfaceRef s2=mk(d);IOSurfaceRef w2=s2?IOSurfaceLookup(IOSurfaceGetID(s2)):NULL;CFTypeRef cp=w2?IOSurfaceCopyValue(w2,CFSTR("CreationProperties")):NULL;CFTypeRef cv=cp?CFDictionaryGetValue((CFDictionaryRef)cp,CFSTR("CustSet")):NULL;emit("F95 META creatset wrapcp=%s\n",tname(cv));if(cp)CFRelease(cp);if(w2)CFRelease(w2);if(s2)CFRelease(s2);}
}
int main(int argc,char **argv){
    @autoreleasepool{
        const char *g=argc>1?argv[1]:"ALL";
        if(!strcmp(g,"HDA")||!strcmp(g,"ALL"))gHDA();
        if(!strcmp(g,"SNF")||!strcmp(g,"ALL"))gSNF();
        if(!strcmp(g,"PRP")||!strcmp(g,"ALL"))gPRP();
        if(!strcmp(g,"META")||!strcmp(g,"ALL"))gMETA();
    }
    return 0;
}
